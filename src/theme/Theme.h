#pragma once

#include <QBrush>
#include <QColor>
#include <QFont>
#include <QHash>
#include <QList>
#include <QMargins>
#include <QObject>
#include <QPair>
#include <QPixmap>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <memory>

class QFileSystemWatcher;
class ThemeAnimation;
class QWidget;

// Holds the visual configuration loaded from a theme directory's theme.json.
// Widgets read colors/fonts/metrics from here and connect to themeChanged()
// to repaint when the user (or a theme author iterating live) edits the file.
//
// Path handling is hardened: theme names are validated to a strict charset,
// and the resolved JSON file must canonicalize to a path inside one of the
// known search roots. This prevents `--theme ../../etc` style escapes.
//
// ---- v2 schema additions ----
// In addition to the original flat colors/fonts/metrics/images dicts the
// parser now recognizes:
//
//   "surfaces": {
//     "panel_bg": {
//        "image":   "assets/panel.png",
//        "slice":   4,             // 9-slice border in source pixels
//        "opacity": 0.95,          // 0..1 alpha multiplier
//        "tint":    "#1a2030"      // optional color overlay
//     },
//     "panel_bg_cpu": { "image": "...", ... },   // per-monitor override
//     ...
//   }
//
//   "text_styles": {
//     "primary": {
//        "color":  "#534972",
//        "shadow": { "x": 1, "y": 1, "blur": 0, "color": "#00000080" }
//     },
//     ...
//   }
//
// Old themes (without those blocks) keep working: surfaces fall back to
// the existing "images" + "colors" entries; text_styles fall back to the
// matching color entry without a shadow. surface() and metric() also
// support a per-monitor lookup chain — `surface("panel_bg_cpu")` falls
// back to `surface("panel_bg")` when the specific key isn't defined.
class Theme : public QObject
{
    Q_OBJECT

public:
    // -- New v2 value types ---------------------------------------------

    struct TextShadow {
        int    offsetX = 0;
        int    offsetY = 0;
        int    blur    = 0;     // reserved; no GPU blur yet
        QColor color;
        bool   present = false;
    };

    struct TextStyle {
        QColor     color;
        TextShadow shadow;
    };

    struct Surface {
        QPixmap image;          // empty if no image (caller falls back to color)
        QList<QPixmap> overlays; // image layers drawn on top of the base
        int     slice   = 4;    // 9-slice corner; 0 = plain stretch
        qreal   opacity = 1.0;  // 0..1
        QColor  tint;            // invalid = no tint overlay
    };

    struct SurfaceGeometry {
        enum Mode { Legacy, InsetSlices, VerticalCaps } mode = Legacy;
        QMargins source;
        QMargins destination;
    };

    // A "color" key can be either a flat string (parsed to QColor) or a
    // gradient object — { "gradient": "linear", "angle": <deg>, "stops":
    // [[<offset>, "#rrggbb"], ...] }. Brush() resolves either form into
    // a paint-ready QBrush configured for the target rect; widgets call
    // it instead of color() when a fill should support gradients.
    struct Gradient {
        enum Type { Linear /*, Radial later */ } type = Linear;
        // Angle convention: 0° = horizontal left→right, 90° = vertical
        // top→bottom, 180° = horizontal right→left, 270° = vertical
        // bottom→top. (Clockwise from positive x-axis in screen coords,
        // i.e. y grows downward.) Default 90° matches the vertical
        // gradients GKrellM panels traditionally use.
        int angle = 90;
        QList<QPair<qreal, QColor>> stops;
    };

    explicit Theme(QObject *parent = nullptr);
    ~Theme() override;

    // User-first list of directories searched for a theme by name.
    static QStringList searchPaths();

    // Names of themes discoverable on this system (deduped, sorted).
    // A theme is "discoverable" if its directory contains a theme.json
    // and its name passes isSafeThemeName().
    static QStringList availableThemes();

    // Public so callers (e.g. the theme picker) can validate user input
    // before passing it to load().
    static bool isSafeThemeName(const QString &name);

    QString name() const { return m_name; }
    QString rootDir() const { return m_rootDir; }

    // Load by bare theme name (no slashes). Returns true on success.
    // On failure the built-in defaults remain active.
    bool load(const QString &name);
    // Unlike load(), a failed automatic switch leaves the current theme intact.
    bool tryLoad(const QString &name);

    QColor color(const QString &key, const QColor &fallback = QColor()) const;
    QFont  font (const QString &key, const QFont  &fallback = QFont())  const;
    int    metric(const QString &key, int fallback = 0) const;

    // Returns a paint-ready QBrush for the key. Falls back to a solid
    // QColor brush when no gradient is defined for the key. The rect
    // anchors the gradient endpoints — a 90° gradient on a tall rect
    // runs the full panel height, on a short rect it runs the short
    // height. Pass an invalid rect for non-gradient keys (color path).
    //
    // ABI note: this is the original 3-arg overload. Existing plugin
    // .so files link against this symbol; do NOT alter the parameter
    // list. The 4-arg variant below is a separate symbol and a
    // separate entry point for new code that wants the fallback-key
    // chain.
    QBrush brush(const QString &key,
                 const QRectF &rect    = QRectF(),
                 const QColor &fallback = QColor()) const;

    // 4-arg variant: same lookup, plus a fallback key. Looks up the
    // requested key first (gradient → flat color), then `fallbackKey`,
    // then the literal QColor. Lets widgets ask for "panel_bg_proc"
    // and gracefully degrade to "panel_bg"'s gradient on themes that
    // don't define the per-monitor variant. Mirrors the chain pattern
    // already used by surface() and textStyle().
    //
    // ABI note: distinct symbol from the 3-arg overload above. New
    // method, no existing plugin links against it; safe to extend.
    QBrush brush(const QString &key,
                 const QRectF &rect,
                 const QColor &fallback,
                 const QString &fallbackKey) const;

    // Text style — color + optional drop shadow. Lookup chain: the
    // requested key first (v2 text_styles, then v1 flat colors), then
    // optionally a fallback key. When neither is configured, returns
    // a plain-white style with no shadow. The fallback lets widgets
    // request a specific key (e.g. "chart_overlay") and fall back to
    // a generic one ("text_primary") so themes can opt in to a tighter
    // styling without breaking themes that don't.
    TextStyle textStyle(const QString &key,
                        const QString &fallbackKey = QString()) const;

    // Surface — image (with 9-slice/opacity/tint) for backgrounds.
    // Lookup chain: requested key, then any "fallbackKey" caller passes,
    // then "panel_bg" if neither matches. Returns a Surface with an
    // empty image when nothing is configured (caller should fall back
    // to color()).
    Surface surface(const QString &key,
                    const QString &fallbackKey = QString()) const;

    enum class Motion { Full, Reduced, Off };
    static Motion motionFromKey(QStringView key);
    void setMotion(Motion mode);
    void setAnimationCpu(double load);
    bool hasAnimation(const QString &target) const;
    QPixmap animationFrame(const QString &target, QWidget *widget, const QRect &region, QSize size) const;
    void stopAnimation(const QString &target, QWidget *widget) const;
    Surface paintedSurface(const QString &key, const QString &fallbackKey, QWidget *widget) const;
    Surface paintedSurface(const QString &key, const QString &fallbackKey, QWidget *widget,
                           SurfaceGeometry &geometry, const QRect &region) const;

    // Runtime override of a theme metric (e.g. user-set krell_height from
    // SettingsDialog). Triggers themeChanged() so widgets refresh.
    void   setMetric(const QString &key, int value);

    // Image assets declared under "images" in theme.json. pixmap() returns
    // an empty QPixmap if the key isn't set, the file is missing, or the
    // path would escape the theme directory. Cache is cleared on reload.
    // Sub-keys (e.g. "krell.frames") are integers from the same images
    // section — used to describe sprite layout.
    QPixmap pixmap(const QString &key) const;
    int     imageInt(const QString &key, int fallback = 0) const;
    QString imageStr(const QString &key, const QString &fallback = QString()) const;

    // Image rendering mode for keys that paint a region: "tile" (default)
    // or "stretch". Tile repeats the image across the area; stretch scales
    // the whole image to fill it (no aspect-ratio preservation).
    QString imageMode(const QString &key, const QString &fallback = QStringLiteral("tile")) const;

    // Resolve a relative sprite path under the current theme root, refusing
    // any path that would escape the theme directory. Empty on rejection.
    QString assetPath(const QString &relativePath) const;

signals:
    void themeChanged();

private slots:
    void onFileChanged(const QString &path);

private:
    void loadDefaults();
    bool loadInternal(const QString &name, bool fallbackToDefaults);
    bool parseJsonFile(const QString &path, bool resetOnSuccess = false);
    void loadAnimation();
    QPixmap surfaceImage(const QString &relativePath) const;
    QPixmap surfaceImage(const QString &relativePath, bool cache) const;
    Surface resolveSurface(const QString &key, const QString &fallbackKey, QWidget *widget) const;
    Surface resolveSurface(const QString &key, const QString &fallbackKey, QWidget *widget,
                           SurfaceGeometry *geometry, const QRect &region) const;
    SurfaceGeometry surfaceGeometry(const QString &key) const;

    // v2 parse helpers
    void parseSurfaces  (const class QJsonObject &obj);
    void parseTextStyles(const class QJsonObject &obj);

    static QString canonicalize(const QString &path);

    QString m_name;
    QString m_rootDir;
    QString m_jsonPath;

    QHash<QString, QColor>    m_colors;
    QHash<QString, QFont>     m_fonts;
    QHash<QString, int>       m_metrics;
    QHash<QString, QString>   m_imagePaths;       // key -> relative filename
    QHash<QString, int>       m_imageInts;        // "krell.frames" -> 32
    QHash<QString, QString>   m_imageStrings;     // "panel_bg.mode" -> "stretch"
    mutable QHash<QString, QPixmap> m_pixmapCache;  // lazy-loaded; cleared on reload

    // v2 dictionaries
    struct SurfaceSpec {
        QString relImage;       // empty = inherit / use color fallback
        QStringList relOverlays;
        int     slice   = 4;
        qreal   opacity = 1.0;
        QColor  tint;
    };
    QHash<QString, SurfaceSpec>  m_surfaces;
    QHash<QString, TextStyle>    m_textStyles;
    QHash<QString, Gradient>     m_gradients;

    QFileSystemWatcher *m_watcher = nullptr;  // child QObject; parent owns
    std::unique_ptr<ThemeAnimation> m_animation;
    mutable QHash<QString, QPixmap> m_surfaceImages;
    Motion m_motion = Motion::Full;

    Q_DISABLE_COPY_MOVE(Theme)
};

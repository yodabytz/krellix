#include "MainWindow.h"

#include "krellix/KrellmailOAuthBroker.h"
#include "krellix/PluginLoader.h"
#include "krellix/SettingsDialog.h"
#include <QMoveEvent>
#include "remote/RemoteSource.h"
#include "sdk/KrellixBackgroundPlugin.h"
#include "monitors/BatteryMonitor.h"
#include "monitors/ClockMonitor.h"
#include "monitors/CpuMonitor.h"
#include "monitors/DiskMonitor.h"
#include "monitors/HostMonitor.h"
#include "monitors/MemMonitor.h"
#include "monitors/MonitorBase.h"
#include "monitors/NetMonitor.h"
#include "monitors/NetPortMonitor.h"
#include "monitors/ProcMonitor.h"
#include "monitors/SensorsMonitor.h"
#include "monitors/UptimeMonitor.h"
#include "theme/Theme.h"
#include "theme/ThemePreferences.h"
#include "widgets/AlertBanner.h"
#include "widgets/Decal.h"
#include "widgets/Panel.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QHash>
#include <QKeySequence>
#include <QLayoutItem>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QRegion>
#include <QSettings>
#include <QSet>
#include <QShortcut>
#include <QTimer>
#include <QVBoxLayout>
#include <QWindow>
#include <utility>

#ifndef KRELLIX_VERSION
#  define KRELLIX_VERSION "0.0.0"
#endif

namespace {

bool stretchBottomFrame(const Theme *theme)
{
    return theme->imageMode(QStringLiteral("frame_bottom"), QStringLiteral("tile"))
        == QStringLiteral("stretch");
}

QRect fitFullFrame(const QRect &slot, const QPixmap &image, bool header)
{
    const QSize size = image.size().scaled(slot.size(), Qt::KeepAspectRatio);
    return QRect(slot.x() + (slot.width() - size.width()) / 2,
                 header ? slot.bottom() + 1 - size.height() : slot.y(),
                 size.width(), size.height());
}

QStringList defaultMonitorOrder()
{
    return {
        QStringLiteral("host"),
        QStringLiteral("cpu"),
        QStringLiteral("proc"),
        QStringLiteral("mem"),
        QStringLiteral("uptime"),
        QStringLiteral("net"),
        QStringLiteral("netports"),
        QStringLiteral("krellkam"),
        QStringLiteral("krelldacious"),
        QStringLiteral("krellweather"),
        QStringLiteral("krellwire"),
        QStringLiteral("krellmail"),
        QStringLiteral("krellspectrum"),
        QStringLiteral("disk"),
        QStringLiteral("sensors"),
        QStringLiteral("battery"),
    };
}

QStringList configuredMonitorOrder()
{
    // Pass through any non-empty saved id; downstream consumers
    // (buildPanelStack / desiredPanelOrder) already discard ids that
    // don't match a known builtin or loaded plugin. The previous filter
    // required either a default-builtin name or a "plugin:" prefix and
    // silently dropped bare plugin ids saved by SettingsDialog (e.g.
    // "krellmoon", "krellweather"), which made plugin reordering a no-op:
    // those entries were filtered out here, then appended at the bottom by
    // desiredPanelOrder's trailing fallback. Trust the saved data instead.
    const QStringList defaults = defaultMonitorOrder();
    const QString raw = QSettings().value(QStringLiteral("monitors/order")).toString();
    QStringList out;
    for (const QString &id : raw.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = id.trimmed();
        if (!trimmed.isEmpty() && !out.contains(trimmed))
            out.append(trimmed);
    }
    for (const QString &id : defaults) {
        if (!out.contains(id))
            out.append(id);
    }
    return out;
}

bool isBuiltinMonitorId(const QString &id)
{
    static const QSet<QString> ids = {
        QStringLiteral("host"),
        QStringLiteral("clock"),
        QStringLiteral("cpu"),
        QStringLiteral("proc"),
        QStringLiteral("mem"),
        QStringLiteral("uptime"),
        QStringLiteral("net"),
        QStringLiteral("netports"),
        QStringLiteral("disk"),
        QStringLiteral("sensors"),
        QStringLiteral("battery"),
    };
    return ids.contains(id);
}

void invalidateLayoutTree(QLayout *layout)
{
    if (!layout)
        return;

    layout->invalidate();
    for (int i = 0; i < layout->count(); ++i) {
        QLayoutItem *item = layout->itemAt(i);
        if (!item)
            continue;
        if (QLayout *childLayout = item->layout()) {
            invalidateLayoutTree(childLayout);
        } else if (QWidget *childWidget = item->widget()) {
            childWidget->updateGeometry();
            if (QLayout *childWidgetLayout = childWidget->layout())
                invalidateLayoutTree(childWidgetLayout);
        }
    }
}

void invalidateWidgetTree(QWidget *root)
{
    if (!root)
        return;

    root->updateGeometry();
    if (QLayout *layout = root->layout())
        invalidateLayoutTree(layout);
    const QList<QWidget *> children = root->findChildren<QWidget *>();
    for (QWidget *child : children) {
        child->updateGeometry();
        if (QLayout *layout = child->layout())
            invalidateLayoutTree(layout);
    }
}

Qt::WindowFlags themedWindowFlags(Qt::WindowFlags flags, const Theme &theme)
{
    flags.setFlag(Qt::NoDropShadowWindowHint,
                  theme.metric(QStringLiteral("window_shadow"), 1) == 0);
    return flags;
}

} // namespace

MainWindow::MainWindow(Theme *theme,
                       const QStringList &enabledMonitorIds,
                       QWidget *parent)
    : QWidget(parent)
    , m_cliEnabledIds(enabledMonitorIds)
    , m_theme(theme)
    , m_pluginLoader(new PluginLoader(this))
    , m_krellmailOAuth(new KrellmailOAuthBroker(this))
{
    Q_ASSERT(m_theme);

    // macOS tool panels hide on deactivation and float with other app windows.
#ifdef Q_OS_MACOS
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::Window;
#else
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::Tool;
#endif
    {
        QSettings s;
        if (s.value(QStringLiteral("window/always_on_top"), false).toBool())
            flags |= Qt::WindowStaysOnTopHint;
    }
    setWindowFlags(themedWindowFlags(flags, *m_theme));
    setWindowTitle(QStringLiteral("krellix"));

    // Translucent main window: panels paint their own backgrounds, gaps are
    // see-through, alpha-channeled frame_* pixmaps shape the silhouette.
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_NoSystemBackground,    true);

    connect(qApp, &QCoreApplication::aboutToQuit,
            this, &MainWindow::persistPosition);

    applySettingsOverridesToTheme();

    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(0, 0, 0, 0);
    m_layout->setSpacing(0);

    // Initial discovery loads plugin factories; the actual live monitor
    // instances are created by buildPanelStack() below so ordering and
    // enable/disable state are handled in one place.
    (void) m_pluginLoader->discoverAndLoad(m_theme, this);
    buildPanelStack(m_cliEnabledIds);

    applyFixedWidth();
    fitToPanelStack();
    restorePosition();
    m_positionSaveTimer = new QTimer(this);
    m_positionSaveTimer->setSingleShot(true);
    m_positionSaveTimer->setInterval(250);
    connect(m_positionSaveTimer, &QTimer::timeout, this, &MainWindow::persistPosition);
    connect(m_theme, &Theme::themeChanged, this, &MainWindow::onThemeChanged);

    // Keybindings: T / Shift+T and Up / Down (with optional Shift) cycle
    // through installed themes (forward / backward). No rebuild on theme
    // switch, so chart history survives.
    const QKeySequence forwardKeys[] = {
        QKeySequence(QStringLiteral("T")),
        QKeySequence(Qt::Key_Up),
        QKeySequence(Qt::SHIFT | Qt::Key_Up),
    };
    const QKeySequence backwardKeys[] = {
        QKeySequence(QStringLiteral("Shift+T")),
        QKeySequence(Qt::Key_Down),
        QKeySequence(Qt::SHIFT | Qt::Key_Down),
    };
    for (const QKeySequence &k : forwardKeys) {
        auto *sc = new QShortcut(k, this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated,
                this, &MainWindow::cycleThemeForward);
    }
    for (const QKeySequence &k : backwardKeys) {
        auto *sc = new QShortcut(k, this);
        sc->setContext(Qt::WindowShortcut);
        connect(sc, &QShortcut::activated,
                this, &MainWindow::cycleThemeBackward);
    }

    for (auto *plugin : m_pluginLoader->backgroundPlugins()) {
        auto *service = plugin->createService({[] { return Theme::availableThemes(); },
                       [this] { return m_theme->name(); },
                       [this](const QString &name) {
                           for (auto *dialog : findChildren<SettingsDialog *>()) {
                               if (dialog->isVisible()) return false;
                           }
                           if (!m_theme->tryLoad(name)) return false;
                           // Rotation is temporary; preserve the user's manual startup choice.
                           applySettingsOverridesToTheme();
                           return true;
                       }}, this);
        if (service) m_backgroundServices.append({plugin->pluginName(), service});
    }
}

MainWindow::~MainWindow()
{
    for (const auto &service : std::as_const(m_backgroundServices)) delete service.second;
#ifdef Q_OS_WIN
    disconnect(qApp, nullptr, this, nullptr);
    disconnect(m_theme, nullptr, this, nullptr);
    if (m_remote)
        disconnect(RemoteSource::instance(), nullptr, this, nullptr);
    while (!m_monitors.isEmpty())
        retireMonitor(m_monitors.takeLast(), false);
#endif
}

void MainWindow::attachRemoteSource(RemoteSource *remote)
{
    if (!remote || m_remote == remote) return;
    m_remote = remote;

    if (!m_alertBanner) {
        m_alertBanner = new AlertBanner(this);
        // Insert at the very top of the panel stack — above hostname.
        m_layout->insertWidget(0, m_alertBanner);
    }
    if (!m_alertDebounce) {
        m_alertDebounce = new QTimer(this);
        m_alertDebounce->setSingleShot(true);
        m_alertDebounce->setInterval(0); // Show disconnected status on the next event-loop turn.
        connect(m_alertDebounce, &QTimer::timeout, this, [this]() {
            if (m_remote && !m_remote->isConnected() && m_alertBanner) {
                m_alertBanner->showAlert(
                    QStringLiteral("Connection lost: %1")
                        .arg(m_remote->remoteAddress()));
            }
        });
    }

    connect(m_remote, &RemoteSource::sampleReceived, this, [this]() {
        if (m_remotePanelsReady) return;
        m_remotePanelsReady = true;
        QTimer::singleShot(0, this, [this]() { rebuildPanels(); });
    });
    connect(m_remote, &RemoteSource::connectionStateChanged, this,
            [this](bool connected) {
                if (!connected) m_remotePanelsReady = false;
                if (!m_alertBanner) return;
                if (connected) {
                    m_alertDebounce->stop();
                    m_alertBanner->hideAlert();
                } else {
                    m_alertDebounce->start();
                }
            });
    connect(m_remote, &RemoteSource::retriesExhausted, this, [this]() {
        m_alertDebounce->stop();
        m_alertBanner->showAlert(QStringLiteral("Disconnected: %1 - retries stopped")
                                    .arg(m_remote->remoteAddress()));
    });
    if (!m_remote->isConnected()) m_alertDebounce->start();
}

void MainWindow::addMonitor(MonitorBase *m)
{
    Q_ASSERT(m);
    if (!m->parent()) m->setParent(this);

    QWidget *w = m->createWidget(this);
    if (w) m_layout->addWidget(w);

    auto *timer = new QTimer(m);
    timer->setTimerType(Qt::CoarseTimer);
    // Settings 'update/interval_ms' acts as a global lower bound (slowest
    // tick floor). Monitors that prefer slower (e.g. host wants 5000ms)
    // keep their preference; faster preferences are clamped to the floor.
    const int settingsMs = QSettings().value(
        QStringLiteral("update/interval_ms"), 1000).toInt();
    timer->setInterval(qMax(m->tickIntervalMs(), qMax(100, settingsMs)));
    connect(timer, &QTimer::timeout, m, &MonitorBase::tick);
    timer->start();

    m_monitors.append(LiveMonitor{m, w, timer});
}

void MainWindow::buildBuiltins(const QStringList &enabledIds, bool clockOnly)
{
    auto enabled = [&enabledIds](const QString &id) {
        if (!enabledIds.isEmpty()) return enabledIds.contains(id);
        return QSettings().value(QStringLiteral("monitors/") + id, true).toBool();
    };

    if (clockOnly) {
        if (enabled(QStringLiteral("clock")))
            addMonitor(new ClockMonitor(m_theme, this));
        return;
    }

    auto addById = [this](const QString &id) {
        if (id == QStringLiteral("host")) addMonitor(new HostMonitor(m_theme, this));
        else if (id == QStringLiteral("cpu")) addMonitor(new CpuMonitor(m_theme, this));
        else if (id == QStringLiteral("proc")) addMonitor(new ProcMonitor(m_theme, this));
        else if (id == QStringLiteral("mem")) addMonitor(new MemMonitor(m_theme, this));
        else if (id == QStringLiteral("uptime")) addMonitor(new UptimeMonitor(m_theme, this));
        else if (id == QStringLiteral("net")) addMonitor(new NetMonitor(m_theme, this));
        else if (id == QStringLiteral("netports")) addMonitor(new NetPortMonitor(m_theme, this));
        else if (id == QStringLiteral("disk")) addMonitor(new DiskMonitor(m_theme, this));
        else if (id == QStringLiteral("sensors")) addMonitor(new SensorsMonitor(m_theme, this));
        else if (id == QStringLiteral("battery")) addMonitor(new BatteryMonitor(m_theme, this));
    };

    for (const QString &id : configuredMonitorOrder()) {
        if (enabled(id)) addById(id);
    }
}

void MainWindow::buildPanelStack(const QStringList &enabledIds)
{
    // Optional decorative top strip — drawn ABOVE the first real
    // monitor when the active theme requests it. Themes set the
    // metric "top_strip_height" to a positive pixel value and define
    // a "panel_bg_top" surface; everything else uses the surface
    // image at that fixed height. Themes that don't set the metric
    // get no strip — this is opt-in per theme, not a global feature.
    //
    // The widget is always created so theme cycles (T / Up arrow) can
    // toggle visibility without rebuilding the panel stack. Initial
    // visibility / height is set from the active theme's metric here;
    // onThemeChanged() re-applies on every subsequent theme switch.
    if (!m_topStrip) {
        m_topStrip = new Panel(m_theme, this);
        m_topStrip->setSurfaceKey(QStringLiteral("panel_bg_top"));
        m_layout->addWidget(m_topStrip);
    }
    applyTopStripFromTheme();

    const bool clockAtTop =
        QSettings().value(QStringLiteral("window/clock_at_top"), true).toBool();
    const QList<MonitorBase *> pluginMonitors =
        m_pluginLoader->createMonitorsForAll(m_theme, this);
    QSet<MonitorBase *> addedPlugins;
    auto addPluginById = [this, &pluginMonitors, &addedPlugins](const QString &id) {
        for (MonitorBase *m : pluginMonitors) {
            if (m && m->id() == id && !addedPlugins.contains(m)) {
                addMonitor(m);
                addedPlugins.insert(m);
                return true;
            }
        }
        return false;
    };

    if (clockAtTop) {
        // GKrellM-style: clock right under host. host first, clock second,
        // then the rest. We achieve this by adding host alone, then clock,
        // then the remaining built-ins.
        const auto enabled = [&enabledIds](const QString &id) {
            if (!enabledIds.isEmpty()) return enabledIds.contains(id);
            return QSettings().value(QStringLiteral("monitors/") + id, true).toBool();
        };
        if (enabled(QStringLiteral("host")))
            addMonitor(new HostMonitor(m_theme, this));
        if (enabled(QStringLiteral("clock")))
            addMonitor(new ClockMonitor(m_theme, this));

        auto addById = [this](const QString &id) {
            if (id == QStringLiteral("cpu")) addMonitor(new CpuMonitor(m_theme, this));
            else if (id == QStringLiteral("proc")) addMonitor(new ProcMonitor(m_theme, this));
            else if (id == QStringLiteral("mem")) addMonitor(new MemMonitor(m_theme, this));
            else if (id == QStringLiteral("uptime")) addMonitor(new UptimeMonitor(m_theme, this));
            else if (id == QStringLiteral("net")) addMonitor(new NetMonitor(m_theme, this));
            else if (id == QStringLiteral("netports")) addMonitor(new NetPortMonitor(m_theme, this));
            else if (id == QStringLiteral("disk")) addMonitor(new DiskMonitor(m_theme, this));
            else if (id == QStringLiteral("sensors")) addMonitor(new SensorsMonitor(m_theme, this));
            else if (id == QStringLiteral("battery")) addMonitor(new BatteryMonitor(m_theme, this));
        };
        for (const QString &id : configuredMonitorOrder()) {
            if (addPluginById(id)) {
                continue;
            } else if (id.startsWith(QStringLiteral("plugin:"))
                       && addPluginById(id.mid(7))) {
                continue;
            } else if (id == QStringLiteral("krellkam")) {
                (void) addPluginById(id);
            } else if (id != QStringLiteral("host") && enabled(id)) {
                addById(id);
            }
        }
    } else {
        const auto enabled = [&enabledIds](const QString &id) {
            if (!enabledIds.isEmpty()) return enabledIds.contains(id);
            return QSettings().value(QStringLiteral("monitors/") + id, true).toBool();
        };
        auto addById = [this](const QString &id) {
            if (id == QStringLiteral("host")) addMonitor(new HostMonitor(m_theme, this));
            else if (id == QStringLiteral("cpu")) addMonitor(new CpuMonitor(m_theme, this));
            else if (id == QStringLiteral("proc")) addMonitor(new ProcMonitor(m_theme, this));
            else if (id == QStringLiteral("mem")) addMonitor(new MemMonitor(m_theme, this));
            else if (id == QStringLiteral("uptime")) addMonitor(new UptimeMonitor(m_theme, this));
            else if (id == QStringLiteral("net")) addMonitor(new NetMonitor(m_theme, this));
            else if (id == QStringLiteral("netports")) addMonitor(new NetPortMonitor(m_theme, this));
            else if (id == QStringLiteral("disk")) addMonitor(new DiskMonitor(m_theme, this));
            else if (id == QStringLiteral("sensors")) addMonitor(new SensorsMonitor(m_theme, this));
            else if (id == QStringLiteral("battery")) addMonitor(new BatteryMonitor(m_theme, this));
        };
        for (const QString &id : configuredMonitorOrder()) {
            if (addPluginById(id)) {
                continue;
            } else if (id.startsWith(QStringLiteral("plugin:"))
                       && addPluginById(id.mid(7))) {
                continue;
            } else if (id == QStringLiteral("krellkam")) {
                (void) addPluginById(id);
            } else if (enabled(id)) {
                addById(id);
            }
        }
    }

    if (!clockAtTop)
        buildBuiltins(enabledIds, /*clockOnly=*/true);

    for (MonitorBase *m : pluginMonitors) {
        if (m && !addedPlugins.contains(m)) {
            addMonitor(m);
            addedPlugins.insert(m);
        }
    }

    fitToPanelStack();
}

QStringList MainWindow::desiredPanelOrder(const QList<MonitorBase *> &pluginMonitors) const
{
    const auto enabled = [this](const QString &id) {
        if (!m_cliEnabledIds.isEmpty()) return m_cliEnabledIds.contains(id);
        return QSettings().value(QStringLiteral("monitors/") + id, true).toBool();
    };
    const auto appendUnique = [](QStringList &ids, const QString &id) {
        if (!id.isEmpty() && !ids.contains(id))
            ids.append(id);
    };

    QSet<QString> pluginIds;
    for (MonitorBase *m : pluginMonitors) {
        if (m) pluginIds.insert(m->id());
    }

    QStringList out;
    const bool clockAtTop =
        QSettings().value(QStringLiteral("window/clock_at_top"), true).toBool();
    if (clockAtTop) {
        if (enabled(QStringLiteral("host")))
            appendUnique(out, QStringLiteral("host"));
        if (enabled(QStringLiteral("clock")))
            appendUnique(out, QStringLiteral("clock"));
    }

    for (const QString &rawId : configuredMonitorOrder()) {
        const QString id = rawId.startsWith(QStringLiteral("plugin:"))
            ? rawId.mid(7)
            : rawId;
        if (pluginIds.contains(id)) {
            appendUnique(out, id);
        } else if (isBuiltinMonitorId(id)
                   && enabled(id)
                   && !(clockAtTop && id == QLatin1String("host"))
                   && id != QLatin1String("clock")) {
            appendUnique(out, id);
        }
    }

    if (!clockAtTop && enabled(QStringLiteral("clock")))
        appendUnique(out, QStringLiteral("clock"));

    for (MonitorBase *m : pluginMonitors) {
        if (m) appendUnique(out, m->id());
    }

    return out;
}

MainWindow::LiveMonitor *MainWindow::findLiveMonitor(const QString &id)
{
    for (LiveMonitor &lm : m_monitors) {
        if (lm.monitor && lm.monitor->id() == id)
            return &lm;
    }
    return nullptr;
}

bool MainWindow::addBuiltinMonitor(const QString &id)
{
    if (id == QStringLiteral("host")) addMonitor(new HostMonitor(m_theme, this));
    else if (id == QStringLiteral("clock")) addMonitor(new ClockMonitor(m_theme, this));
    else if (id == QStringLiteral("cpu")) addMonitor(new CpuMonitor(m_theme, this));
    else if (id == QStringLiteral("proc")) addMonitor(new ProcMonitor(m_theme, this));
    else if (id == QStringLiteral("mem")) addMonitor(new MemMonitor(m_theme, this));
    else if (id == QStringLiteral("uptime")) addMonitor(new UptimeMonitor(m_theme, this));
    else if (id == QStringLiteral("net")) addMonitor(new NetMonitor(m_theme, this));
    else if (id == QStringLiteral("netports")) addMonitor(new NetPortMonitor(m_theme, this));
    else if (id == QStringLiteral("disk")) addMonitor(new DiskMonitor(m_theme, this));
    else if (id == QStringLiteral("sensors")) addMonitor(new SensorsMonitor(m_theme, this));
    else if (id == QStringLiteral("battery")) addMonitor(new BatteryMonitor(m_theme, this));
    else return false;
    return true;
}

void MainWindow::clearPanelStack()
{
    // Tear down per-monitor widgets and the monitors themselves. Each
    // monitor parents its QTimer, so stopping/deleting the monitor stops
    // the tick. Leave non-monitor layout widgets such as the top strip and
    // connection alert in place; deleting them here leaves stale raw pointers
    // that can be touched by later theme or remote-source callbacks.
    for (const LiveMonitor &lm : m_monitors) {
        if (lm.timer) {
            lm.timer->stop();
            lm.timer->disconnect(this);
            lm.timer->disconnect(lm.monitor);
        }
        if (lm.monitor)
            lm.monitor->shutdown();
        if (lm.widget) {
            m_layout->removeWidget(lm.widget);
            lm.widget->setParent(nullptr);
            lm.widget->deleteLater();
        }
        if (lm.monitor) {
            lm.monitor->disconnect(this);
            lm.monitor->deleteLater();
        }
    }
    m_monitors.clear();
}

#ifdef Q_OS_WIN
void MainWindow::retireMonitor(const LiveMonitor &lm, bool deferred)
{
    // Stop monitor work while its widgets and the plugin factory still exist.
    lm.timer->stop();
    disconnect(m_theme, nullptr, lm.monitor, nullptr);
    if (auto *remote = RemoteSource::instance())
        disconnect(remote, nullptr, lm.monitor, nullptr);
    lm.monitor->shutdown();
    if (lm.widget) {
        m_layout->removeWidget(lm.widget);
        lm.widget->hide();
    }
    if (deferred) {
        lm.monitor->deleteLater();
        if (lm.widget) lm.widget->deleteLater();
    } else {
        delete lm.monitor;
        delete lm.widget;
    }
}
#endif

void MainWindow::rebuildPanels()
{
    if (m_rebuildingPanels)
        return;
    m_rebuildingPanels = true;

    if (!m_topStrip) {
        m_topStrip = new Panel(m_theme, this);
        m_topStrip->setSurfaceKey(QStringLiteral("panel_bg_top"));
        m_layout->addWidget(m_topStrip);
    }
    applyTopStripFromTheme();

    const QList<MonitorBase *> pluginMonitors =
        m_pluginLoader->createMonitorsForAll(m_theme, this);
    QHash<QString, MonitorBase *> newPlugins;
    for (MonitorBase *m : pluginMonitors) {
        if (!m) continue;
        if (findLiveMonitor(m->id()) || newPlugins.contains(m->id())) {
            m->shutdown();
            m->deleteLater();
        } else {
            newPlugins.insert(m->id(), m);
        }
    }

    const QStringList desired = desiredPanelOrder(pluginMonitors);
#ifdef Q_OS_WIN
    for (qsizetype i = m_monitors.size(); i > 0; --i) {
        if (!desired.contains(m_monitors.at(i - 1).monitor->id()))
            retireMonitor(m_monitors.takeAt(i - 1), true);
    }
#endif
    for (const QString &id : desired) {
        if (findLiveMonitor(id)) continue;
        if (isBuiltinMonitorId(id)) {
            (void) addBuiltinMonitor(id);
        } else if (MonitorBase *m = newPlugins.take(id)) {
            addMonitor(m);
        }
    }
    for (MonitorBase *m : std::as_const(newPlugins)) {
        if (!m) continue;
        m->shutdown();
        m->deleteLater();
    }

    for (const LiveMonitor &lm : m_monitors) {
        if (lm.widget) {
            m_layout->removeWidget(lm.widget);
            lm.widget->setVisible(false);
        }
        if (lm.timer)
            lm.timer->stop();
    }

    for (const QString &id : desired) {
        LiveMonitor *lm = findLiveMonitor(id);
        if (!lm || !lm->widget) continue;
        m_layout->addWidget(lm->widget);
        lm->widget->setVisible(true);
        if (lm->timer && lm->monitor)
            lm->timer->start(qMax(lm->monitor->tickIntervalMs(),
                                  qMax(100, QSettings().value(
                                      QStringLiteral("update/interval_ms"), 1000).toInt())));
        if (lm->monitor)
            lm->monitor->tick();
    }

    applyFixedWidth();
    fitToPanelStack();
    scheduleFitToPanelStack();
    update();
    m_rebuildingPanels = false;
}

void MainWindow::refreshMonitorTimers()
{
    const int settingsMs = QSettings().value(
        QStringLiteral("update/interval_ms"), 1000).toInt();
    for (const LiveMonitor &lm : m_monitors) {
        if (!lm.monitor || !lm.timer) continue;
        lm.timer->setInterval(qMax(lm.monitor->tickIntervalMs(),
                                   qMax(100, settingsMs)));
    }
}

void MainWindow::refreshLiveSettings()
{
    applySettingsOverridesToTheme();
    applyFixedWidth();
    refreshMonitorTimers();
    if (m_layout) {
        for (const LiveMonitor &lm : m_monitors) {
            if (lm.widget) {
                lm.widget->updateGeometry();
                lm.widget->update();
            }
            if (lm.monitor
                && (lm.monitor->id() == QStringLiteral("krellweather")
                    || lm.monitor->id() == QStringLiteral("krellwire")
                    || lm.monitor->id() == QStringLiteral("krellmail")
                    || lm.monitor->id() == QStringLiteral("krellmoon")
                    || lm.monitor->id() == QStringLiteral("krellkam")
                    || lm.monitor->id() == QStringLiteral("netports")))
                lm.monitor->tick();
        }
        m_layout->invalidate();
    }
    fitToPanelStack();
    scheduleFitToPanelStack();
    update();
}

void MainWindow::applyFixedWidth()
{
    // Window width is locked to the user's appearance/panel_width setting
    // (defaults to 100). Themes never override this — switching themes
    // keeps your chosen width. Resize handle is not provided; change the
    // value via Settings.
    QSettings settings;
    const int w = qBound(80, settings.value(QStringLiteral("appearance/panel_width"), 100).toInt(), 600);
    const auto referenceKey = QStringLiteral("appearance/frame_reference_width");
    if (m_frameReferenceWidth == 0) {
        bool valid = false;
        const int saved = settings.value(referenceKey).toInt(&valid);
        m_frameReferenceWidth = valid ? qBound(80, saved, 600) : w;
    }
    // Keep the artwork height established by the old width, even across restarts.
    if (w != m_frameReferenceWidth && settings.value(referenceKey).toInt() != m_frameReferenceWidth)
        settings.setValue(referenceKey, m_frameReferenceWidth);
    setFixedWidth(w);
    applyFrameMargins();
    applyTopStripFromTheme();
}

void MainWindow::applyFrameMargins()
{
    if (!m_layout) return;
    const int top    = m_theme->pixmap(QStringLiteral("frame_top")).height();
    const auto footer = m_theme->pixmap(QStringLiteral("frame_bottom"));
    const int left   = m_theme->pixmap(QStringLiteral("frame_left")).width();
    const int right  = m_theme->pixmap(QStringLiteral("frame_right")).width();
    const int referenceInnerWidth = qMax(0, m_frameReferenceWidth - left - right);
    const int bottom = !footer.isNull() && stretchBottomFrame(m_theme)
        ? qBound(0, qRound(referenceInnerWidth * (qreal(footer.height()) / footer.width())), 4096)
        : footer.height();
    m_layout->setContentsMargins(left, top, right, bottom);
}

void MainWindow::fitToPanelStack()
{
    if (!m_layout) return;
    syncHostClockCasing(true);
    setMinimumHeight(0);
    setMaximumHeight(QWIDGETSIZE_MAX);
    invalidateWidgetTree(this);
    m_layout->activate();
    updateGeometry();
    const int h = m_layout->sizeHint().height();
    if (h > 0 && height() != h)
        resize(width(), h);
}

QRect MainWindow::syncHostClockCasing(bool apply)
{
    const bool enabled = m_theme->metric(QStringLiteral("host_clock_shared_casing"), 0) != 0;
    if (!enabled && !apply) return {};
    const auto *host = findLiveMonitor(QStringLiteral("host"));
    const auto *clock = findLiveMonitor(QStringLiteral("clock"));
    auto *hostPanel = host ? qobject_cast<Panel *>(host->widget) : nullptr;
    auto *clockPanel = clock ? qobject_cast<Panel *>(clock->widget) : nullptr;
    const int index = hostPanel ? m_layout->indexOf(hostPanel) : -1;
    const bool shared = enabled && index >= 0 && clockPanel
        && !hostPanel->isHidden() && !clockPanel->isHidden()
        && m_layout->indexOf(clockPanel) == index + 1;
    if (apply) {
        for (auto *panel : {hostPanel, clockPanel}) {
            if (panel && panel->property("krellSharedPanelCasing").toBool() != shared) {
                panel->setProperty("krellSharedPanelCasing", shared ? QVariant(true) : QVariant());
                if (shared) {
                    m_theme->stopAnimation(panel == hostPanel ? QStringLiteral("surfaces.panel_bg_host")
                                                             : QStringLiteral("surfaces.panel_bg_clock"), panel);
                    m_theme->stopAnimation(QStringLiteral("surfaces.panel_bg"), panel);
                }
                panel->update();
            }
        }
        if (!shared) m_theme->stopAnimation(QStringLiteral("surfaces.panel_bg_host_clock"), this);
    }
    return shared ? hostPanel->geometry().united(clockPanel->geometry()) : QRect();
}

void MainWindow::scheduleFitToPanelStack()
{
    // Child size hints settle one event-loop pass after panels are added,
    // removed, or re-skinned; a same-turn fit can read a stale layout
    // sizeHint and leave the frame stretched or short. Re-fit once the
    // queue drains, coalescing bursts into a single pass.
    if (m_fitPending)
        return;
    m_fitPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_fitPending = false;
        fitToPanelStack();
        update();
    });
}

void MainWindow::applySettingsOverridesToTheme()
{
    QSettings s;
    m_theme->setMotion(Theme::motionFromKey(s.value(QStringLiteral("appearance/theme_motion")).toString()));
#ifdef Q_OS_WIN
    Decal::setScrollSettings(s.value(QStringLiteral("appearance/scroll_pps"), 30).toInt(),
                             s.value(QStringLiteral("appearance/scroll_fps"), 12).toInt());
#endif
    // Note: panel_width is NOT pushed into the theme — window width is
    // controlled by applyFixedWidth() reading the setting directly.
    // Store saved heights independently of the theme's reloaded metrics.
    const auto preferred = [&](const QString &key) {
        bool ok = false;
        const auto value = s.value(key).toInt(&ok);
        return ok ? value : -1;
    };
    const int chartHeight = preferred(QStringLiteral("appearance/chart_height"));
    ThemePreferences::setPreferredHeights(*m_theme,
                                          chartHeight < 0 ? ThemePreferences::defaultChartHeight : chartHeight,
                                          preferred(QStringLiteral("appearance/krell_height")));
}

void MainWindow::restorePosition()
{
    // Width is fixed by setting; only the on-screen position is restored.
    QSettings s;
    const QPoint savedPos = s.value(QStringLiteral("window/pos")).toPoint();
    if (s.contains(QStringLiteral("window/pos"))) move(savedPos);
}

void MainWindow::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    if (m_positionSaveTimer)
        m_positionSaveTimer->start();
}

void MainWindow::persistPosition()
{
    QSettings s;
    s.setValue(QStringLiteral("window/pos"), pos());
    s.sync();
}

void MainWindow::onThemeChanged()
{
    // Change the native flag rather than hiding the widget on a live reload.
    if (auto *handle = windowHandle())
        handle->setFlags(themedWindowFlags(handle->flags(), *m_theme));
    else
        setWindowFlags(themedWindowFlags(windowFlags(), *m_theme));
    applyFixedWidth();
    fitToPanelStack();
    scheduleFitToPanelStack();
    update();
}

void MainWindow::applyTopStripFromTheme()
{
    if (!m_topStrip) return;
    int h = m_theme->metric(QStringLiteral("top_strip_height"), 0);
    if (h > 0 && m_frameReferenceWidth > 0
        && m_theme->metric(QStringLiteral("top_strip_keep_aspect"), 0) != 0) {
        const auto image = m_theme->surface(QStringLiteral("panel_bg_top")).image;
        const auto margins = m_layout->contentsMargins();
        const int referenceInnerWidth = qMax(0, m_frameReferenceWidth - margins.left() - margins.right());
        if (!image.isNull())
            h = qBound(1, qRound(referenceInnerWidth * (qreal(image.height()) / image.width())), 4096);
    }
    if (h > 0) {
        m_topStrip->setFixedHeight(h);
        m_topStrip->setVisible(true);
    } else {
        // Theme doesn't want a top strip — collapse the widget so it
        // takes zero pixels. setVisible(false) is enough; the layout
        // skips hidden children.
        m_topStrip->setVisible(false);
    }
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    persistPosition();
    QWidget::closeEvent(event);
    if (event->isAccepted())
        QCoreApplication::quit();
}

bool MainWindow::event(QEvent *e)
{
    if (e->type() == QEvent::UngrabMouse)
        m_dragging = false;
    const bool handled = QWidget::event(e);
    // A LayoutRequest lands whenever any child's size hint changes —
    // panels growing or shrinking on their own (player controls swapping
    // in for the launch link, banners toggling), not just explicit
    // rebuilds. Snap the window to the stack height so the theme frame
    // always fits the content exactly.
    if (e->type() == QEvent::LayoutRequest && m_layout) {
        const int h = m_layout->sizeHint().height();
        if (h > 0 && height() != h) {
            setMinimumHeight(0);
            setMaximumHeight(QWIDGETSIZE_MAX);
            resize(width(), h);
        }
    }
    return handled;
}

void MainWindow::paintEvent(QPaintEvent *)
{
    // Tile frame strips unless the theme opts into fitted artwork.
    QPainter p(this);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QColor backing = m_theme->color(QStringLiteral("panel_bg"), QColor(0, 0, 0));
    const bool transparent = m_theme->metric(QStringLiteral("window_transparent"), 0) != 0
        || backing.alpha() == 0;
    if (transparent) {
        // Clear the dirty region, including pixels an earlier animation frame painted.
        p.setCompositionMode(QPainter::CompositionMode_Source);
        p.fillRect(rect(), Qt::transparent);
        p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    const auto drawFrameTiles = [&](const QRect &area, const QPixmap &pix, QPoint offset = {}) {
        // At HiDPI, smooth tiling can wrap the inside edge of a rail onto
        // its transparent outside edge. These strips are not scaled.
        if (transparent) p.setRenderHint(QPainter::SmoothPixmapTransform, false);
        p.drawTiledPixmap(area, pix, offset);
        if (transparent) p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    };

    const QPixmap topPix    = m_theme->pixmap(QStringLiteral("frame_top"));
    QPixmap bottomPix = m_theme->pixmap(QStringLiteral("frame_bottom"));
    QPixmap leftPix   = m_theme->pixmap(QStringLiteral("frame_left"));
    QPixmap rightPix  = m_theme->pixmap(QStringLiteral("frame_right"));

    const int topH    = topPix.isNull()    ? 0 : topPix.height();
    const int bottomH = m_layout->contentsMargins().bottom();
    const int leftW   = leftPix.isNull()   ? 0 : leftPix.width();
    const int rightW  = rightPix.isNull()  ? 0 : rightPix.width();

    const auto topCap = m_theme->pixmap(QStringLiteral("window_bg_cap_top"));
    const auto bottomCap = m_theme->pixmap(QStringLiteral("window_bg_cap_bottom"));
    const auto capHeight = [&](const QPixmap &cap) {
        return !cap.isNull() && leftW + rightW > 0 && leftW + rightW <= width() && cap.width() >= leftW + rightW
            ? qMin(qRound(cap.deviceIndependentSize().height()), height() / 2) : 0;
    };
    const int topCapH = capHeight(topCap), bottomCapH = capHeight(bottomCap);
    QRegion backingRegion;
    if (topCapH || bottomCapH) {
        // The caps replace only the ends of the side strips, not the header/footer.
        backingRegion = QRegion(rect());
        const auto drawCaps = [&](const QPixmap &cap, int y, int h) {
            if (!h) return;
            if (leftW) {
                const QRect left(0, y, leftW, h);
                backingRegion -= left;
                p.drawPixmap(left, cap, QRect(0, 0, leftW, cap.height()));
            }
            if (rightW) {
                const QRect right(width() - rightW, y, rightW, h);
                backingRegion -= right;
                p.drawPixmap(right, cap, QRect(cap.width() - rightW, 0, rightW, cap.height()));
            }
        };
        p.save();
        p.setCompositionMode(QPainter::CompositionMode_Source);
        drawCaps(topCap, 0, topCapH);
        drawCaps(bottomCap, height() - bottomCapH, bottomCapH);
        p.restore();
    }
    if (!transparent) {
        if (topCapH || bottomCapH) {
            p.save();
            p.setClipRegion(backingRegion, Qt::IntersectClip);
            p.fillRect(rect(), backing);
            p.restore();
        } else {
            p.fillRect(rect(), backing);
        }
    }
    const auto chassis = m_theme->pixmap(QStringLiteral("window_bg"));
    if (!chassis.isNull()) {
        const int stackTop = m_topStrip && !m_topStrip->isHidden()
            ? qMax(topH, m_topStrip->geometry().bottom() + 1) : topH;
        const QRect stack(0, stackTop, width(), height() - bottomH - stackTop);
        if (!stack.isEmpty()) {
            const qreal sourceWidth = chassis.deviceIndependentSize().width();
            p.save();
            if (topCapH || bottomCapH) p.setClipRegion(backingRegion, Qt::IntersectClip);
            p.translate(stack.topLeft());
            p.scale(stack.width() / sourceWidth, 1);
            p.drawTiledPixmap(QRectF(0, 0, sourceWidth, stack.height()), chassis);
            p.restore();
        }
    }
    const QRect sharedCasing = syncHostClockCasing(false);
    if (!sharedCasing.isEmpty())
        Panel::paintCasing(p, *m_theme, QStringLiteral("panel_bg_host_clock"), this, sharedCasing);

    if (!topPix.isNull()) {
        if (topCapH) {
            p.save();
            p.setClipRegion(backingRegion, Qt::IntersectClip);
        }
        const QRect header(0, 0, width(), topH);
        if (m_theme->imageMode(QStringLiteral("frame_top")) == QStringLiteral("fit-full"))
            p.drawPixmap(fitFullFrame(header, topPix, true), topPix);
        else
            drawFrameTiles(header, topPix);
        if (topCapH) p.restore();
    }
    const auto animate = [this](QPixmap &staticImage, const QString &target, const QRect &rect) {
        const auto frame = m_theme->animationFrame(target, this, rect, staticImage.size());
        if (!frame.isNull()) staticImage = frame;
    };
    const bool scaledFooter = stretchBottomFrame(m_theme);
    if (!bottomPix.isNull() && bottomH > 0) {
        const bool fittedFooter = m_theme->imageMode(QStringLiteral("frame_bottom")) == QStringLiteral("fit-full");
        QRect footer = scaledFooter
            ? QRect(leftW, height() - bottomH, width() - leftW - rightW, bottomH)
            : QRect(0, height() - bottomH, width(), bottomH);
        if (fittedFooter) footer = fitFullFrame(footer, bottomPix, false);
        animate(bottomPix, QStringLiteral("images.frame_bottom"), footer);
        if (bottomCapH) {
            p.save();
            p.setClipRegion(backingRegion, Qt::IntersectClip);
        }
        if (scaledFooter || fittedFooter)
            p.drawPixmap(footer, bottomPix);
        else
            drawFrameTiles(footer, bottomPix);
        if (bottomCapH) p.restore();
    }

    const int sideTop    = qMax(topH, topCapH);
    const int sideBottom = qMin(scaledFooter ? height() : height() - bottomH, height() - bottomCapH);
    if (sideBottom > sideTop) {
        if (!leftPix.isNull()) {
            const QRect left(0, sideTop, leftW, sideBottom - sideTop);
            animate(leftPix, QStringLiteral("images.frame_left"), left);
            drawFrameTiles(left, leftPix, QPoint(0, sideTop - topH));
        }
        if (!rightPix.isNull()) {
            const QRect right(width() - rightW, sideTop, rightW, sideBottom - sideTop);
            animate(rightPix, QStringLiteral("images.frame_right"), right);
            drawFrameTiles(right, rightPix, QPoint(0, sideTop - topH));
        }
    }
}

void MainWindow::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_dragging = false;
        const auto *host = findLiveMonitor(QStringLiteral("host"));
        const QPoint position = event->globalPosition().toPoint();
        const auto hits = [&position](const QWidget *widget) {
            return widget && widget->isVisible()
                && widget->rect().contains(widget->mapFromGlobal(position));
        };
        // The top layout margin is exactly the painted frame_top strip.
        const QRect topFrame(0, 0, width(), m_layout->contentsMargins().top());
        // Check the press, not the cursor's later location during the drag.
        if (!hits(host ? host->widget : nullptr) && !hits(m_topStrip)
            && !topFrame.contains(mapFromGlobal(position))) {
            QWidget::mousePressEvent(event);
            return;
        }
        if (QWindow *wh = windowHandle()) {
            if (wh->startSystemMove()) {
                event->accept();
                return;
            }
        }
        m_dragging = true;
        m_dragOffset = position - frameGeometry().topLeft();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void MainWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (m_dragging && (event->buttons() & Qt::LeftButton)) {
        move(event->globalPosition().toPoint() - m_dragOffset);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void MainWindow::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_dragging) {
        m_dragging = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void MainWindow::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);

    QAction *settingsA = menu.addAction(QStringLiteral("Settings..."));
    connect(settingsA, &QAction::triggered, this, &MainWindow::showSettings);

    QAction *aotA = menu.addAction(QStringLiteral("Always on top"));
    aotA->setCheckable(true);
    aotA->setChecked(windowFlags().testFlag(Qt::WindowStaysOnTopHint));
    connect(aotA, &QAction::triggered, this, &MainWindow::toggleAlwaysOnTop);

    QMenu *themeMenu = menu.addMenu(QStringLiteral("Theme"));
    const QStringList themes = Theme::availableThemes();
    const QString currentName = m_theme->name();
    if (themes.isEmpty()) {
        QAction *none = themeMenu->addAction(QStringLiteral("(no themes found)"));
        none->setEnabled(false);
    } else {
        for (const QString &name : themes) {
            QAction *a = themeMenu->addAction(name);
            a->setCheckable(true);
            a->setChecked(name == currentName);
            connect(a, &QAction::triggered, this, [this, name]() {
                if (m_theme->load(name)) {
                    QSettings s;
                    s.setValue(QStringLiteral("theme/name"), name);
                    applySettingsOverridesToTheme();
                    // No rebuildPanels() here — Theme::themeChanged fires
                    // and every Panel/Decal/Krell/Chart already repaints
                    // itself, so chart history and per-monitor state are
                    // preserved across theme switches.
                }
            });
        }
    }

    menu.addSeparator();

    QAction *aboutA = menu.addAction(QStringLiteral("About krellix"));
    connect(aboutA, &QAction::triggered, this, &MainWindow::showAbout);

    QAction *quitA = menu.addAction(QStringLiteral("Quit"));
    connect(quitA, &QAction::triggered, qApp, &QApplication::quit);

    menu.popup(event->globalPos());
    QEventLoop loop;
    QObject::connect(&menu, &QMenu::aboutToHide, &loop, &QEventLoop::quit);
    loop.exec();
}

void MainWindow::toggleAlwaysOnTop()
{
    const bool now = !windowFlags().testFlag(Qt::WindowStaysOnTopHint);
    Qt::WindowFlags f = windowFlags();
    f.setFlag(Qt::WindowStaysOnTopHint, now);
    setWindowFlags(themedWindowFlags(f, *m_theme));
    show();

    QSettings s;
    s.setValue(QStringLiteral("window/always_on_top"), now);
}

void MainWindow::cycleThemeForward()  { cycleTheme(+1); }
void MainWindow::cycleThemeBackward() { cycleTheme(-1); }

void MainWindow::cycleTheme(int direction)
{
    const QStringList themes = Theme::availableThemes();
    if (themes.isEmpty()) return;

    const QString current = m_theme->name();
    int idx = themes.indexOf(current);
    if (idx < 0) idx = 0;
    const int n = themes.size();
    idx = ((idx + direction) % n + n) % n;
    const QString next = themes[idx];
    if (m_theme->load(next)) {
        QSettings().setValue(QStringLiteral("theme/name"), next);
        applySettingsOverridesToTheme();
    }
}

void MainWindow::showAbout()
{
    QMessageBox::about(this,
        QStringLiteral("About krellix"),
        QStringLiteral("krellix %1\n\nA themeable Qt 6 system monitor in the spirit of GKrellM.")
        .arg(QString::fromUtf8(KRELLIX_VERSION)));
}

void MainWindow::showSettings()
{
    auto *dlg = new SettingsDialog(m_theme, m_krellmailOAuth, this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    for (const auto &service : std::as_const(m_backgroundServices))
        dlg->addPluginSettingsPage(service.first, service.second->createSettingsPage(dlg));

    connect(dlg, &SettingsDialog::themeNameChanged, this,
            [this](const QString &name) {
                if (m_theme->load(name)) applySettingsOverridesToTheme();
            });
    connect(dlg, &SettingsDialog::alwaysOnTopChanged, this,
            [this](bool on) {
                Qt::WindowFlags f = windowFlags();
                f.setFlag(Qt::WindowStaysOnTopHint, on);
                setWindowFlags(themedWindowFlags(f, *m_theme));
                show();
            });
    connect(dlg, &SettingsDialog::settingsApplied, this,
            [this]() {
                refreshLiveSettings();
            });
    connect(dlg, &SettingsDialog::panelStackChanged, this,
            [this]() {
                applySettingsOverridesToTheme();
                rebuildPanels();
            });

    // QDialog::open() forces window modality (a sheet on macOS).
    dlg->show();
}

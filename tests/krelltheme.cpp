#include "sdk/KrellixBackgroundPlugin.h"
#include "sdk/KrellixPlugin.h"
#include "theme/Theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QListWidget>
#include <QPluginLoader>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc != 2) qFatal("Provide the path to the built KrellTheme module");
    QStandardPaths::setTestModeEnabled(true);
    QTemporaryDir fixture;
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path())) qFatal("Cannot isolate test");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, fixture.path());
    app.setOrganizationName(QStringLiteral("krelltheme-test"));
    app.setApplicationName(QStringLiteral("krellix-host-a"));

    const auto writeTheme = [](const QString &name, const QByteArray &manifest) {
        const auto dir = QStringLiteral("themes/") + name;
        if (!QDir().mkpath(dir)) qFatal("Cannot create theme fixture");
        QFile file(dir + QStringLiteral("/theme.json"));
        if (!file.open(QIODevice::WriteOnly) || file.write(manifest) != manifest.size())
            qFatal("Cannot write fixture");
    };
    const auto a = QStringLiteral("rotation-a");
    const auto b = QStringLiteral("rotation-b");
    const auto c = QStringLiteral("rotation-c");
    writeTheme(a, R"({"colors":{"text_primary":"#eeddaa"}})");
    writeTheme(b, "{");
    writeTheme(c, R"({"colors":{"text_primary":"#aabbcc"}})");

    QPluginLoader loader(QString::fromLocal8Bit(argv[1]));
    auto *module = loader.instance();
    auto *factory = qobject_cast<IKrellixBackgroundPlugin *>(module);
    auto *existing = qobject_cast<IKrellixPlugin *>(module);
    Theme theme;
    if (!factory || !existing || !existing->createMonitors(&theme, &app).isEmpty())
        qFatal("Expected a loadable background plugin with no panels");
    QSettings().setValue(QStringLiteral("theme/name"), a);
    if (!theme.load(a)) qFatal("Initial theme unavailable");
    int changes = 0;
    QObject::connect(&theme, &Theme::themeChanged, &app, [&] { ++changes; });
    if (theme.tryLoad(b) || theme.name() != a || changes != 0
        || theme.color(QStringLiteral("text_primary")) != QColor(QStringLiteral("#eeddaa")))
        qFatal("Invalid background theme changed the current appearance");

    const KrellixThemeActions actions{[] { return Theme::availableThemes(); },
                                      [&] { return theme.name(); },
                                      [&](const QString &name) { return theme.tryLoad(name); }};
    std::unique_ptr<KrellixBackgroundService> service(factory->createService(actions, nullptr));
    std::unique_ptr<QWidget> page(service->createSettingsPage(nullptr));
    auto *enabled = page->findChild<QCheckBox *>(QStringLiteral("krelltheme-enabled"));
    auto *interval = page->findChild<QSpinBox *>(QStringLiteral("krelltheme-interval"));
    auto *mode = page->findChild<QComboBox *>(QStringLiteral("krelltheme-order"));
    auto *list = page->findChild<QListWidget *>(QStringLiteral("krelltheme-themes"));
    auto *timer = service->findChild<QTimer *>(QStringLiteral("krelltheme-timer"));
    if (!enabled || !interval || !mode || !list || !timer || timer->isActive() || enabled->isChecked())
        qFatal("Missing settings controls or plugin was enabled by default");
    const auto tick = [&] {
        if (!QMetaObject::invokeMethod(timer, "timeout", Qt::DirectConnection))
            qFatal("Could not exercise timer callback");
    };
    const auto check = [list](const QString &name, bool selected) {
        const auto found = list->findItems(name, Qt::MatchExactly);
        if (found.size() != 1) qFatal("Installed theme missing from checklist");
        found.first()->setCheckState(selected ? Qt::Checked : Qt::Unchecked);
    };
    interval->setValue(5);
    enabled->setChecked(true);
    check(a, true);
    if (timer->isActive()) qFatal("One selected theme started the timer");
    check(b, true);
    check(c, true);
    if (!timer->isActive() || timer->interval() != 300000) qFatal("Interval not applied live");
    tick();
    if (theme.name() != c || changes != 1) qFatal("Did not skip corrupt theme and advance");
    tick();
    if (theme.name() != a || changes != 2) qFatal("Alphabetical rotation did not wrap");
    check(b, false);
    mode->setCurrentIndex(1);
    tick();
    if (theme.name() != c || changes != 3) qFatal("Shuffle repeated the current theme");
    if (QSettings().value(QStringLiteral("theme/name")).toString() != a)
        qFatal("Rotation replaced the saved manual theme");
    if (!QFile::remove(QStringLiteral("themes/rotation-a/theme.json"))) qFatal("Cannot remove fixture");
    tick();
    if (theme.name() != c || changes != 3) qFatal("Rotation did not ignore a removed theme");
    enabled->setChecked(false);
    if (timer->isActive()) qFatal("Disabling rotation left the timer running");

    app.setApplicationName(QStringLiteral("krellix-host-b"));
    const auto key = QStringLiteral("plugins/krelltheme/themes");
    if (QSettings().contains(key)) qFatal("Checklist leaked to a second profile");
    app.setApplicationName(QStringLiteral("krellix-host-a"));
    if (QSettings().value(key).toStringList() != QStringList{a, c}
        || QSettings().value(QStringLiteral("plugins/krelltheme/interval_minutes")).toInt() != 5)
        qFatal("The original profile did not retain its choices");
    qInfo("PASS: loadable plugin, live configuration, rotation, invalid themes, profile isolation");
}

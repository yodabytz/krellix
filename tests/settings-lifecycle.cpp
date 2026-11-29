#define main krellixMain
#include "../src/krellix/main.cpp"
#undef main
#include "krellix/SettingsDialog.h"
#include <QAbstractItemView>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLayout>
#include <QListWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QPalette>
#include <QPushButton>
#include <QScreen>
#include <QSizeGrip>
#include <QSpinBox>
#include <QStyleOptionComboBox>
#include <QTimer>
#include <QPointer>
#include <QTemporaryDir>
#include <QWindow>
#include <memory>
#include "sysdep/SensorDisplay.h"
#include "monitors/ClockMonitor.h"
#include "monitors/CpuMonitor.h"
#include "monitors/DiskMonitor.h"
#include "monitors/SensorsMonitor.h"
#include "widgets/Chart.h"
#include "widgets/Decal.h"
#include "widgets/Panel.h"

static void mouse(QWidget *target, QEvent::Type type, const QPoint &position,
                  Qt::MouseButton button, Qt::MouseButtons buttons)
{
    QMouseEvent event(type, target->mapFromGlobal(position), position,
                      button, buttons, Qt::NoModifier);
    QApplication::sendEvent(target, &event);
}

static void verifyDragHandle()
{
    Theme theme;
    MainWindow test(&theme, {QStringLiteral("host"), QStringLiteral("clock")});
    test.move(100, 100);
    test.show();
    QApplication::processEvents();
    auto *host = test.findChild<Panel *>(QStringLiteral("krellixHostnamePanel"));
    if (!host || !host->isVisible()) qFatal("Missing hostname panel drag handle");
    auto *hostLabel = host->findChild<Decal *>();
    if (!hostLabel) qFatal("Missing hostname label");
    const QPoint hostPos = hostLabel->mapToGlobal(hostLabel->rect().center());
    const QPoint original = test.pos();
    const QPoint delta(20, 15);
    for (Panel *panel : test.findChildren<Panel *>(QString(), Qt::FindDirectChildrenOnly)) {
        if (panel == host || !panel->isVisible()) continue;
        const QPoint from = panel->mapToGlobal(panel->rect().center());
        mouse(panel, QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
        mouse(panel, QEvent::MouseMove, hostPos, Qt::NoButton, Qt::LeftButton);
        mouse(panel, QEvent::MouseButtonRelease, hostPos, Qt::LeftButton, Qt::NoButton);
        if (test.pos() != original) qFatal("A drag starting outside the hostname moved the window");
    }
    mouse(hostLabel, QEvent::MouseButtonPress, hostPos, Qt::LeftButton, Qt::LeftButton);
    mouse(hostLabel, QEvent::MouseMove, hostPos + delta, Qt::NoButton, Qt::LeftButton);
    mouse(hostLabel, QEvent::MouseButtonRelease, hostPos + delta, Qt::LeftButton, Qt::NoButton);
    if (test.pos() != original + delta) qFatal("Dragging the hostname label did not move the window");
    mouse(hostLabel, QEvent::MouseMove, hostPos + delta * 2, Qt::NoButton, Qt::LeftButton);
    if (test.pos() != original + delta) qFatal("Drag remained active after release");
    qInfo("PASS: only the hostname panel can start a drag in a theme without a header");
}

static void verifyThemeHeaderDragHandles()
{
    QTemporaryDir fixture;
    const QDir previous = QDir::current();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path()))
        qFatal("Could not isolate the header drag test");
    const auto writeTheme = [](const QString &name, const QByteArray &manifest) {
        const QString path = QStringLiteral("themes/") + name;
        if (!QDir().mkpath(path)) qFatal("Could not create header fixture");
        QImage image(20, 8, QImage::Format_RGB32);
        image.fill(Qt::blue);
        if (!image.save(path + QStringLiteral("/strip.png"))) qFatal("Could not save header fixture");
        QFile file(path + QStringLiteral("/theme.json"));
        if (!file.open(QIODevice::WriteOnly) || file.write(manifest) != manifest.size())
            qFatal("Could not write header fixture");
    };
    writeTheme(QStringLiteral("drag-header"),
        R"({"metrics":{"top_strip_height":16},"surfaces":{"panel_bg_top":{"image":"strip.png"}}})");
    writeTheme(QStringLiteral("drag-frame"),
        R"({"images":{"frame_top":"strip.png","frame_left":"strip.png","frame_bottom":"strip.png"}})");
    writeTheme(QStringLiteral("drag-plain"), "{}");

    Theme theme;
    MainWindow window(&theme, {QStringLiteral("clock")});
    window.move(100, 100);
    window.show();
    const auto checkDrag = [&](QWidget *target, const QPoint &local, bool shouldMove,
                               Qt::MouseButton button = Qt::LeftButton) {
        const QPoint from = target->mapToGlobal(local);
        const QPoint origin = window.pos();
        const QPoint delta(18, 12);
        mouse(target, QEvent::MouseButtonPress, from, button, button);
        mouse(target, QEvent::MouseMove, from + delta, Qt::NoButton, button);
        mouse(target, QEvent::MouseButtonRelease, from + delta, button, Qt::NoButton);
        if (window.pos() != (shouldMove ? origin + delta : origin))
            qFatal("Unexpected drag result for %s at (%d, %d)", qPrintable(theme.name()), local.x(), local.y());
        mouse(target, QEvent::MouseMove, from + delta * 2, Qt::NoButton, button);
        if (window.pos() != (shouldMove ? origin + delta : origin))
            qFatal("Header drag remained active after release");
    };

    if (!theme.load(QStringLiteral("drag-header"))) qFatal("Could not load header fixture");
    QApplication::processEvents();
    auto *header = window.layout()->itemAt(0)->widget();
    if (!header || !header->isVisible() || header->height() != 16) qFatal("Top strip missing");
    checkDrag(header, header->rect().center(), true);
    checkDrag(header, header->rect().center(), false, Qt::RightButton);

    if (!theme.load(QStringLiteral("drag-frame"))) qFatal("Could not load frame fixture");
    QApplication::processEvents();
    if (header->isVisible() || window.layout()->contentsMargins().top() != 8)
        qFatal("Top frame fixture missing");
    checkDrag(&window, QPoint(window.width() / 2, 4), true);
    checkDrag(&window, QPoint(2, window.height() / 2), false);
    checkDrag(&window, QPoint(window.width() / 2, window.height() - 2), false);

    if (!theme.load(QStringLiteral("drag-plain"))) qFatal("Could not load plain fixture");
    QApplication::processEvents();
    if (header->isVisible() || window.layout()->contentsMargins().top() != 0)
        qFatal("Header did not disappear on theme switch");
    checkDrag(&window, QPoint(window.width() / 2, 4), false);
    if (!QDir::setCurrent(previous.absolutePath())) qFatal("Could not restore working directory");
    qInfo("PASS: theme strip and frame top can start a drag without a hostname, but side and bottom frames cannot");
}

static int completed = 0;

static void verifySharedHostClockCasing()
{
    Theme theme;
    MainWindow window(&theme, {QStringLiteral("host"), QStringLiteral("clock")});
    window.show();
    QApplication::processEvents();
    const auto panels = window.findChildren<Panel *>(QString(), Qt::FindDirectChildrenOnly);
    const auto shared = [&] {
        int count = 0;
        for (const auto *panel : panels)
            if (panel->property("krellSharedPanelCasing").toBool()) ++count;
        return count;
    };
    const int height = window.height();
    if (shared() != 0) qFatal("Legacy theme grouped the host and clock");
    theme.setMetric(QStringLiteral("host_clock_shared_casing"), 1);
    QApplication::processEvents();
    if (shared() != 2 || window.height() != height)
        qFatal("Shared casing did not preserve both monitor layouts");
    theme.setMetric(QStringLiteral("host_clock_shared_casing"), 0);
    QApplication::processEvents();
    if (shared() != 0 || window.height() != height)
        qFatal("Switching off shared casing did not restore the separate panels");
    theme.setMetric(QStringLiteral("host_clock_shared_casing"), 1);
    MainWindow clockOnly(&theme, {QStringLiteral("clock")});
    clockOnly.show();
    QApplication::processEvents();
    for (const auto *panel : clockOnly.findChildren<Panel *>())
        if (panel->property("krellSharedPanelCasing").toBool())
            qFatal("A standalone clock was stripped of its casing");
}

static void verifySavedHeightWinsOverTheme()
{
    QTemporaryDir fixture;
    const auto previousDir = QDir::currentPath();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path()))
        qFatal("Could not isolate preferred heights");
    const auto manifest = [](QString name, int height) {
        const auto path = QStringLiteral("themes/") + name;
        if (!QDir().mkpath(path)) qFatal("Cannot create size fixture");
        QFile file(path + QStringLiteral("/theme.json"));
        const auto json = QByteArray(R"({"metrics":{"chart_height":)") + QByteArray::number(height) + "}}";
        if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size())
            qFatal("Cannot write size fixture");
        return QFileInfo(file).canonicalFilePath();
    };
    manifest(QStringLiteral("tall"), 100);
    manifest(QStringLiteral("short"), 32);
    const auto key = QStringLiteral("appearance/chart_height");
    QSettings settings;
    const auto previous = settings.value(key);
    settings.remove(key);
    {
        Theme withoutSavedHeight;
        if (!withoutSavedHeight.load(QStringLiteral("tall"))) qFatal("Tall theme missing");
        MainWindow defaultWindow(&withoutSavedHeight, {QStringLiteral("clock")});
        Chart chart(&withoutSavedHeight);
        if (chart.sizeHint().height() != 32 || settings.contains(key))
            qFatal("Theme controlled chart height for a profile without a saved value");
        if (!QMetaObject::invokeMethod(&defaultWindow, "showSettings", Qt::DirectConnection))
            qFatal("Could not open height settings");
        auto *height = defaultWindow.findChild<QSpinBox *>(QStringLiteral("chart-height"));
        if (!height || height->value() != 32) qFatal("Settings do not show the profile default");
        height->setValue(56);
        if (settings.value(key).toInt() != 56 || chart.sizeHint().height() != 56)
            qFatal("Settings did not apply the chart height live");
    }
    settings.setValue(key, 80);
    Theme theme;
    if (!theme.load(QStringLiteral("tall"))) qFatal("Tall theme missing");
    MainWindow window(&theme, {QStringLiteral("clock")});
    Chart chart(&theme);
    if (chart.sizeHint().height() != 80) qFatal("Saved chart height not applied at startup");
    if (!theme.load(QStringLiteral("short")) || chart.sizeHint().height() != 80)
        qFatal("Theme selection replaced the saved chart height");
    const auto path = manifest(QStringLiteral("short"), 144);
    if (!QMetaObject::invokeMethod(&theme, "onFileChanged", Qt::DirectConnection, Q_ARG(QString, path))
        || chart.sizeHint().height() != 80)
        qFatal("Live theme reload replaced the saved chart height");
    Theme fresh;
    if (!fresh.load(QStringLiteral("short")) || fresh.metric(QStringLiteral("chart_height")) != 144)
        qFatal("Standalone theme metrics changed");
    if (previous.isValid()) settings.setValue(key, previous);
    else settings.remove(key);
    if (!QDir::setCurrent(previousDir)) qFatal("Could not restore working directory");
}

static void verifyAppearanceSelector(SettingsDialog &dialog, QComboBox &combo, const QString &pluginName)
{
    const auto select = [&](const QString &listName, const QString &label) {
        auto *list = dialog.findChild<QListWidget *>(listName);
        if (!list) qFatal("Settings lists missing");
        const auto items = list->findItems(label, Qt::MatchExactly);
        if (items.isEmpty()) qFatal("Could not open the plugin Settings page");
        list->setCurrentItem(items.first());
    };
    select(QStringLiteral("settings-page-list"), QStringLiteral("Plugins"));
    select(QStringLiteral("plugin-settings-list"), pluginName);
    const QSize initialSize = dialog.size();
    const int initialIndex = combo.currentIndex();
    dialog.show();
    for (int width : {initialSize.width(), dialog.minimumWidth()}) {
        dialog.resize(width, initialSize.height());
        QApplication::processEvents();
        if (!combo.isVisible()) qFatal("Appearance selector is not visible");
        for (int i = 0; i < combo.count(); ++i) {
            combo.setCurrentIndex(i);
            QStyleOptionComboBox option;
            option.initFrom(&combo);
            option.subControls = QStyle::SC_All;
            option.currentText = combo.currentText();
            const auto rect = combo.style()->subControlRect(QStyle::CC_ComboBox, &option,
                                                            QStyle::SC_ComboBoxEditField, &combo);
            if (rect.width() < combo.fontMetrics().horizontalAdvance(option.currentText)
                || rect.height() < combo.fontMetrics().height()) {
                qFatal("Appearance selection clips at dialog width %d: %s, field %dx%d", width,
                       qPrintable(option.currentText), rect.width(), rect.height());
            }
        }
        combo.showPopup();
        QApplication::processEvents();
        auto *view = combo.view();
        if (!view->isVisible() || view->textElideMode() != Qt::ElideNone)
            qFatal("Appearance selector must open a popup that shows the complete labels");
        for (int i = 0; i < combo.count(); ++i) {
            if (view->viewport()->width() < view->sizeHintForIndex(combo.model()->index(i, 0)).width())
                qFatal("Appearance popup clips %s", qPrintable(combo.itemText(i)));
        }
        combo.hidePopup();
    }
    combo.setCurrentIndex(initialIndex);
}

static void verifyMailAnimationSetting(Theme *theme)
{
    QTemporaryDir fixture;
    const QByteArray devPlugins = qgetenv("KRELLIX_DEV_PLUGINS");
    const QString previous = QDir::currentPath();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path()) || !QDir().mkdir(QStringLiteral("plugins")))
        qFatal("Cannot prepare KrellMail settings fixture");
    QFile installed(QStringLiteral("plugins/krellmail.so"));
    if (!installed.open(QIODevice::WriteOnly)) qFatal("Cannot mark KrellMail installed");
    installed.close();
    QFile weather(QStringLiteral("plugins/krellweather.so"));
    if (!weather.open(QIODevice::WriteOnly)) qFatal("Cannot mark KrellWeather installed");
    weather.close();
    qputenv("KRELLIX_DEV_PLUGINS", "1");
    const auto key = QStringLiteral("plugins/krellmail/icon_style");
    const auto weatherKey = QStringLiteral("plugins/krellweather/icon_mode");
    QSettings settings;
    settings.remove(key);
    {
        SettingsDialog dialog(theme, nullptr);
        auto *style = dialog.findChild<QComboBox *>(QStringLiteral("krellmail-icon-style"));
        auto *interval = dialog.findChild<QSpinBox *>(QStringLiteral("krellmail-update-interval"));
        if (!interval || interval->value() != 60000) qFatal("KrellMail settings show the wrong default interval");
        if (!style || style->count() != 3 || style->currentData().toString() != QLatin1String("envelope"))
            qFatal("KrellMail animation choices are missing from settings");
        verifyAppearanceSelector(dialog, *style, QStringLiteral("Krellmail"));
        const int tux = style->findData(QStringLiteral("tux"));
        if (tux < 0) qFatal("Missing Tux animation choice");
        style->setCurrentIndex(tux);
        int applied = 0;
        QObject::connect(&dialog, &SettingsDialog::settingsApplied, &dialog, [&] { ++applied; });
        if (!QMetaObject::invokeMethod(style, "activated", Qt::DirectConnection, Q_ARG(int, tux))
            || applied != 1 || settings.value(key).toString() != QLatin1String("tux"))
            qFatal("KrellMail animation choice did not apply");
    }
    {
        SettingsDialog dialog(theme, nullptr);
        auto *style = dialog.findChild<QComboBox *>(QStringLiteral("krellmail-icon-style"));
        if (!style || style->currentData().toString() != QLatin1String("tux"))
            qFatal("KrellMail animation choice was lost when reopening settings");

        auto *mode = dialog.findChild<QComboBox *>(QStringLiteral("krellweather-icon-mode"));
        if (!mode || mode->count() != 3 || mode->currentData().toString() != QLatin1String("color"))
            qFatal("Weather icon modes or default are missing");
        verifyAppearanceSelector(dialog, *mode, QStringLiteral("Krellweather"));
        for (const auto &value : {QStringLiteral("theme"), QStringLiteral("mono")}) {
            const int index = mode->findData(value);
            if (index < 0 || !QMetaObject::invokeMethod(mode, "activated", Qt::DirectConnection, Q_ARG(int, index))
                || settings.value(weatherKey).toString() != value)
                qFatal("Weather icon mode did not persist");
        }
    }
    {
        SettingsDialog dialog(theme, nullptr);
        const auto *mode = dialog.findChild<QComboBox *>(QStringLiteral("krellweather-icon-mode"));
        if (!mode || mode->currentData().toString() != QLatin1String("mono"))
            qFatal("Weather icon mode was lost when reopening settings");
    }
    settings.remove(key);
    settings.remove(weatherKey);
    if (devPlugins.isNull()) qunsetenv("KRELLIX_DEV_PLUGINS");
    else qputenv("KRELLIX_DEV_PLUGINS", devPlugins);
    if (!QDir::setCurrent(previous)) qFatal("Cannot restore working directory");
    qInfo("PASS: KrellMail animation preference is saved and restored in configuration");
}

static void verifyClockScroll(Theme *theme)
{
    ClockMonitor clock(theme);
    std::unique_ptr<QWidget> panel(clock.createWidget(nullptr));
    const auto labels = panel->findChildren<Decal *>(QString(), Qt::FindDirectChildrenOnly);
    if (labels.size() != 2 || labels.first()->text().isEmpty()) qFatal("Clock text missing");
    auto *timer = labels.first()->findChild<QTimer *>();
    if (!timer) qFatal("Clock scroll timer missing");

    panel->setFixedWidth(400);
    panel->show();
    QApplication::processEvents();
    if (timer->isActive()) qFatal("Clock scrolled even though it fit");

    panel->setFixedWidth(20);
    QApplication::processEvents();
    if (!timer->isActive()) qFatal("Clock did not scroll when it overflowed");

    panel->setFixedWidth(400);
    QApplication::processEvents();
    if (timer->isActive()) qFatal("Clock kept scrolling after it fit again");
    qInfo("PASS: clock scrolls only on overflow");
}

static void verifyFooterFrame()
{
    QTemporaryDir fixture;
    const auto current = QDir::currentPath();
    const auto path = fixture.path() + QStringLiteral("/themes/footer-frame-test");
    if (!fixture.isValid() || !QDir().mkpath(path) || !QDir::setCurrent(fixture.path()))
        qFatal("Could not prepare footer theme test");

    QImage footer(100, 20, QImage::Format_RGB32);
    footer.fill(Qt::red);
    for (int y = 0; y < footer.height(); ++y)
        for (int x = 50; x < footer.width(); ++x)
            footer.setPixelColor(x, y, Qt::blue);
    if (!footer.save(path + QStringLiteral("/footer.png"))) qFatal("Could not save footer artwork");

    QSettings settings;
    const auto widthKey = QStringLiteral("appearance/panel_width");
    const QVariant savedWidth = settings.value(widthKey);
    for (bool stretch : {false, true}) {
        QFile json(path + QStringLiteral("/theme.json"));
        const QByteArray data = stretch
            ? R"({"images":{"frame_bottom":{"image":"footer.png","mode":"stretch"}}})"
            : R"({"images":{"frame_bottom":"footer.png"}})";
        if (!json.open(QIODevice::WriteOnly) || json.write(data) != data.size())
            qFatal("Could not write footer theme test");
        json.close();
        Theme theme;
        if (!theme.load(QStringLiteral("footer-frame-test"))) qFatal("Could not load footer theme test");
        for (int width : {120, 240}) {
            settings.setValue(widthKey, width);
            MainWindow window(&theme, {QStringLiteral("clock")});
            window.show();
            QApplication::processEvents();
            const int expected = stretch ? width / 5 : footer.height();
            if (window.layout()->contentsMargins().bottom() != expected)
                qFatal("Footer height did not match its frame mode");
            const auto image = window.grab().toImage();
            const auto color = image.pixelColor(image.width() - 5, image.height() - 5);
            if (color != (stretch ? QColor(Qt::blue) : QColor(Qt::red)))
                qFatal("Footer did not paint in its configured frame mode");
        }
    }
    if (savedWidth.isValid()) settings.setValue(widthKey, savedWidth);
    else settings.remove(widthKey);
    if (!QDir::setCurrent(current)) qFatal("Could not restore test working directory");
    qInfo("PASS: proportional footer scales at 120 and 240; existing frames still tile");
}

static void verifyWidthOnlyResize()
{
    QTemporaryDir fixture;
    const QDir previous = QDir::current();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path())
        || !QDir().mkpath(QStringLiteral("themes/width-only")))
        qFatal("Could not prepare width fixture");
    const QString path = QStringLiteral("themes/width-only/");
    QImage artwork(240, 80, QImage::Format_RGB32);
    artwork.fill(Qt::blue);
    if (!artwork.save(path + QStringLiteral("frame.png"))) qFatal("Could not save width fixture artwork");
    const QByteArray manifest = R"({"metrics":{"top_strip_height":80,"top_strip_keep_aspect":1},
        "surfaces":{"panel_bg_top":{"image":"frame.png"}},
        "images":{"frame_bottom":{"image":"frame.png","mode":"stretch"}}})";
    QFile json(path + QStringLiteral("theme.json"));
    if (!json.open(QIODevice::WriteOnly) || json.write(manifest) != manifest.size())
        qFatal("Could not write width fixture");
    json.close();

    QSettings settings;
    const auto widthKey = QStringLiteral("appearance/panel_width");
    const auto referenceKey = QStringLiteral("appearance/frame_reference_width");
    const QVariant savedWidth = settings.value(widthKey);
    const QVariant savedReference = settings.value(referenceKey);
    settings.setValue(widthKey, 120);
    settings.remove(referenceKey);
    const auto verify = [](const MainWindow &window, int width, int height) {
        const auto *header = window.layout()->itemAt(0)->widget();
        if (window.width() != width || window.height() != height
            || !header || header->height() != 40 || window.layout()->contentsMargins().bottom() != 40)
            qFatal("Width change to %d altered the established vertical geometry", width);
    };
    int originalHeight = 0;
    {
        Theme theme;
        if (!theme.load(QStringLiteral("width-only"))) qFatal("Could not load width fixture");
        MainWindow window(&theme, {QStringLiteral("clock")});
        window.show();
        QApplication::processEvents();
        originalHeight = window.height();
        verify(window, 120, originalHeight);
        Chart chart(&theme);
        const int chartHeight = chart.sizeHint().height();
        if (!QMetaObject::invokeMethod(&window, "showSettings", Qt::DirectConnection))
            qFatal("Could not open width settings");
        auto *widthControl = window.findChild<QSpinBox *>(QStringLiteral("panel-width"));
        if (!widthControl || widthControl->value() != 120) qFatal("Missing width setting");
        for (int width : {240, 90, 320}) {
            widthControl->setValue(width);
            QApplication::processEvents();
            verify(window, width, originalHeight);
            if (chart.sizeHint().height() != chartHeight)
                qFatal("Width was applied to the chart height");
        }
        if (!theme.load(QStringLiteral("width-only"))) qFatal("Could not reload width fixture");
        QApplication::processEvents();
        verify(window, 320, originalHeight);
    }
    settings.sync();
    if (settings.value(referenceKey).toInt() != 120) qFatal("Frame sizing reference was not saved");
    {
        Theme theme;
        if (!theme.load(QStringLiteral("width-only"))) qFatal("Could not load restart fixture");
        MainWindow reopened(&theme, {QStringLiteral("clock")});
        reopened.show();
        QApplication::processEvents();
        verify(reopened, 320, originalHeight);
    }
    if (savedWidth.isValid()) settings.setValue(widthKey, savedWidth);
    else settings.remove(widthKey);
    if (savedReference.isValid()) settings.setValue(referenceKey, savedReference);
    else settings.remove(referenceKey);
    if (!QDir::setCurrent(previous.absolutePath())) qFatal("Could not restore the working directory");
    qInfo("PASS: changing only width preserves the header, footer, chart, and window heights after reload and restart");
}

static void verifyFittedFrameArtwork()
{
    QTemporaryDir fixture;
    const auto previous = QDir::currentPath();
    const auto dir = fixture.path() + QStringLiteral("/themes/fit-frame-test/");
    if (!fixture.isValid() || !QDir().mkpath(dir) || !QDir::setCurrent(fixture.path()))
        qFatal("Could not isolate the fitted frame test");
    QImage art(240, 80, QImage::Format_ARGB32);
    art.fill(Qt::red);
    for (int y = 0; y < art.height(); ++y)
        for (int x = 120; x < art.width(); ++x)
            art.setPixelColor(x, y, Qt::blue);
    if (!art.save(dir + QStringLiteral("frame.png"))) qFatal("Could not write fitted frame art");
    const QByteArray manifest = R"({"colors":{"panel_bg":"#00000000"},"images":{
        "frame_top":{"image":"frame.png","mode":"fit-full"},
        "frame_bottom":{"image":"frame.png","mode":"fit-full"}
    }})";
    QFile file(dir + QStringLiteral("theme.json"));
    if (!file.open(QIODevice::WriteOnly) || file.write(manifest) != manifest.size())
        qFatal("Could not write fitted frame theme");
    file.close();

    QSettings settings;
    const auto widthKey = QStringLiteral("appearance/panel_width");
    const auto referenceKey = QStringLiteral("appearance/frame_reference_width");
    const auto savedWidth = settings.value(widthKey);
    const auto savedReference = settings.value(referenceKey);
    settings.setValue(widthKey, 120);
    {
        Theme theme;
        if (!theme.load(QStringLiteral("fit-frame-test"))) qFatal("Could not load fitted frame theme");
        MainWindow window(&theme, {QStringLiteral("clock")});
        window.show();
        QApplication::processEvents();
        const int originalHeight = window.height();
        if (!QMetaObject::invokeMethod(&window, "showSettings", Qt::DirectConnection))
            qFatal("Could not open fitted frame Settings");
        auto *widthControl = window.findChild<QSpinBox *>(QStringLiteral("panel-width"));
        if (!widthControl) qFatal("Could not find the width control");
        for (int width : {120, 180, 240, 320, 120}) {
            widthControl->setValue(width);
            QApplication::processEvents();
            const auto margins = window.layout()->contentsMargins();
            const auto image = window.grab().toImage();
            const auto pixel = [&](int x, int y) {
                return image.pixelColor(qRound(x * image.devicePixelRatio()), qRound(y * image.devicePixelRatio()));
            };
            const int footerTop = originalHeight - margins.bottom();
            const int left = qMax(0, (width - art.width()) / 2);
            if (window.width() != width || window.height() != originalHeight
                || margins.top() != 80 || margins.bottom() != 80
                || pixel(left + 3, 75) != QColor(Qt::red)
                || pixel(width - left - 4, 75) != QColor(Qt::blue)
                || pixel(left + 3, footerTop + 4) != QColor(Qt::red)
                || pixel(width - left - 4, footerTop + 4) != QColor(Qt::blue))
                qFatal("Fitted artwork was clipped, tiled, off-center, or resized the window at %d", width);
            if (width < 240 && (pixel(width / 2, 5).alpha() || pixel(width / 2, originalHeight - 6).alpha()))
                qFatal("Fitted art was distorted or outer backing filled at narrow width");
            if (width > 240 && (pixel(0, 75).alpha() || pixel(width - 1, footerTop + 4).alpha()))
                qFatal("Fitted art was stretched instead of centered at wide width");
        }
    }
    if (savedWidth.isValid()) settings.setValue(widthKey, savedWidth);
    else settings.remove(widthKey);
    if (savedReference.isValid()) settings.setValue(referenceKey, savedReference);
    else settings.remove(referenceKey);
    if (!QDir::setCurrent(previous)) qFatal("Could not restore the working directory");
    qInfo("PASS: proportional full-width frame artwork and unchanged height through width changes");
}

static void verifyLiveCpuModes()
{
    const auto modeKey = QStringLiteral("monitors/cpu/mode");
    const auto secondCoreKey = QStringLiteral("monitors/cpu/7");
    QSettings settings;
    const auto savedMode = settings.value(modeKey);
    const auto savedSecondCore = settings.value(secondCoreKey);
    settings.setValue(modeKey, QStringLiteral("aggregate"));
    settings.setValue(secondCoreKey, true);
    CpuStat::setReadOverride(+[] {
        return QList<CpuSample>{{QStringLiteral("cpu"), -1, 500, 0, 0, 500},
                                {QStringLiteral("cpu2"), 2, 250, 0, 0, 250},
                                {QStringLiteral("cpu7"), 7, 250, 0, 0, 250}};
    });
    Theme theme;
    MainWindow window(&theme, {QStringLiteral("host"), QStringLiteral("cpu")});
    window.show();
    auto *cpu = window.findChild<CpuMonitor *>();
    auto *host = window.findChild<Panel *>(QStringLiteral("krellixHostnamePanel"));
    if (!cpu || !host || !QMetaObject::invokeMethod(&window, "showSettings", Qt::DirectConnection))
        qFatal("Could not open the live CPU settings fixture");
    auto *mode = window.findChild<QComboBox *>(QStringLiteral("cpu-mode"));
    auto *dialog = window.findChild<SettingsDialog *>();
    if (!mode || !dialog) qFatal("Missing CPU settings dialog");
    QCheckBox *secondCore = nullptr;
    for (auto *cb : dialog->findChildren<QCheckBox *>()) {
        if (cb->text() == QStringLiteral("cpu1")) secondCore = cb;
    }
    if (!secondCore) qFatal("Missing CPU core checkbox");

    const auto check = [&](int count, bool combined) {
        QApplication::processEvents();
        QList<Chart *> visible;
        for (auto *chart : window.findChildren<Chart *>()) {
            if (chart->isVisible()) visible.append(chart);
        }
        if (visible.size() != count
            || (count == 1 && visible.first()->accessibleName().contains(QStringLiteral("Avg  x2")) != combined))
            qFatal("Live CPU mode %s: expected %d visible charts, got %lld; first readout: %s",
                   qPrintable(mode->currentData().toString()), count, static_cast<long long>(visible.size()),
                   visible.isEmpty() ? "(none)" : qPrintable(visible.first()->accessibleName()));
        if (window.findChild<CpuMonitor *>() != cpu
            || window.findChild<Panel *>(QStringLiteral("krellixHostnamePanel")) != host)
            qFatal("CPU settings replaced the monitor or unrelated panel");
    };
    check(1, false);
    const auto select = [&](const QString &key, int count, bool combined = false) {
        const int row = mode->findData(key);
        if (row < 0) qFatal("CPU mode missing");
        mode->setCurrentIndex(row);
        if (settings.value(modeKey).toString() != key) qFatal("CPU mode did not save");
        check(count, combined);
    };
    select(QStringLiteral("combined"), 1, true);
    select(QStringLiteral("per-core"), 2);
    secondCore->setChecked(false);
    if (settings.value(secondCoreKey).toBool())
        qFatal("Core checkbox did not save the kernel CPU index");
    check(1, false);
    secondCore->setChecked(true);
    check(2, false);
    select(QStringLiteral("aggregate"), 1);
    select(QStringLiteral("combined"), 1, true);
    if (savedMode.isValid()) settings.setValue(modeKey, savedMode);
    else settings.remove(modeKey);
    if (savedSecondCore.isValid()) settings.setValue(secondCoreKey, savedSecondCore);
    else settings.remove(secondCoreKey);
    CpuStat::setReadOverride(nullptr);
}

static void verifyLiveDiskModes()
{
    const auto modeKey = QStringLiteral("monitors/disk/mode");
    const auto diskKey = QStringLiteral("monitors/disk");
    QSettings settings;
    const auto oldMode = settings.value(modeKey);
    const auto oldDisk = settings.value(diskKey);
    settings.setValue(modeKey, QStringLiteral("per-disk"));
    settings.setValue(diskKey, true);
    DiskStat::setReadOverride(+[] {
        return QList<DiskSample>{{QStringLiteral("fixture-drive-a"), 100, 100},
                                 {QStringLiteral("fixture-drive-b"), 200, 200}};
    });
    Theme theme;
    MainWindow window(&theme, {QStringLiteral("disk")});
    window.show();
    if (!QMetaObject::invokeMethod(&window, "showSettings", Qt::DirectConnection))
        qFatal("Could not open live disk settings");
    auto *mode = window.findChild<QComboBox *>(QStringLiteral("disk-mode"));
    if (!mode || window.findChildren<Chart *>().size() != 2)
        qFatal("Missing disk mode selector or the two original drive charts");
    mode->setCurrentIndex(mode->findData(QStringLiteral("composite")));
    if (settings.value(modeKey).toString() != QStringLiteral("composite")
        || window.findChildren<Chart *>().size() != 1)
        qFatal("Disk selection did not apply Composite immediately");
    mode->setCurrentIndex(mode->findData(QStringLiteral("per-disk")));
    if (window.findChildren<Chart *>().size() != 2)
        qFatal("Disk selection did not restore Per-drive panels immediately");
    DiskStat::setReadOverride(nullptr);
    if (oldMode.isValid()) settings.setValue(modeKey, oldMode);
    else settings.remove(modeKey);
    if (oldDisk.isValid()) settings.setValue(diskKey, oldDisk);
    else settings.remove(diskKey);
}

static void verifySettingsPalette()
{
    QTemporaryDir fixture;
    const QDir previous = QDir::current();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path()))
        qFatal("Could not prepare settings palette fixture");
    const auto write = [](const QString &name, const QByteArray &colors) {
        const auto path = QStringLiteral("themes/") + name;
        if (!QDir().mkpath(path)) qFatal("Could not create palette fixture");
        QFile file(path + QStringLiteral("/theme.json"));
        const auto json = QByteArray(R"({"colors":{"panel_bg":"#00000000","panel_border":"#00000000","text_primary":"#f1efff")")
            + colors + "}}";
        if (!file.open(QIODevice::WriteOnly) || file.write(json) != json.size())
            qFatal("Could not write palette fixture");
    };
    write(QStringLiteral("transparent-monitor"), {});
    write(QStringLiteral("violet-settings"), R"(,"settings_bg":"#25223a","settings_border":"#635b88")");
    write(QStringLiteral("title-colors"), R"(,"text_panel_title":"#d912e0","text_secondary":"#ffd933")");
    Theme theme;
    if (!theme.load(QStringLiteral("transparent-monitor"))) qFatal("Could not load transparent fixture");
    SettingsDialog dialog(&theme, nullptr);
    dialog.show();
    QApplication::processEvents();
    if (dialog.palette().color(QPalette::Window) != QColor("#222436")
        || dialog.palette().color(QPalette::WindowText) != QColor("#f1efff"))
        qFatal("Transparent monitor colors leaked into Settings");
    if (!theme.load(QStringLiteral("violet-settings"))) qFatal("Could not load violet fixture");
    QApplication::processEvents();
    if (dialog.palette().color(QPalette::Window) != QColor("#25223a")
        || !dialog.styleSheet().contains(QStringLiteral("#ff635b88"))
        || dialog.grab().toImage().pixelColor(3, 3) != QColor("#25223a"))
        qFatal("Settings colors did not apply to an open dialog");
    if (theme.color(QStringLiteral("panel_bg")).alpha() != 0)
        qFatal("Applying settings colors changed the monitor backdrop");
    dialog.resize(dialog.minimumSize());
    QApplication::processEvents();
    auto *buttons = dialog.findChild<QDialogButtonBox *>();
    auto *close = buttons ? buttons->button(QDialogButtonBox::Close) : nullptr;
    auto *grip = dialog.findChild<QSizeGrip *>();
    if (!close || !grip || !close->isVisible()
        || QRect(close->mapTo(&dialog, QPoint()), close->size()).intersects(
            QRect(grip->mapTo(&dialog, QPoint()), grip->size())))
        qFatal("Settings Close button is missing or overlaps the resize grip");
    const auto button = close->grab().toImage();
    const QColor outline = button.pixelColor(button.width() / 2, 0);
    if (outline == button.pixelColor(button.width() / 3, button.height() / 3)
        || outline != button.pixelColor(button.width() / 2, button.height() - 1)
        || outline != button.pixelColor(0, button.height() / 2)
        || outline != button.pixelColor(button.width() - 1, button.height() / 2))
        qFatal("Close did not paint its outline on all four sides");
    Panel panel(&theme);
    panel.setTitle(QStringLiteral("CPU"));
    auto *title = panel.findChild<Decal *>();
    auto *body = panel.addDecal(QStringLiteral("label"), QStringLiteral("text_secondary"));
    body->setText(QStringLiteral("Values"));
    panel.resize(180, panel.sizeHint().height());
    panel.show();
    const auto hasColor = [](QWidget *widget, QColor color) {
        const auto image = widget->grab().toImage().convertToFormat(QImage::Format_ARGB32);
        for (int y = 0; y < image.height(); ++y)
            for (int x = 0; x < image.width(); ++x)
            {
                const auto sample = image.pixelColor(x, y);
                if (sample.alpha() > 80 && qAbs(sample.red() - color.red()) <= 38
                    && qAbs(sample.green() - color.green()) <= 38
                    && qAbs(sample.blue() - color.blue()) <= 38)
                    return true;
            }
        return false;
    };
    if (!theme.load(QStringLiteral("title-colors"))) qFatal("Could not load title colors");
    QApplication::processEvents();
    if (!title || !hasColor(title, QColor("#d912e0"))
        || !hasColor(body, QColor("#ffd933")) || hasColor(body, QColor("#d912e0")))
        qFatal("Panel title color did not apply independently");
    if (!theme.load(QStringLiteral("violet-settings")) || hasColor(title, QColor("#d912e0")))
        qFatal("Title override leaked to a legacy theme");
    if (!QDir::setCurrent(previous.absolutePath())) qFatal("Could not restore working directory");
}

static QList<SensorReading> testSensorReadings;

static void verifySensorHeatColors()
{
    QSettings settings;
    const QHash<QString, QVariant> fixture {
        {QStringLiteral("monitors/sensors/display_mode"), 0},
        {QStringLiteral("monitors/sensors/show_all"), true},
        {QStringLiteral("monitors/sensors/warn_celsius"), 70},
        {QStringLiteral("monitors/sensors/crit_celsius"), 85},
    };
    QHash<QString, QVariant> previous;
    for (auto it = fixture.constBegin(); it != fixture.constEnd(); ++it) {
        previous.insert(it.key(), settings.value(it.key()));
        settings.setValue(it.key(), it.value());
    }
    const auto chip = QStringLiteral("probe");
    const auto label = QStringLiteral("Sample");
    const SensorReading temp{chip, label, 50, 60, 75, SensorReading::Temp};
    const SensorReading load{chip, label, 20, 0, 0, SensorReading::Percent};
    testSensorReadings = {temp, load};
    SensorStat::setReadOverride([] { return testSensorReadings; });
    Theme theme;
    SensorsMonitor monitor(&theme);
    const std::unique_ptr<QWidget> panel(monitor.createWidget(nullptr));
    panel->resize(230, 90);
    panel->show();
    QApplication::processEvents();
    Decal *row = nullptr;
    for (auto *decal : panel->findChildren<Decal *>())
        if (decal->text().startsWith(label)) row = decal;
    if (!row) qFatal("Sensor reading did not produce a row");
    const auto expect = [&](const QString &key) {
        monitor.tick();
        const QColor expected = theme.color(key);
        const auto image = row->grab().toImage();
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const auto pixel = image.pixelColor(x, y);
                if (qAbs(pixel.red() - expected.red()) <= 10
                    && qAbs(pixel.green() - expected.green()) <= 10
                    && qAbs(pixel.blue() - expected.blue()) <= 10)
                    return;
            }
        }
        qFatal("Sensor row did not paint with %s", qPrintable(key));
    };
    expect(QStringLiteral("accent_ok"));
    testSensorReadings[0].value = 60;
    expect(QStringLiteral("accent_warning"));
    testSensorReadings[0].value = 75;
    expect(QStringLiteral("accent_critical"));
    testSensorReadings[0] = temp;
    testSensorReadings[1].value = 74;
    expect(QStringLiteral("accent_warning"));
    testSensorReadings[1].value = 90;
    expect(QStringLiteral("accent_critical"));
    testSensorReadings[1] = load;
    expect(QStringLiteral("accent_ok"));
    testSensorReadings = {{chip, label, 1400, 0, 0, SensorReading::Fan}};
    expect(QStringLiteral("text_primary"));
    SensorStat::setReadOverride(nullptr);
    for (auto it = previous.constBegin(); it != previous.constEnd(); ++it) {
        if (it.value().isValid()) settings.setValue(it.key(), it.value());
        else settings.remove(it.key());
    }
}

static void verifyThemeWindowShadow()
{
    QTemporaryDir fixture;
    const auto current = QDir::currentPath();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path())) qFatal("Could not isolate shadow test");
    const auto writeTheme = [](const QString &name, const QByteArray &data) {
        const QString directory = QStringLiteral("themes/") + name;
        if (!QDir().mkpath(directory)) qFatal("Could not create shadow theme");
        QFile json(directory + QStringLiteral("/theme.json"));
        if (!json.open(QIODevice::WriteOnly) || json.write(data) != data.size())
            qFatal("Could not write shadow theme");
    };
    const auto flat = QStringLiteral("flat-window");
    const auto normal = QStringLiteral("native-shadow");
    writeTheme(flat, R"({"metrics":{"window_shadow":0}})");
    writeTheme(normal, R"({})");
    Theme theme;
    if (!theme.load(flat)) qFatal("Could not load shadowless theme");
    MainWindow window(&theme, {QStringLiteral("host")});
    window.move(100, 100);
    window.show();
    QApplication::processEvents();
    const auto hasNoShadow = [&] {
        return window.windowHandle() && window.windowHandle()->flags().testFlag(Qt::NoDropShadowWindowHint);
    };
    if (!hasNoShadow()) qFatal("Theme shadow opt-out missing on startup");
    const auto original = window.geometry();
    if (!theme.load(normal) || hasNoShadow() || !window.isVisible() || window.geometry() != original)
        qFatal("Switching themes did not restore the default shadow without moving or hiding the window");
    if (!theme.load(flat) || !hasNoShadow() || !window.isVisible() || window.geometry() != original)
        qFatal("Live theme switch did not suppress the shadow");
    QSettings settings;
    const auto key = QStringLiteral("window/always_on_top");
    const auto saved = settings.value(key);
    QMetaObject::invokeMethod(&window, "toggleAlwaysOnTop", Qt::DirectConnection);
    if (!hasNoShadow()) qFatal("Always-on-top change lost theme shadow preference");
    if (saved.isValid()) settings.setValue(key, saved);
    else settings.remove(key);
    if (!QDir::setCurrent(current)) qFatal("Could not restore shadow test working directory");
    qInfo("PASS: window shadow opt-out applies at startup and live without changing default themes");
}

static void verifyChassisBackground()
{
    QTemporaryDir fixture;
    const auto previous = QDir::currentPath();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path())) qFatal("Could not isolate chassis test");
    for (const auto &id : {QStringLiteral("chassis-base"), QStringLiteral("chassis-textured"),
                           QStringLiteral("chassis-capped")}) {
        const auto path = QStringLiteral("themes/") + id + QLatin1Char('/');
        if (!QDir().mkpath(path)) qFatal("Could not create chassis theme");
        const auto save = [&](const QString &name, QSize size, QColor color) {
            QImage image(size, QImage::Format_ARGB32);
            image.fill(color);
            if (!image.save(path + name)) qFatal("Could not save chassis fixture");
        };
        save(QStringLiteral("header.png"), QSize(20, 10), Qt::yellow);
        save(QStringLiteral("footer.png"), QSize(20, 8), Qt::cyan);
        save(QStringLiteral("spacer.png"), QSize(6, 8), Qt::transparent);
        QImage pattern(5, 3, QImage::Format_RGB32);
        pattern.fill(Qt::red);
        for (int x = 0; x < pattern.width(); ++x) pattern.setPixelColor(x, 1, Qt::blue);
        if (!pattern.save(path + QStringLiteral("pattern.png"))) qFatal("Could not save chassis backing");
        QImage cap(20, 6, QImage::Format_ARGB32);
        cap.fill(Qt::magenta);
        for (const auto &pt : {QPoint(0, 0), QPoint(19, 0), QPoint(0, 5), QPoint(19, 5)})
            cap.setPixelColor(pt, Qt::transparent);
        if (!cap.save(path + QStringLiteral("cap.png"))) qFatal("Could not save chassis cap");
        const QByteArray data = R"({"metrics":{"top_strip_height":14,"panel_border":0},
          "colors":{"panel_bg":"#101010"},"surfaces":{"panel_bg_top":{"image":"header.png","slice":0}},
          "images":{"frame_left":"spacer.png","frame_right":"spacer.png","frame_bottom":"footer.png")"
          + QByteArray(id != QStringLiteral("chassis-base") ? R"(,"window_bg":"pattern.png")" : "")
          + QByteArray(id == QStringLiteral("chassis-capped")
              ? R"(,"window_bg_cap_top":"cap.png","window_bg_cap_bottom":"cap.png")" : "") + "}}";
        QFile json(path + QStringLiteral("theme.json"));
        if (!json.open(QIODevice::WriteOnly) || json.write(data) != data.size())
            qFatal("Could not write chassis theme");
    }
    Theme theme;
    if (!theme.load(QStringLiteral("chassis-base"))) qFatal("Could not load plain chassis");
    MainWindow window(&theme, {QStringLiteral("clock")});
    window.show();
    QApplication::processEvents();
    const auto before = window.grab().toImage();
    const auto margins = window.layout()->contentsMargins();
    const auto content = window.layout()->itemAt(window.layout()->count() - 1)->geometry();
    if (!theme.load(QStringLiteral("chassis-textured"))) qFatal("Could not load textured chassis");
    QApplication::processEvents();
    const auto after = window.grab().toImage();
    const auto dpr = after.devicePixelRatio();
    const auto sample = [dpr](const QImage &image, int x, int y) {
        return image.pixelColor(qFloor((x + .5)*dpr), qFloor((y + .5)*dpr));
    };
    const auto matchesTile = [&](int x, int y, QColor expected) {
        const auto actual = sample(after, x, y);
        return qAbs(actual.red() - expected.red()) <= 2 && qAbs(actual.green() - expected.green()) <= 2
            && qAbs(actual.blue() - expected.blue()) <= 2;
    };
    if (before.size() != after.size() || margins != window.layout()->contentsMargins()
        || content != window.layout()->itemAt(window.layout()->count() - 1)->geometry()
        || sample(before, 2, 16) != QColor("#101010")
        || !matchesTile(2, 16, Qt::red) || !matchesTile(2, 17, Qt::red)
        || !matchesTile(2, 18, Qt::blue) || !matchesTile(window.width() - 2, 18, Qt::blue)
        || sample(after, 15, 3) != Qt::yellow || sample(after, 15, window.height() - 2) != Qt::cyan
        || sample(after, content.left() + 1, content.top() + 1) != QColor("#101010"))
        qFatal("Chassis geometry/paint mismatch: layout=%d rows=%s/%s,%s,%s,%s header=%s footer=%s face=%s",
               int(content == window.layout()->itemAt(window.layout()->count() - 1)->geometry()),
               qPrintable(sample(before, 2, 16).name()), qPrintable(sample(after, 2, 16).name()),
               qPrintable(sample(after, 2, 17).name()), qPrintable(sample(after, 2, 18).name()),
               qPrintable(sample(after, window.width() - 2, 18).name()),
               qPrintable(sample(after, 15, 3).name()), qPrintable(sample(after, 15, window.height() - 2).name()),
               qPrintable(sample(after, content.left() + 1, content.top() + 1).name()));
    if (!theme.load(QStringLiteral("chassis-capped"))) qFatal("Could not load capped chassis");
    QApplication::processEvents();
    const auto capped = window.grab().toImage();
    if (capped.size() != after.size() || margins != window.layout()->contentsMargins()
        || content != window.layout()->itemAt(window.layout()->count() - 1)->geometry()
        || sample(capped, 0, 0).alpha() != 0 || sample(capped, window.width() - 1, window.height() - 1).alpha() != 0
        || sample(capped, 2, 2) != Qt::magenta || sample(capped, window.width() - 2, window.height() - 2) != Qt::magenta
        || sample(capped, 15, 3) != Qt::yellow || sample(capped, 15, window.height() - 2) != Qt::cyan
        || sample(capped, 2, 18) != sample(after, 2, 18))
        qFatal("Chassis cap mismatch: alphas=%d/%d cap=%s/%s header=%s footer=%s backdrop=%s",
               sample(capped, 0, 0).alpha(), sample(capped, window.width() - 1, window.height() - 1).alpha(),
               qPrintable(sample(capped, 2, 2).name()), qPrintable(sample(capped, window.width() - 2, window.height() - 2).name()),
               qPrintable(sample(capped, 15, 3).name()), qPrintable(sample(capped, 15, window.height() - 2).name()),
               qPrintable(sample(capped, 2, 18).name()));
    if (!QDir::setCurrent(previous)) qFatal("Could not restore working directory");
}

static void verifyTransparentWindow()
{
    QTemporaryDir fixture;
    const auto previous = QDir::currentPath();
    if (!fixture.isValid() || !QDir::setCurrent(fixture.path()))
        qFatal("Could not isolate the transparency test");
    const auto legacy = QStringLiteral("legacy-frame-test");
    const auto clear = QStringLiteral("transparent-frame-test");
    const auto legacyClear = QStringLiteral("transparent-color-test");
    for (const auto &name : {legacy, clear, legacyClear}) {
        const auto dir = QStringLiteral("themes/") + name + QLatin1Char('/');
        if (!QDir().mkpath(dir)) qFatal("Could not create transparency theme");
        QImage rail(8, 8, QImage::Format_ARGB32_Premultiplied);
        rail.fill(Qt::transparent);
        QPainter edge(&rail);
        edge.fillRect(QRect(7, 0, 1, 8), Qt::cyan);
        edge.end();
        QImage sheet(16, 8, QImage::Format_ARGB32_Premultiplied);
        sheet.fill(Qt::transparent);
        QPainter frames(&sheet);
        frames.drawImage(0, 0, rail);
        frames.drawImage(8, 0, rail);
        frames.fillRect(QRect(2, 0, 3, 8), Qt::red);
        frames.end();
        if (!rail.save(dir + QStringLiteral("rail.png")) || !sheet.save(dir + QStringLiteral("blink.png")))
            qFatal("Could not write transparency artwork");
        QFile json(dir + QStringLiteral("theme.json"));
        const QByteArray manifest = R"({"metrics":{"panel_border":0,"window_shadow":0,"window_transparent":)"
            + QByteArray(name == clear ? "1" : "0") + R"(},"colors":{"panel_bg":")"
            + QByteArray(name == legacyClear ? "#00000000" : "#15231c")
            + R"("},"images":{"frame_left":"rail.png"}})";
        if (!json.open(QIODevice::WriteOnly) || json.write(manifest) != manifest.size())
            qFatal("Could not write transparency theme");
        QFile animation(dir + QStringLiteral("animation.json"));
        const QByteArray motion = R"({"version":1,"animations":{"rail":{"target":"images.frame_left",
            "trigger":"continuous","sheet":"blink.png","fallback":"rail.png","frame_width":8,
            "frame_height":8,"frames":2,"fps":10,"layout":"horizontal","loop":true}}})";
        if (!animation.open(QIODevice::WriteOnly) || animation.write(motion) != motion.size())
            qFatal("Could not write animated transparency fixture");
    }
    QSettings settings;
    const auto motionKey = QStringLiteral("appearance/theme_motion");
    const auto savedMotion = settings.value(motionKey);
    settings.setValue(motionKey, QStringLiteral("off"));
    Theme theme;
    if (!theme.load(legacy)) qFatal("Could not load legacy transparency fixture");
    MainWindow window(&theme, {QStringLiteral("host")});
    window.show();
    QApplication::processEvents();
    const auto makeBacking = [&] {
        QImage result(window.size() * 2, QImage::Format_ARGB32_Premultiplied);
        result.setDevicePixelRatio(2);
        result.fill(Qt::magenta);
        return result;
    };
    const auto paint = [&](QImage &backing, const QRegion &region = {}) {
        QPainter painter(&backing);
        window.render(&painter, QPoint(), region, QWidget::DrawChildren);
    };
    const QColor panelColor("#15231c");
    auto backing = makeBacking();
    paint(backing);
    if (backing.pixelColor(6, 8) != panelColor)
        qFatal("Legacy theme lost its opaque backing (%s at 6,8; window %dx%d)",
               qPrintable(backing.pixelColor(6, 8).name(QColor::HexArgb)), window.width(), window.height());
    if (!theme.load(clear)) qFatal("Could not opt into a clear window");
    QApplication::processEvents();
    paint(backing);
    if (backing.pixelColor(0, 8).alpha() || backing.pixelColor(6, 8).alpha()
        || backing.pixelColor(15, 8) != Qt::cyan || backing.pixelColor(17, 2) != panelColor)
        qFatal("Bad 2x window, rail or panel alpha: %s %s %s %s",
               qPrintable(backing.pixelColor(0, 8).name(QColor::HexArgb)),
               qPrintable(backing.pixelColor(6, 8).name(QColor::HexArgb)),
               qPrintable(backing.pixelColor(15, 8).name(QColor::HexArgb)),
               qPrintable(backing.pixelColor(17, 2).name(QColor::HexArgb)));

    theme.setMotion(Theme::Motion::Full);
    QElapsedTimer clock;
    clock.start();
    bool lit = false;
    bool cleared = false;
    const QRegion strip(0, 0, 8, window.height());
    while (!cleared && clock.elapsed() < 1800) {
        paint(backing, strip);
        const auto led = backing.pixelColor(6, 8);
        lit |= led == Qt::red;
        cleared |= lit && led.alpha() == 0;
        if (backing.pixelColor(0, 8).alpha() || backing.pixelColor(17, 2) != panelColor)
            qFatal("Partial frame repaint damaged the perimeter or neighboring panel");
        QEventLoop wait;
        QTimer::singleShot(22, &wait, &QEventLoop::quit);
        wait.exec();
    }
    if (!cleared) qFatal("A transparent animation frame did not erase the previous LED");
    theme.setMotion(Theme::Motion::Off);

    const auto appearance = QStringLiteral("appearance");
    const auto savedWidth = settings.value(appearance + QStringLiteral("/panel_width"));
    const auto savedRef = settings.value(appearance + QStringLiteral("/frame_reference_width"));
    const auto oldWidth = window.width();
    if (!QMetaObject::invokeMethod(&window, "showSettings", Qt::DirectConnection))
        qFatal("Could not open resize controls");
    auto *width = window.findChild<QSpinBox *>(QStringLiteral("panel-width"));
    if (!width) qFatal("Resize control missing");
    width->setValue(oldWidth + 40);
    QApplication::processEvents();
    backing = makeBacking();
    paint(backing);
    if (window.width() != oldWidth + 40 || backing.pixelColor(0, 8).alpha()
        || backing.pixelColor(17, 2) != panelColor)
        qFatal("Resizing lost window transparency or panel color");
    if (!theme.load(legacy)) qFatal("Could not restore legacy transparency fixture");
    paint(backing);
    if (backing.pixelColor(6, 8) != panelColor)
        qFatal("Switching back did not restore the legacy opaque backing");
    if (!theme.load(legacyClear)) qFatal("Could not load the alpha-zero legacy fixture");
    paint(backing);
    if (backing.pixelColor(0, 8).alpha() || backing.pixelColor(6, 8).alpha())
        qFatal("The legacy transparent panel color left an opaque window backing");
    const auto restore = [&](const QString &key, const QVariant &value) {
        if (value.isValid()) settings.setValue(key, value);
        else settings.remove(key);
    };
    restore(appearance + QStringLiteral("/panel_width"), savedWidth);
    restore(appearance + QStringLiteral("/frame_reference_width"), savedRef);
    restore(motionKey, savedMotion);
    if (!QDir::setCurrent(previous)) qFatal("Could not restore transparency test working directory");
    qInfo("PASS: transparent perimeter, opaque panels, HiDPI rail edges, animated repaint, resize and theme switching");
}

static void exercise()
{
    MainWindow *window = nullptr;
    for (QWidget *widget : QApplication::topLevelWidgets())
        if (auto *candidate = qobject_cast<MainWindow *>(widget)) window = candidate;
    if (!window) qFatal("Main window missing");
#ifdef Q_OS_MACOS
    if (!isMacAccessoryApplication()) qFatal("Mac monitor unexpectedly appears in Dock");
    if (window->windowType() != Qt::Window) qFatal("Main window must remain a normal Mac window");
#endif
    static bool diskChecked = false;
    if (!diskChecked) {
        diskChecked = true;
        auto *existing = window->findChild<MonitorBase *>();
        if (!existing) qFatal("No monitor for disk test theme");
        verifyDragHandle();
        verifyThemeHeaderDragHandles();
        verifySharedHostClockCasing();
        verifySavedHeightWinsOverTheme();
        verifyClockScroll(existing->theme());
        verifyMailAnimationSetting(existing->theme());
        verifyFooterFrame();
        verifyWidthOnlyResize();
        verifyFittedFrameArtwork();
        verifyLiveCpuModes();
        verifyLiveDiskModes();
        verifySettingsPalette();
        verifySensorHeatColors();
        verifyThemeWindowShadow();
        verifyChassisBackground();
        verifyTransparentWindow();
        DiskMonitor disk(existing->theme());
        DiskStat::setReadOverride([]() { return QList<DiskSample>{}; });
        QWidget *panel = disk.createWidget(nullptr);
        DiskStat::setReadOverride([]() { DiskSample s; s.name = QStringLiteral("vda"); s.sectorsRead = 100; return QList<DiskSample>{s}; });
        disk.tick();
        for (auto *label : panel->findChildren<Decal *>())
            if (label->text().contains(QStringLiteral("no whole disks"))) qFatal("Disk panel stayed empty after remote sample");
        const auto *chart = panel->findChild<Chart *>();
        if (!chart || !chart->accessibleName().startsWith(QStringLiteral("R ")))
            qFatal("Remote disk chart readout never appeared");
        DiskStat::setReadOverride([]() { return QList<DiskSample>{}; });
        disk.tick();
        bool foundEmpty = false;
        for (auto *label : panel->findChildren<Decal *>())
            if (label->text().contains(QStringLiteral("no whole disks"))) foundEmpty = true;
        if (!foundEmpty || panel->findChild<Chart *>()) qFatal("Disconnected disk left stale panel");
        delete panel;
        DiskStat::setReadOverride(nullptr);
    }
    static bool moved = false;
    if (!moved) {
        moved = true;
        window->move(42, 73);
        QTimer::singleShot(400, qApp, exercise);
        return;
    }
    if (QSettings().value(QStringLiteral("window/pos")).toPoint() != QPoint(42, 73))
        qFatal("Window position was not saved before closing");
    if (completed == 3) {
        if (!window->isVisible()) qFatal("Main window disappeared");
        window->close(); // Explicit main-window close must still exit.
        return;
    }
    QMetaObject::invokeMethod(window, "showSettings", Qt::DirectConnection);
    auto *dialog = window->findChild<SettingsDialog *>();
    if (!dialog) qFatal("Settings missing");
    const QSize available = window->screen()->availableGeometry().size();
    const QSize expected = QSize(920, 740).boundedTo(available - QSize(24, 56));
    if (dialog->width() < expected.width() || dialog->height() < expected.height()
        || dialog->width() > available.width() || dialog->height() > available.height())
        qFatal("Settings did not open at the larger size within the screen");
    if (dialog->isModal() || dialog->windowModality() != Qt::NonModal)
        qFatal("Settings must not attach as a modal sheet");
#ifdef Q_OS_WIN
    if (completed == 0) {
        auto *monitor = window->findChild<MonitorBase *>();
        if (!monitor) qFatal("No monitor for scroll test theme");
        Decal label(monitor->theme(), QStringLiteral("label"), QStringLiteral("text_primary"));
        label.resize(32, 24);
        label.show();
        auto *timer = label.findChild<QTimer *>();
        label.setText(QStringLiteral("i"));
        if (!timer || timer->isActive()) qFatal("Text that fits should not scroll");
        label.setText(QStringLiteral("A long label that cannot fit in thirty-two pixels"));
        if (!timer->isActive()) qFatal("Overflowing text did not start scrolling");
        QSettings().setValue(QStringLiteral("appearance/scroll_fps"), 20);
        QMetaObject::invokeMethod(dialog, "settingsApplied", Qt::DirectConnection);
        QMetaObject::invokeMethod(&label, "onScrollTick", Qt::DirectConnection);
        if (timer->interval() != 50) qFatal("Live scroll settings were not applied");
        label.hide();
        if (timer->isActive()) qFatal("Hidden text should not keep scrolling");
    }
#endif
    const QPoint original = window->pos();
    dialog->move(dialog->pos() + QPoint(30, 40));
    if (window->pos() != original) qFatal("Moving settings moved the monitor");
    QPointer<SettingsDialog> guard(dialog);
    QObject::connect(dialog, &QObject::destroyed, qApp, [] {
        ++completed;
        QTimer::singleShot(0, qApp, exercise);
    });
    QTimer::singleShot(0, dialog, [dialog]() {
        if (completed == 0) dialog->close();
        else if (completed == 1) dialog->reject(); // Escape path
        else dialog->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Close)->click();
    });
    QTimer::singleShot(2000, qApp, [guard]() {
        if (guard) qFatal("Settings dialog was not destroyed");
    });
}
static void scheduleTest() { QTimer::singleShot(100, exercise); }
Q_COREAPP_STARTUP_FUNCTION(scheduleTest)

int main(int argc, char **argv)
{
    SensorReading a, b, disk;
    a.chip = b.chip = QStringLiteral("coretemp");
    a.label = QStringLiteral("Core 0"); a.value = 50;
    b.label = QStringLiteral("Core 1"); b.value = 80; b.critC = 100;
    disk.chip = QStringLiteral("nvme"); disk.label = QStringLiteral("Composite"); disk.value = 40;
    const QList<SensorReading> input{a, b, disk};
    const auto compact = sensorDisplayReadings(input, false);
    if (compact.size() != 2 || compact[0].value != 80 || compact[0].critC != 100
        || compact[0].label != QStringLiteral("CPU") || compact[1].value != 40)
        qFatal("Compact sensors lost maximum temperature or mixed chip readings");
    if (sensorDisplayReadings(input, true).size() != 3
        || !sensorDisplayReadings({}, false).isEmpty()) qFatal("Detailed/empty sensor regression");
    QTemporaryDir config;
    qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    const int result = krellixMain(argc, argv);
    if (completed != 3) {
        qCritical("FAIL: application exited after closing settings (%d/3 completed)", completed);
        return 1;
    }
    QSettings base(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("isolation-test"), QStringLiteral("krellix"));
    base.setValue(QStringLiteral("theme/name"), QStringLiteral("base"));
    base.sync();
    migrateLegacySettings(QStringLiteral("isolation-test"), QStringLiteral("krellix-host-a"), QStringLiteral("krellix"));
    QSettings first(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("isolation-test"), QStringLiteral("krellix-host-a"));
    first.setValue(QStringLiteral("theme/name"), QStringLiteral("custom-a"));
    first.sync();
    migrateLegacySettings(QStringLiteral("isolation-test"), QStringLiteral("krellix-host-b"), QStringLiteral("krellix"));
    migrateLegacySettings(QStringLiteral("isolation-test"), QStringLiteral("krellix-host-a"), QStringLiteral("krellix"));
    QSettings reopened(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("isolation-test"), QStringLiteral("krellix-host-a"));
    QSettings second(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("isolation-test"), QStringLiteral("krellix-host-b"));
    if (reopened.value(QStringLiteral("theme/name")).toString() != QStringLiteral("custom-a")
        || second.value(QStringLiteral("theme/name")).toString() != QStringLiteral("base")) qFatal("Instance settings leaked or were overwritten");
    qInfo("PASS: settings lifecycle and independent persistent instance settings");
    return result;
}

#include "remote/RemoteSource.h"
#include "SettingsDialog.h"

#include "krellix/KrellmailOAuthBroker.h"
#include "krellix/PluginLoader.h"
#include "sysdep/CpuStat.h"
#include "sysdep/DiskStat.h"
#include "sysdep/NetStat.h"
#include "theme/Theme.h"
#include "theme/ThemePreferences.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPalette>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSizeGrip>
#include <QSet>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStackedWidget>
#include <QStringList>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

constexpr int kMinPanelWidth   = 80;
constexpr int kMaxPanelWidth   = 600;
constexpr int kMinKrellHeight  = 4;
constexpr int kMaxKrellHeight  = 64;
constexpr int kMinChartHeight  = 12;
constexpr int kMaxChartHeight  = 200;
constexpr int kMinUpdateMs     = 100;
constexpr int kMaxUpdateMs     = 10000;
constexpr int kMinPluginUpdateMs = 1000;
constexpr int kMaxPluginUpdateMs = 300000;
constexpr int kMinScrollPps    = 5;
constexpr int kMaxScrollPps    = 200;
constexpr int kDefaultScrollPps = 30;
constexpr int kMaxKrellmailAccounts = 10;
constexpr int kMaxStockSymbols = 10;

// Mirrors the same helper inside KrellmoonPlugin.cpp — kept duplicated so the
// settings dialog and the plugin agree on the default checkbox state on the
// first launch (before the user has set the QSettings key explicitly). The
// list is small and stable; sync if either copy changes.
bool krellmoonDefaultSouthernHemisphereFromLocale()
{
    static const QSet<QString> southern = {
        QStringLiteral("AU"), QStringLiteral("NZ"),
        QStringLiteral("AR"), QStringLiteral("CL"),
        QStringLiteral("UY"), QStringLiteral("PY"),
        QStringLiteral("BO"), QStringLiteral("PE"),
        QStringLiteral("BR"), QStringLiteral("ZA"),
        QStringLiteral("NA"), QStringLiteral("BW"),
        QStringLiteral("ZM"), QStringLiteral("ZW"),
        QStringLiteral("MZ"), QStringLiteral("MG"),
        QStringLiteral("AO"), QStringLiteral("MW"),
        QStringLiteral("TZ"), QStringLiteral("ID"),
        QStringLiteral("PG"), QStringLiteral("FJ"),
        QStringLiteral("TL"), QStringLiteral("LS"),
        QStringLiteral("SZ"), QStringLiteral("WS"),
        QStringLiteral("TO"), QStringLiteral("VU"),
    };
    const QString name = QLocale::system().name();
    const int us = name.indexOf(QLatin1Char('_'));
    if (us < 0) return false;
    const QString code = name.mid(us + 1, 2).toUpper();
    return southern.contains(code);
}

const QList<QPair<QString, QString>> kMonitorOrderItems = {
    {QStringLiteral("host"),    QStringLiteral("Host")},
    {QStringLiteral("cpu"),     QStringLiteral("CPU")},
    {QStringLiteral("proc"),    QStringLiteral("Proc")},
    {QStringLiteral("mem"),     QStringLiteral("Memory + Swap")},
    {QStringLiteral("uptime"),  QStringLiteral("Uptime")},
    {QStringLiteral("net"),     QStringLiteral("Net")},
    {QStringLiteral("netports"), QStringLiteral("Net Ports")},
    {QStringLiteral("krellkam"), QStringLiteral("Krellkam")},
    {QStringLiteral("krelldacious"), QStringLiteral("Krelldacious")},
    {QStringLiteral("krellweather"), QStringLiteral("Krellweather")},
    {QStringLiteral("krellwire"), QStringLiteral("Krellwire")},
    {QStringLiteral("krellmail"), QStringLiteral("Krellmail")},
    {QStringLiteral("krellspectrum"), QStringLiteral("KrellSpectrum")},
    {QStringLiteral("krellmoon"), QStringLiteral("Krellmoon")},
    {QStringLiteral("krellstock_ticker"), QStringLiteral("KrellStock Ticker")},
    {QStringLiteral("krellstock"), QStringLiteral("KrellStock")},
    {QStringLiteral("krellpkg"), QStringLiteral("Krellpkg")},
    {QStringLiteral("krellhealth"), QStringLiteral("KrellHealth")},
    {QStringLiteral("krelltop"), QStringLiteral("KrellTop")},
    {QStringLiteral("krellwifi"), QStringLiteral("KrellWiFi")},
    {QStringLiteral("krellbluetooth"), QStringLiteral("Bluetooth")},
    {QStringLiteral("krellstack"), QStringLiteral("KrellStack")},
    {QStringLiteral("disk"),    QStringLiteral("Disk I/O")},
    {QStringLiteral("sensors"), QStringLiteral("Sensors")},
    {QStringLiteral("battery"), QStringLiteral("Battery")},
};

QList<CpuSample> sortedCoreSamples(const QList<CpuSample> &samples)
{
    QList<CpuSample> cores;
    for (const CpuSample &s : samples) {
        if (s.index >= 0)
            cores.append(s);
    }
    std::sort(cores.begin(), cores.end(), [](const CpuSample &a, const CpuSample &b) {
        return a.index < b.index;
    });
    return cores;
}

QString krellmailAccountKey(int index, const QString &name)
{
    return QStringLiteral("plugins/krellmail/account%1/%2").arg(index + 1).arg(name);
}

int defaultMailPort(const QString &protocol, bool ssl)
{
    if (protocol == QLatin1String("pop3"))
        return ssl ? 995 : 110;
    return ssl ? 993 : 143;
}

void sizeAppearanceSelector(QComboBox *combo, int characters)
{
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    combo->setMinimumContentsLength(characters);
    combo->setMinimumHeight(combo->fontMetrics().height() + 12);
    combo->setStyleSheet(QStringLiteral("QComboBox { combobox-popup: 0; }"));
    auto *options = combo->view();
    options->setTextElideMode(Qt::ElideNone);
    options->setMinimumWidth(combo->minimumSizeHint().width());
}

} // namespace

void SettingsDialog::applyThemePalette()
{
    QPalette pal = QApplication::palette(this);
    const QColor text = m_theme->color(QStringLiteral("text_primary"), pal.windowText().color());
    const QColor text2 = m_theme->color(QStringLiteral("text_secondary"), text);
    const auto opaque = [](const QColor &color, const QColor &fallback) {
        return color.isValid() && color.alpha() == 255 ? color : fallback;
    };
    // Monitor artwork can be transparent, but the separate settings window cannot.
    const QColor monitor = m_theme->color(QStringLiteral("panel_bg"), pal.window().color());
    const QColor backdrop = text.lightnessF() >= .5 ? QColor(34, 36, 54) : QColor(241, 243, 248);
    const QColor panel = opaque(m_theme->color(QStringLiteral("settings_bg")), opaque(monitor, backdrop));
    const QColor monitorBorder = m_theme->color(QStringLiteral("panel_border"), panel.darker(140));
    const QColor backdropBorder = panel.lightnessF() >= .5 ? panel.darker(150) : panel.lighter(175);
    const QColor border = opaque(m_theme->color(QStringLiteral("settings_border")),
                                 opaque(monitorBorder, backdropBorder));
    const QColor button = panel.lighter(115);
    const QColor field = panel.darker(115);
    // Monitor palettes can use nearly invisible panel borders. Interactive controls cannot.
    const QColor controlBorder = qMin(qAbs(border.lightness() - button.lightness()),
                                      qAbs(border.lightness() - field.lightness())) >= 36
        ? border : (panel.lightness() >= 128 ? QColor(72, 77, 92) : QColor(145, 151, 170));
    pal.setColor(QPalette::Window, panel);
    pal.setColor(QPalette::Base, field);
    pal.setColor(QPalette::AlternateBase, panel.darker(125));
    pal.setColor(QPalette::Button, button);
    pal.setColor(QPalette::WindowText, text);
    pal.setColor(QPalette::Text, text);
    pal.setColor(QPalette::ButtonText, text);
    pal.setColor(QPalette::PlaceholderText, text2);
    setPalette(pal);
    const QString themeStyle = QStringLiteral(
        "QDialog,QScrollArea,QWidget{background:%1;color:%2;}"
        "QGroupBox{border:1px solid %3;margin-top:8px;padding-top:8px;}"
        "QGroupBox::title{subcontrol-origin:margin;left:6px;color:%4;}"
        "QListWidget{border:1px solid %3;background:%5;}"
        "QLineEdit,QComboBox,QSpinBox,QDoubleSpinBox{border:1px solid %8;background:%5;color:%2;padding:3px;}"
        "QPushButton{border:1px solid %8;background:%6;color:%2;padding:4px 8px;}"
        "QPushButton:hover{background:%7;}"
        "QPushButton:focus,QLineEdit:focus,QComboBox:focus,QSpinBox:focus,QDoubleSpinBox:focus{border-color:%2;}")
        .arg(panel.name(QColor::HexArgb),
             text.name(QColor::HexArgb),
             border.name(QColor::HexArgb),
             text2.name(QColor::HexArgb),
             field.name(QColor::HexArgb),
             button.name(QColor::HexArgb),
             panel.lighter(130).name(QColor::HexArgb),
             controlBorder.name(QColor::HexArgb));
    if (styleSheet() != themeStyle) setStyleSheet(themeStyle);
}

SettingsDialog::SettingsDialog(Theme *theme, KrellmailOAuthBroker *krellmailOAuth, QWidget *parent)
    : QDialog(parent)
    , m_theme(theme)
    , m_krellmailOAuth(krellmailOAuth)
{
    Q_ASSERT(m_theme);
    setWindowTitle(QStringLiteral("krellix — Settings"));
    setWindowFlag(Qt::Window, true);
    setWindowModality(Qt::NonModal);
    setModal(false);
    const QScreen *screen = parent ? parent->screen() : QGuiApplication::primaryScreen();
    const QSize preferred(920, 740);
    const QSize available = screen
        ? (screen->availableGeometry().size() - QSize(24, 56)).expandedTo(QSize(1, 1))
        : preferred;
    setMinimumSize(QSize(560, 380).boundedTo(available));
    resize(preferred.boundedTo(available));
    applyThemePalette();
    connect(m_theme, &Theme::themeChanged, this, &SettingsDialog::applyThemePalette);

    // ---------------- Outer layout: sidebar + stack + buttons ----------------
    auto *root = new QVBoxLayout(this);

    auto *splitRow = new QHBoxLayout;
    splitRow->setSpacing(8);
    auto *sidebar = new QListWidget(this);
    sidebar->setObjectName(QStringLiteral("settings-page-list"));
    // Page names are short ("Appearance" is the longest at 10 chars).
    sidebar->setMaximumWidth(110);
    sidebar->setMinimumWidth(90);
    auto *stack   = new QStackedWidget(this);
    splitRow->addWidget(sidebar);
    splitRow->addWidget(stack, 1);
    root->addLayout(splitRow, 1);

    auto addPage = [sidebar, stack](const QString &title, QWidget *page) {
        sidebar->addItem(title);
        auto *scroll = new QScrollArea(stack);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        page->setParent(scroll);
        scroll->setWidget(page);
        stack->addWidget(scroll);
    };

    // ---------------- General page ----------------
    {
        auto *page = new QWidget(stack);
        auto *form = new QFormLayout(page);

        m_themeCombo = new QComboBox(page);
        m_themeCombo->addItems(Theme::availableThemes());
        form->addRow(QStringLiteral("Theme:"), m_themeCombo);

        m_alwaysOnTop = new QCheckBox(QStringLiteral("Keep window above other windows"), page);
        form->addRow(QString(), m_alwaysOnTop);

        m_stickyWindow = new QCheckBox(QStringLiteral("Show on all workspaces"), page);
        m_stickyWindow->setToolTip(QStringLiteral("Uses the window manager's sticky hint when wmctrl is available."));
#ifdef Q_OS_WIN
        m_stickyWindow->setEnabled(false);
        m_stickyWindow->setToolTip(QStringLiteral("Use Windows Task View to show this window on all desktops."));
#endif
        form->addRow(QString(), m_stickyWindow);

        m_clockAtTop = new QCheckBox(QStringLiteral("Clock right under hostname (vs. at bottom)"), page);
        form->addRow(QString(), m_clockAtTop);

        m_militaryTime = new QCheckBox(QStringLiteral("24-hour time (uncheck for 12-hour AM/PM)"), page);
        form->addRow(QString(), m_militaryTime);

        m_showFqdn = new QCheckBox(QStringLiteral("Show fully-qualified hostname"), page);
        form->addRow(QString(), m_showFqdn);

        m_updateMs = new QSpinBox(page);
        m_updateMs->setRange(kMinUpdateMs, kMaxUpdateMs);
        m_updateMs->setSingleStep(100);
        m_updateMs->setSuffix(QStringLiteral(" ms"));
        form->addRow(QStringLiteral("Update interval:"), m_updateMs);

        m_scrollSpeed = new QSpinBox(page);
        m_scrollSpeed->setRange(kMinScrollPps, kMaxScrollPps);
        m_scrollSpeed->setSingleStep(5);
        m_scrollSpeed->setSuffix(QStringLiteral(" px/s"));
        form->addRow(QStringLiteral("Ticker scroll speed:"), m_scrollSpeed);

        addPage(QStringLiteral("General"), page);
    }

    // ---------------- Appearance page ----------------
    {
        auto *page = new QWidget(stack);
        auto *form = new QFormLayout(page);

        m_panelWidth = new QSpinBox(page);
        m_panelWidth->setObjectName(QStringLiteral("panel-width"));
        m_panelWidth->setRange(kMinPanelWidth, kMaxPanelWidth);
        m_panelWidth->setSingleStep(10);
        m_panelWidth->setSuffix(QStringLiteral(" px"));
        form->addRow(QStringLiteral("Window width:"), m_panelWidth);

        m_krellHeight = new QSpinBox(page);
        m_krellHeight->setRange(kMinKrellHeight, kMaxKrellHeight);
        m_krellHeight->setSuffix(QStringLiteral(" px"));
        m_krellHeight->setToolTip(QStringLiteral("Base height. Krell bars render at two-thirds of this height."));
        form->addRow(QStringLiteral("Krell base height:"), m_krellHeight);

        m_chartHeight = new QSpinBox(page);
        m_chartHeight->setObjectName(QStringLiteral("chart-height"));
        m_chartHeight->setRange(kMinChartHeight, kMaxChartHeight);
        m_chartHeight->setSuffix(QStringLiteral(" px"));
        m_chartHeight->setToolTip(QStringLiteral("Chart height for this profile. Themes do not change it."));
        form->addRow(QStringLiteral("Chart height:"), m_chartHeight);

        auto *motion = new QComboBox(page);
        motion->setObjectName(QStringLiteral("theme-motion"));
        motion->addItem(QStringLiteral("Full"), QStringLiteral("full"));
        motion->addItem(QStringLiteral("Reduced"), QStringLiteral("reduced"));
        motion->addItem(QStringLiteral("Off"), QStringLiteral("off"));
        sizeAppearanceSelector(motion, 12);
        const auto saved = QSettings().value(QStringLiteral("appearance/theme_motion")).toString();
        motion->setCurrentIndex(qMax(0, motion->findData(saved)));
        connect(motion, &QComboBox::activated, this, [this, motion](int index) {
            const auto key = motion->itemData(index).toString();
            QSettings().setValue(QStringLiteral("appearance/theme_motion"), key);
            m_theme->setMotion(Theme::motionFromKey(key));
        });
        form->addRow(QStringLiteral("Theme animation:"), motion);

        addPage(QStringLiteral("Appearance"), page);
    }

    // ---------------- Monitors page ----------------
    {
        auto *page = new QWidget(stack);
        auto *layout = new QVBoxLayout(page);
        m_hostEnabled    = new QCheckBox(QStringLiteral("Host (hostname + kernel)"),       page);
        m_clockEnabled   = new QCheckBox(QStringLiteral("Clock + date"),                   page);
        m_cpuEnabled     = new QCheckBox(QStringLiteral("CPU"),                            page);
        m_memEnabled     = new QCheckBox(QStringLiteral("Memory + Swap"),                  page);
        m_procEnabled    = new QCheckBox(QStringLiteral("Proc (process/user count)"),       page);
        m_uptimeEnabled  = new QCheckBox(QStringLiteral("Uptime"),                         page);
        m_netEnabled     = new QCheckBox(QStringLiteral("Net (per-interface RX/TX)"),      page);
        m_netPortsEnabled = new QCheckBox(QStringLiteral("Net Ports (connection counts)"),  page);
        m_diskEnabled    = new QCheckBox(QStringLiteral("Disk I/O (per-disk read/write)"), page);
        m_sensorsEnabled = new QCheckBox(QStringLiteral("Sensors (temps via /sys/class/hwmon)"), page);
#ifdef Q_OS_WIN
        m_sensorsEnabled->setText(QStringLiteral("Sensors (temperatures, fans, voltages)"));
        m_sensorsEnabled->setToolTip(QStringLiteral("Local Windows sensors use the bundled Libre Hardware Monitor library. "
            "Some physical sensors require administrator access and the PawnIO driver. "
            "Virtual machines may expose no sensors. Remote instances use only remote readings."));
#endif
        m_batteryEnabled = new QCheckBox(QStringLiteral("Battery (laptops)"),              page);
        layout->addWidget(m_hostEnabled);
        layout->addWidget(m_clockEnabled);
        layout->addWidget(m_cpuEnabled);
        layout->addWidget(m_procEnabled);
        layout->addWidget(m_memEnabled);
        layout->addWidget(m_uptimeEnabled);
        layout->addWidget(m_netEnabled);
        layout->addWidget(m_netPortsEnabled);
        layout->addWidget(m_diskEnabled);
        m_diskMode = new QComboBox(page);
        m_diskMode->setObjectName(QStringLiteral("disk-mode"));
        m_diskMode->addItem(QStringLiteral("Per-drive panels"), QStringLiteral("per-disk"));
        m_diskMode->addItem(QStringLiteral("Composite panel"), QStringLiteral("composite"));
        layout->addWidget(new QLabel(QStringLiteral("Disk display:"), page));
        layout->addWidget(m_diskMode);
        const QList<DiskSample> disks = DiskStat::read();
        if (disks.isEmpty()) {
            layout->addWidget(new QLabel(QStringLiteral("    (no whole disks detected)"), page));
        } else {
            QSettings ds;
            layout->addWidget(new QLabel(QStringLiteral("Drives / SSDs:"), page));
            for (const DiskSample &disk : disks) {
                auto *cb = new QCheckBox(disk.name, page);
                cb->setChecked(ds.value(QStringLiteral("monitors/disk/devices/") + disk.name,
                                        !disk.name.startsWith(QStringLiteral("loop"))).toBool());
                cb->setEnabled(ds.value(QStringLiteral("monitors/disk"), true).toBool());
                layout->addWidget(cb);
                const QString name = disk.name;
                connect(cb, &QCheckBox::toggled, this, [this, name](bool v) {
                    QSettings().setValue(QStringLiteral("monitors/disk/devices/") + name, v);
                    emit panelStackChanged();
                });
                connect(m_diskEnabled, &QCheckBox::toggled, cb, &QCheckBox::setEnabled);
            }
        }
        layout->addWidget(m_sensorsEnabled);
        m_sensorsAdvanced = new QPushButton(QStringLiteral("Sensors Settings..."), page);
        m_sensorsAdvanced->setToolTip(QStringLiteral("Temperature units, display mode, and warning thresholds"));
        layout->addWidget(m_sensorsAdvanced);
        layout->addWidget(m_batteryEnabled);
        layout->addStretch(1);
        addPage(QStringLiteral("Monitors"), page);
    }

    // ---------------- Order page ----------------
    {
        auto *page = new QWidget(stack);
        auto *layout = new QVBoxLayout(page);
        m_orderList = new QListWidget(page);

        QStringList order = QSettings().value(QStringLiteral("monitors/order")).toString()
                                .split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const auto &item : kMonitorOrderItems) {
            if (!order.contains(item.first))
                order.append(item.first);
        }
        for (const QString &id : order) {
            auto it = std::find_if(kMonitorOrderItems.cbegin(), kMonitorOrderItems.cend(),
                                   [&id](const auto &item) { return item.first == id; });
            if (it == kMonitorOrderItems.cend()) continue;
            auto *row = new QListWidgetItem(it->second, m_orderList);
            row->setData(Qt::UserRole, it->first);
        }

        auto *buttons = new QHBoxLayout;
        auto *up = new QPushButton(QStringLiteral("Up"), page);
        auto *down = new QPushButton(QStringLiteral("Down"), page);
        buttons->addWidget(up);
        buttons->addWidget(down);
        buttons->addStretch(1);
        layout->addWidget(m_orderList);
        layout->addLayout(buttons);

        connect(up, &QPushButton::clicked, this, [this]() {
            const int row = m_orderList ? m_orderList->currentRow() : -1;
            if (row <= 0) return;
            QListWidgetItem *item = m_orderList->takeItem(row);
            m_orderList->insertItem(row - 1, item);
            m_orderList->setCurrentRow(row - 1);
            saveMonitorOrder();
            emit panelStackChanged();
        });
        connect(down, &QPushButton::clicked, this, [this]() {
            const int row = m_orderList ? m_orderList->currentRow() : -1;
            if (row < 0 || row >= m_orderList->count() - 1) return;
            QListWidgetItem *item = m_orderList->takeItem(row);
            m_orderList->insertItem(row + 1, item);
            m_orderList->setCurrentRow(row + 1);
            saveMonitorOrder();
            emit panelStackChanged();
        });

        addPage(QStringLiteral("Order"), page);
    }

    // ---------------- CPU page (mode + per-core) ----------------
    QComboBox *cpuModeCombo = nullptr;
    {
        auto *page = new QWidget(stack);
        auto *layout = new QVBoxLayout(page);
        auto *modeForm = new QFormLayout;
        cpuModeCombo = new QComboBox(page);
        cpuModeCombo->setObjectName(QStringLiteral("cpu-mode"));
        cpuModeCombo->addItem(QStringLiteral("Per-core (one panel each)"),
                              QStringLiteral("per-core"));
        cpuModeCombo->addItem(QStringLiteral("Aggregate (single panel for all cores)"),
                              QStringLiteral("aggregate"));
        cpuModeCombo->addItem(QStringLiteral("Combined (one chart, one line per core)"),
                              QStringLiteral("combined"));
        {
            QSettings cs;
            const QString cur = cs.value(QStringLiteral("monitors/cpu/mode"),
                                         QStringLiteral("per-core")).toString();
            const int idx = cpuModeCombo->findData(cur);
            if (idx >= 0) cpuModeCombo->setCurrentIndex(idx);
        }
        modeForm->addRow(QStringLiteral("Mode:"), cpuModeCombo);
        layout->addLayout(modeForm);

        auto *coresLabel = new QLabel(QStringLiteral("Cores (per-core mode only):"), page);
        layout->addWidget(coresLabel);
        m_cpuAdvanced = new QPushButton(QStringLiteral("CPU Settings..."), page);
        m_cpuAdvanced->setToolTip(QStringLiteral("Format string and alarm thresholds"));
        layout->addWidget(m_cpuAdvanced);

        const QList<CpuSample> coreList = sortedCoreSamples(CpuStat::read());
        if (coreList.isEmpty()) {
            layout->addWidget(new QLabel(
                QStringLiteral("(no per-core data — connect to a host first)"), page));
        } else {
            QSettings cs;
            for (int slot = 0; slot < coreList.size(); ++slot) {
                const CpuSample &smp = coreList[slot];
                const QString key = QStringLiteral("monitors/cpu/")
                                    + QString::number(smp.index);
                const bool checked = cs.value(key, true).toBool();
                auto *cb = new QCheckBox(QStringLiteral("cpu%1").arg(slot), page);
                if (slot != smp.index) {
                    cb->setToolTip(QStringLiteral("Kernel CPU: cpu%1")
                                   .arg(smp.index));
                }
                cb->setChecked(checked);
                layout->addWidget(cb);
                const int cpuIdx = smp.index;
                connect(cb, &QCheckBox::toggled, this, [this, cpuIdx](bool v) {
                    QSettings().setValue(QStringLiteral("monitors/cpu/")
                                         + QString::number(cpuIdx), v);
                    emit panelStackChanged();
                });
            }
        }
        layout->addStretch(1);
        addPage(QStringLiteral("CPU"), page);
    }

    // ---------------- Network page (per-iface checkboxes) ----------------
    {
        auto *page = new QWidget(stack);
        auto *layout = new QVBoxLayout(page);

        const QList<NetSample> ifaces = NetStat::read();
        if (ifaces.isEmpty()) {
            layout->addWidget(new QLabel(
                QStringLiteral("(no interfaces detected)"), page));
        } else {
            QSettings cs;
            auto *showAll = new QCheckBox(QStringLiteral("Show all detected networks"), page);
            showAll->setChecked(cs.value(QStringLiteral("monitors/net/show_all"), false).toBool());
            layout->addWidget(showAll);
            connect(showAll, &QCheckBox::toggled, this, [this](bool v) {
                QSettings().setValue(QStringLiteral("monitors/net/show_all"), v);
                emit panelStackChanged();
            });

            layout->addWidget(new QLabel(
                QStringLiteral("Interfaces (toggle to show/hide their panels):"), page));
            for (const NetSample &smp : ifaces) {
                const bool defEnabled =
                    (smp.name == QLatin1String("docker0"))
                    || NetStat::isMainInterface(smp.name);
                const bool checked = cs.value(
                    QStringLiteral("monitors/net/") + smp.name, defEnabled).toBool();
                const QString label = smp.alias.isEmpty()
                    ? smp.name
                    : QStringLiteral("%1 (%2)").arg(smp.alias, smp.name);
                auto *cb = new QCheckBox(label, page);
                cb->setChecked(checked);
                cb->setEnabled(!showAll->isChecked());
                layout->addWidget(cb);
                const QString name = smp.name;
                connect(cb, &QCheckBox::toggled, this, [this, name](bool v) {
                    QSettings().setValue(QStringLiteral("monitors/net/") + name, v);
                    emit panelStackChanged();
                });
                connect(showAll, &QCheckBox::toggled, cb, &QCheckBox::setDisabled);
            }
        }

        auto *portsGroup = new QGroupBox(QStringLiteral("Port connection watches"), page);
        auto *portsGrid = new QGridLayout(portsGroup);
        portsGrid->addWidget(new QLabel(QStringLiteral("On"), portsGroup), 0, 0);
        portsGrid->addWidget(new QLabel(QStringLiteral("Label"), portsGroup), 0, 1);
        portsGrid->addWidget(new QLabel(QStringLiteral("Protocol"), portsGroup), 0, 2);
        portsGrid->addWidget(new QLabel(QStringLiteral("Ports / ranges"), portsGroup), 0, 3);

        QSettings ps;
        auto netPortValue = [&ps](const QString &base, const QString &legacyBase,
                                  const QString &name, const QVariant &defaultValue = QVariant()) {
            const QString key = base + name;
            if (ps.contains(key))
                return ps.value(key, defaultValue);
            return ps.value(legacyBase + name, defaultValue);
        };
        auto writeNetPortValue = [](const QString &base, const QString &legacyBase,
                                    const QString &name, const QVariant &value) {
            QSettings s;
            s.setValue(base + name, value);
            s.setValue(legacyBase + name, value);
        };
        for (int i = 1; i <= 8; ++i) {
            const bool defEnabled = i == 1;
            const QString defLabel = i == 1 ? QStringLiteral("SSH") : QString();
            const QString defPorts = i == 1 ? QStringLiteral("22") : QString();
            const QString base = QStringLiteral("monitors/netports/watch%1/").arg(i);
            const QString legacyBase = QStringLiteral("netports/watch%1/").arg(i);

            auto *enabled = new QCheckBox(portsGroup);
            enabled->setChecked(netPortValue(base, legacyBase, QStringLiteral("enabled"), defEnabled).toBool());
            portsGrid->addWidget(enabled, i, 0);

            auto *label = new QLineEdit(portsGroup);
            label->setClearButtonEnabled(true);
            label->setPlaceholderText(QStringLiteral("SSH"));
            label->setText(netPortValue(base, legacyBase, QStringLiteral("label"), defLabel).toString());
            portsGrid->addWidget(label, i, 1);

            auto *protocol = new QComboBox(portsGroup);
            protocol->addItem(QStringLiteral("TCP"), QStringLiteral("tcp"));
            protocol->addItem(QStringLiteral("UDP"), QStringLiteral("udp"));
            protocol->addItem(QStringLiteral("TCP + UDP"), QStringLiteral("all"));
            const QString proto = netPortValue(base, legacyBase, QStringLiteral("protocol"),
                                               QStringLiteral("tcp")).toString().toLower();
            const int protoIdx = protocol->findData(proto);
            protocol->setCurrentIndex(protoIdx >= 0 ? protoIdx : 0);
            portsGrid->addWidget(protocol, i, 2);

            auto *ports = new QLineEdit(portsGroup);
            ports->setClearButtonEnabled(true);
            ports->setPlaceholderText(QStringLiteral("22, 80, 8000-8010"));
            ports->setText(netPortValue(base, legacyBase, QStringLiteral("ports"), defPorts).toString());
            portsGrid->addWidget(ports, i, 3);

            connect(enabled, &QCheckBox::toggled, this, [this, base, legacyBase, writeNetPortValue](bool v) {
                writeNetPortValue(base, legacyBase, QStringLiteral("enabled"), v);
                emit settingsApplied();
            });
            connect(label, &QLineEdit::editingFinished, this, [this, label, base, legacyBase, writeNetPortValue]() {
                writeNetPortValue(base, legacyBase, QStringLiteral("label"), label->text().trimmed());
                emit settingsApplied();
            });
            connect(protocol, QOverload<int>::of(&QComboBox::currentIndexChanged),
                    this, [this, protocol, base, legacyBase, writeNetPortValue](int) {
                        writeNetPortValue(base, legacyBase, QStringLiteral("protocol"),
                                          protocol->currentData().toString());
                        emit settingsApplied();
                    });
            connect(ports, &QLineEdit::editingFinished, this, [this, ports, base, legacyBase, writeNetPortValue]() {
                writeNetPortValue(base, legacyBase, QStringLiteral("ports"), ports->text().trimmed());
                emit settingsApplied();
            });
        }

        layout->addWidget(portsGroup);
        layout->addStretch(1);
        addPage(QStringLiteral("Network"), page);
    }

    // ---------------- Plugins page ----------------
    {
        auto *page = new QWidget(stack);
        auto *layout = new QVBoxLayout(page);
        auto *split = new QHBoxLayout;
        m_pluginList = new QListWidget(page);
        m_pluginList->setObjectName(QStringLiteral("plugin-settings-list"));
        // Long plugin names ("Krellweather", "Krelldacious", "KrellSpectrum",
        // 12-13 chars) fit comfortably under 125 px; keep the right pane
        // wide enough that its forms don't need horizontal scrolling.
        m_pluginList->setMinimumWidth(110);
        m_pluginList->setMaximumWidth(125);
        m_pluginList->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        m_pluginStack = new QStackedWidget(page);
        split->addWidget(m_pluginList);
        split->addWidget(m_pluginStack, 1);
        layout->addLayout(split, 1);

        if (hasKrellkamPlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krellkam cameras"), pluginPage);
            auto *form = new QFormLayout(group);

            m_krellkamEnabled = new QCheckBox(QStringLiteral("Show Krellkam panel"), group);
            form->addRow(QString(), m_krellkamEnabled);

            m_krellkamAllowCommands =
                new QCheckBox(QStringLiteral("Allow command sources"), group);
            m_krellkamAllowCommands->setToolTip(QStringLiteral(
                "Command sources run local shell commands. Leave this off unless the commands are trusted."));
            form->addRow(QString(), m_krellkamAllowCommands);

            m_krellkamUpdateMs = new QSpinBox(group);
            m_krellkamUpdateMs->setRange(kMinPluginUpdateMs, kMaxPluginUpdateMs);
            m_krellkamUpdateMs->setSingleStep(1000);
            m_krellkamUpdateMs->setSuffix(QStringLiteral(" ms"));
            form->addRow(QStringLiteral("Update interval:"), m_krellkamUpdateMs);

            m_krellkamFieldHeight = new QSpinBox(group);
            m_krellkamFieldHeight->setRange(24, 240);
            m_krellkamFieldHeight->setSuffix(QStringLiteral(" px"));
            form->addRow(QStringLiteral("Image height:"), m_krellkamFieldHeight);

            m_krellkamYoutubeCookiesFile = new QLineEdit(group);
            m_krellkamYoutubeCookiesFile->setClearButtonEnabled(true);
            m_krellkamYoutubeCookiesFile->setPlaceholderText(QStringLiteral("/path/to/youtube-cookies.txt"));
            form->addRow(QStringLiteral("YouTube cookies file:"), m_krellkamYoutubeCookiesFile);

            m_krellkamYoutubeCookiesBrowser = new QComboBox(group);
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Auto-detect browser cookies"),
                                                     QStringLiteral("auto"));
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Disabled"), QString());
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Firefox"), QStringLiteral("firefox"));
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Chromium"), QStringLiteral("chromium"));
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Chrome"), QStringLiteral("chrome"));
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Brave"), QStringLiteral("brave"));
            m_krellkamYoutubeCookiesBrowser->addItem(QStringLiteral("Edge"), QStringLiteral("edge"));
            m_krellkamYoutubeCookiesBrowser->setToolTip(QStringLiteral(
                "Used when YouTube asks yt-dlp to verify with a signed-in browser session."));
            form->addRow(QStringLiteral("YouTube browser cookies:"), m_krellkamYoutubeCookiesBrowser);

            m_krellkamYoutubeExtractorArgs = new QLineEdit(group);
            m_krellkamYoutubeExtractorArgs->setClearButtonEnabled(true);
            m_krellkamYoutubeExtractorArgs->setPlaceholderText(
                QStringLiteral("youtube:player_client=tv,web_safari,mweb,default"));
            form->addRow(QStringLiteral("YouTube extractor args:"), m_krellkamYoutubeExtractorArgs);

            m_krellkamYoutubeExtraArgs = new QLineEdit(group);
            m_krellkamYoutubeExtraArgs->setClearButtonEnabled(true);
            m_krellkamYoutubeExtraArgs->setPlaceholderText(QStringLiteral("--force-ipv4"));
            form->addRow(QStringLiteral("Extra yt-dlp args:"), m_krellkamYoutubeExtraArgs);

            for (int i = 1; i <= 5; ++i) {
                auto *row = new QWidget(group);
                auto *rowLayout = new QHBoxLayout(row);
                rowLayout->setContentsMargins(0, 0, 0, 0);
                rowLayout->setSpacing(6);
                auto *title = new QLineEdit(row);
                title->setClearButtonEnabled(true);
                title->setPlaceholderText(QStringLiteral("Title"));
                title->setMaximumWidth(120);
                auto *type = new QComboBox(row);
                type->addItem(QStringLiteral("Auto/Image"), QStringLiteral("auto"));
                type->addItem(QStringLiteral("MJPEG"), QStringLiteral("mjpeg"));
                type->addItem(QStringLiteral("YouTube live"), QStringLiteral("youtube"));
                type->addItem(QStringLiteral("Command"), QStringLiteral("command"));
                auto *edit = new QLineEdit(row);
                edit->setClearButtonEnabled(true);
                edit->setPlaceholderText(QStringLiteral("File path, image URL, MJPEG URL, YouTube URL, or command"));
                rowLayout->addWidget(title);
                rowLayout->addWidget(type);
                rowLayout->addWidget(edit, 1);
                m_krellkamTitles.append(title);
                m_krellkamTypes.append(type);
                m_krellkamSources.append(edit);
                form->addRow(QStringLiteral("Camera %1:").arg(i), row);
            }

            // Explicit reload — title / type / source edits save to QSettings
            // on tab-out but do not apply live (that would kick yt-dlp every
            // time focus left a half-typed URL). Click this to push the
            // current values into the running Krellkam panel.
            m_krellkamApply =
                new QPushButton(QStringLiteral("Update Now"), group);
            m_krellkamApply->setToolTip(
                QStringLiteral("Reload titles / types / sources into the "
                               "running Krellkam panel."));
            form->addRow(QString(), m_krellkamApply);

            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krellkam"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrelldaciousPlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krelldacious"), pluginPage);
            auto *form = new QFormLayout(group);
            m_krelldaciousEnabled =
                new QCheckBox(QStringLiteral("Show Krelldacious panel"), group);
            form->addRow(QString(), m_krelldaciousEnabled);
            form->addRow(QStringLiteral("Controls:"),
                         new QLabel(QStringLiteral("Audacious playback and volume"), group));
            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krelldacious"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrellmoonPlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krellmoon"), pluginPage);
            auto *form = new QFormLayout(group);
            m_krellmoonEnabled =
                new QCheckBox(QStringLiteral("Show Krellmoon panel"), group);
            form->addRow(QString(), m_krellmoonEnabled);
            form->addRow(QStringLiteral("Display:"),
                         new QLabel(QStringLiteral("Current moon phase image and label"),
                                    group));
            m_krellmoonSouthernHemisphere =
                new QCheckBox(QStringLiteral("Flip image for Southern Hemisphere viewing"),
                              group);
            m_krellmoonSouthernHemisphere->setToolTip(
                QStringLiteral("In Australia, NZ, southern Africa, and most of "
                               "South America the moon appears mirrored relative "
                               "to its Northern-Hemisphere orientation."));
            form->addRow(QString(), m_krellmoonSouthernHemisphere);
            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krellmoon"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrellweatherPlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krellweather"), pluginPage);
            auto *form = new QFormLayout(group);

            m_krellweatherEnabled =
                new QCheckBox(QStringLiteral("Show Krellweather panel"), group);
            form->addRow(QString(), m_krellweatherEnabled);

            m_krellweatherStation = new QLineEdit(group);
            m_krellweatherStation->setMaxLength(8);
            m_krellweatherStation->setClearButtonEnabled(true);
            m_krellweatherStation->setPlaceholderText(QStringLiteral("KMIA"));
            form->addRow(QStringLiteral("Station ID:"), m_krellweatherStation);

            auto *stationHelp = new QLabel(group);
            stationHelp->setTextFormat(Qt::RichText);
            stationHelp->setOpenExternalLinks(true);
            stationHelp->setTextInteractionFlags(Qt::TextBrowserInteraction);
            stationHelp->setWordWrap(true);
            stationHelp->setText(QStringLiteral(
                "<a href=\"https://www.cnrfc.noaa.gov/metar.php\">Find station IDs</a>"));
            form->addRow(QString(), stationHelp);

            m_krellweatherUnits = new QComboBox(group);
            m_krellweatherUnits->addItem(QStringLiteral("Fahrenheit"), QStringLiteral("F"));
            m_krellweatherUnits->addItem(QStringLiteral("Celsius"), QStringLiteral("C"));
            form->addRow(QStringLiteral("Temperature:"), m_krellweatherUnits);

            m_krellweatherIconMode = new QComboBox(group);
            m_krellweatherIconMode->setObjectName(QStringLiteral("krellweather-icon-mode"));
            m_krellweatherIconMode->addItem(QStringLiteral("Color"), QStringLiteral("color"));
            m_krellweatherIconMode->addItem(QStringLiteral("Theme"), QStringLiteral("theme"));
            m_krellweatherIconMode->addItem(QStringLiteral("Monochrome"), QStringLiteral("mono"));
            sizeAppearanceSelector(m_krellweatherIconMode, 14);
            form->addRow(QStringLiteral("Weather icons:"), m_krellweatherIconMode);

            m_krellweatherUpdateMs = new QSpinBox(group);
            m_krellweatherUpdateMs->setRange(60000, 3600000);
            m_krellweatherUpdateMs->setSingleStep(60000);
            m_krellweatherUpdateMs->setSuffix(QStringLiteral(" ms"));
            form->addRow(QStringLiteral("Update interval:"), m_krellweatherUpdateMs);

            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krellweather"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrellwirePlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krellwire"), pluginPage);
            auto *form = new QFormLayout(group);

            m_krellwireEnabled =
                new QCheckBox(QStringLiteral("Show Krellwire ticker"), group);
            form->addRow(QString(), m_krellwireEnabled);

            m_krellwireItems = new QSpinBox(group);
            m_krellwireItems->setRange(1, 3);
            form->addRow(QStringLiteral("Items per feed:"), m_krellwireItems);

            m_krellwireUpdateMs = new QSpinBox(group);
            m_krellwireUpdateMs->setRange(60000, 3600000);
            m_krellwireUpdateMs->setSingleStep(60000);
            m_krellwireUpdateMs->setSuffix(QStringLiteral(" ms"));
            form->addRow(QStringLiteral("Refresh interval:"), m_krellwireUpdateMs);

            m_krellwireScrollPps = new QSpinBox(group);
            m_krellwireScrollPps->setRange(10, 160);
            m_krellwireScrollPps->setSingleStep(5);
            m_krellwireScrollPps->setSuffix(QStringLiteral(" px/s"));
            form->addRow(QStringLiteral("Scroll speed:"), m_krellwireScrollPps);

            const QStringList defaults = {
                QStringLiteral("https://feeds.bbci.co.uk/news/rss.xml"),
                QStringLiteral("https://feeds.npr.org/1001/rss.xml"),
                QStringLiteral("https://rss.nytimes.com/services/xml/rss/nyt/HomePage.xml"),
            };
            for (int i = 0; i < 3; ++i) {
                auto *feed = new QLineEdit(group);
                feed->setClearButtonEnabled(true);
                feed->setPlaceholderText(defaults.at(i));
                m_krellwireFeeds.append(feed);
                form->addRow(QStringLiteral("Feed %1:").arg(i + 1), feed);
            }

            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krellwire"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrellstockPlugin()) {
            auto *pluginPage   = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group       = new QGroupBox(QStringLiteral("KrellStock"), pluginPage);
            auto *groupLayout = new QVBoxLayout(group);
            m_krellstockTickerEnabled =
                new QCheckBox(QStringLiteral("Show scrolling ticker panel"), group);
            m_krellstockQuotesEnabled =
                new QCheckBox(QStringLiteral("Show detailed quote panel"), group);
            groupLayout->addWidget(m_krellstockTickerEnabled);
            groupLayout->addWidget(m_krellstockQuotesEnabled);
            auto *intervalRow = new QHBoxLayout;
            auto *intervalLbl = new QLabel(QStringLiteral("Refresh every:"), group);
            m_krellstockUpdateMs = new QSpinBox(group);
            m_krellstockUpdateMs->setRange(60000, 3600000);
            m_krellstockUpdateMs->setSingleStep(60000);
            m_krellstockUpdateMs->setSuffix(QStringLiteral(" ms"));
            intervalRow->addWidget(intervalLbl);
            intervalRow->addWidget(m_krellstockUpdateMs, 1);
            groupLayout->addLayout(intervalRow);
            auto *symGroup = new QGroupBox(QStringLiteral("Symbols  (up to 10)"), group);
            auto *symGrid  = new QGridLayout(symGroup);
            symGrid->setHorizontalSpacing(12);
            static const QStringList kExamples = {
                QStringLiteral("AAPL"),    QStringLiteral("MSFT"),
                QStringLiteral("BTC-USD"), QStringLiteral("ETH-USD"),
                QStringLiteral("NVDA"),    QStringLiteral("TSLA"),
                QStringLiteral("BP.L"),    QStringLiteral("SAP.DE"),
                QStringLiteral("7203.T"),  QStringLiteral("0700.HK"),
            };
            for (int i = 0; i < kMaxStockSymbols; ++i) {
                auto *lbl  = new QLabel(QStringLiteral("%1:").arg(i + 1), symGroup);
                auto *edit = new QLineEdit(symGroup);
                edit->setMaxLength(20);
                edit->setClearButtonEnabled(true);
                edit->setPlaceholderText(kExamples.at(i));
                edit->setToolTip(QStringLiteral(
                    "Yahoo Finance symbol.\n"
                    "US: AAPL MSFT NVDA  Crypto: BTC-USD ETH-USD\n"
                    "London: BP.L  Frankfurt: SAP.DE\n"
                    "Tokyo: 7203.T  Hong Kong: 0700.HK"));
                lbl->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
                const int row = i / 2, col = (i % 2) * 2;
                symGrid->addWidget(lbl,  row, col,     Qt::AlignRight);
                symGrid->addWidget(edit, row, col + 1, Qt::AlignLeft);
                m_krellstockSymbols.append(edit);
            }
            symGrid->setColumnStretch(1, 1);
            symGrid->setColumnStretch(3, 1);
            groupLayout->addWidget(symGroup);
            auto *help = new QLabel(group);
            help->setWordWrap(true);
            help->setTextFormat(Qt::RichText);
            help->setOpenExternalLinks(true);
            help->setTextInteractionFlags(Qt::TextBrowserInteraction);
            help->setText(QStringLiteral(
                "Data from <b>Yahoo Finance</b> - no API key needed. "
                "Suffixes: <code>.L</code> London, <code>.DE</code> Frankfurt, "
                "<code>.T</code> Tokyo, <code>.HK</code> Hong Kong. "
                "Crypto: <code>BTC-USD</code>, <code>ETH-USD</code>. "
                "<a href=\"https://finance.yahoo.com\">Search symbols at finance.yahoo.com</a>"));
            groupLayout->addWidget(help);
            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("KrellStock"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrellmailPlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krellmail"), pluginPage);
            auto *groupLayout = new QVBoxLayout(group);
            auto *form = new QFormLayout;

            m_krellmailEnabled =
                new QCheckBox(QStringLiteral("Show Krellmail mail monitor"), group);
            form->addRow(QString(), m_krellmailEnabled);

            m_krellmailUpdateMs = new QSpinBox(group);
            m_krellmailUpdateMs->setObjectName(QStringLiteral("krellmail-update-interval"));
            m_krellmailUpdateMs->setRange(30000, 3600000);
            m_krellmailUpdateMs->setSingleStep(30000);
            m_krellmailUpdateMs->setSuffix(QStringLiteral(" ms"));
            form->addRow(QStringLiteral("Update interval:"), m_krellmailUpdateMs);

            m_krellmailIconStyle = new QComboBox(group);
            m_krellmailIconStyle->setObjectName(QStringLiteral("krellmail-icon-style"));
            m_krellmailIconStyle->addItem(QStringLiteral("Envelope"), QStringLiteral("envelope"));
            m_krellmailIconStyle->addItem(QStringLiteral("Envelope with Tux"), QStringLiteral("tux"));
            m_krellmailIconStyle->addItem(QStringLiteral("Follow Theme"), QStringLiteral("theme"));
            sizeAppearanceSelector(m_krellmailIconStyle, 22);
            form->addRow(QStringLiteral("Mail animation:"), m_krellmailIconStyle);
            groupLayout->addLayout(form);

            m_krellmailAccountsContainer = new QWidget(group);
            m_krellmailAccountsLayout = new QVBoxLayout(m_krellmailAccountsContainer);
            m_krellmailAccountsLayout->setContentsMargins(0, 0, 0, 0);
            m_krellmailAccountsLayout->setSpacing(6);
            groupLayout->addWidget(m_krellmailAccountsContainer);

            auto *buttonRow = new QHBoxLayout;
            buttonRow->addStretch(1);
            m_krellmailAddAccount = new QPushButton(QStringLiteral("+"), group);
            m_krellmailAddAccount->setFixedWidth(32);
            m_krellmailAddAccount->setToolTip(QStringLiteral("Add mail account"));
            buttonRow->addWidget(m_krellmailAddAccount);
            groupLayout->addLayout(buttonRow);

            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krellmail"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (hasKrellSpectrumPlugin()) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("KrellSpectrum"), pluginPage);
            auto *form = new QFormLayout(group);

            m_krellspectrumEnabled =
                new QCheckBox(QStringLiteral("Show KrellSpectrum visualizer"), group);
            form->addRow(QString(), m_krellspectrumEnabled);

            m_krellspectrumVisualMode = new QComboBox(group);
            m_krellspectrumVisualMode->addItem(QStringLiteral("Bars"), QStringLiteral("bars"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Smooth bars"), QStringLiteral("smooth_bars"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Waveform"), QStringLiteral("waveform"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Filled waveform"), QStringLiteral("filled_waveform"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Circular"), QStringLiteral("circular"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Particles"), QStringLiteral("particles"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Blurscope"), QStringLiteral("blur_scope"));
            m_krellspectrumVisualMode->addItem(QStringLiteral("Centered bars"), QStringLiteral("center_bars"));
            form->addRow(QStringLiteral("Visual mode:"), m_krellspectrumVisualMode);

            m_krellspectrumBandCount = new QComboBox(group);
            for (int bands : {16, 32, 64, 128})
                m_krellspectrumBandCount->addItem(QString::number(bands), bands);
            form->addRow(QStringLiteral("Bands:"), m_krellspectrumBandCount);

            m_krellspectrumSensitivity = new QDoubleSpinBox(group);
            m_krellspectrumSensitivity->setRange(0.2, 8.0);
            m_krellspectrumSensitivity->setSingleStep(0.05);
            m_krellspectrumSensitivity->setDecimals(2);
            form->addRow(QStringLiteral("Sensitivity:"), m_krellspectrumSensitivity);

            m_krellspectrumSmoothing = new QDoubleSpinBox(group);
            m_krellspectrumSmoothing->setRange(0.0, 0.95);
            m_krellspectrumSmoothing->setSingleStep(0.05);
            m_krellspectrumSmoothing->setDecimals(2);
            form->addRow(QStringLiteral("Smoothing:"), m_krellspectrumSmoothing);

            m_krellspectrumColorMode = new QComboBox(group);
            m_krellspectrumColorMode->addItem(QStringLiteral("Gradient"), QStringLiteral("gradient"));
            m_krellspectrumColorMode->addItem(QStringLiteral("Theme/static"), QStringLiteral("theme"));
            m_krellspectrumColorMode->addItem(QStringLiteral("Per-band"), QStringLiteral("per_band"));
            m_krellspectrumColorMode->addItem(QStringLiteral("Reactive"), QStringLiteral("reactive"));
            m_krellspectrumColorMode->addItem(QStringLiteral("Static color"), QStringLiteral("static"));
            form->addRow(QStringLiteral("Color mode:"), m_krellspectrumColorMode);

            m_krellspectrumBackend = new QComboBox(group);
            m_krellspectrumBackend->addItem(QStringLiteral("Auto"), QStringLiteral("auto"));
            m_krellspectrumBackend->addItem(QStringLiteral("PipeWire"), QStringLiteral("pipewire"));
            m_krellspectrumBackend->addItem(QStringLiteral("PulseAudio"), QStringLiteral("pulse"));
            form->addRow(QStringLiteral("Backend:"), m_krellspectrumBackend);

            m_krellspectrumDevice = new QLineEdit(group);
            m_krellspectrumDevice->setClearButtonEnabled(true);
            m_krellspectrumDevice->setPlaceholderText(QStringLiteral("blank = default; use monitor/source name if needed"));
            form->addRow(QStringLiteral("Device:"), m_krellspectrumDevice);

            m_krellspectrumFps = new QSpinBox(group);
            m_krellspectrumFps->setRange(8, 60);
            m_krellspectrumFps->setSuffix(QStringLiteral(" fps"));
            form->addRow(QStringLiteral("FPS cap:"), m_krellspectrumFps);

            m_krellspectrumHeight = new QSpinBox(group);
            m_krellspectrumHeight->setRange(24, 220);
            m_krellspectrumHeight->setSuffix(QStringLiteral(" px"));
            form->addRow(QStringLiteral("Height:"), m_krellspectrumHeight);

            m_krellspectrumPeakHold = new QCheckBox(QStringLiteral("Peak hold"), group);
            form->addRow(QString(), m_krellspectrumPeakHold);

            m_krellspectrumStereoSplit = new QCheckBox(QStringLiteral("Stereo split"), group);
            form->addRow(QString(), m_krellspectrumStereoSplit);

            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("KrellSpectrum"));
            m_pluginStack->addWidget(pluginPage);
        }

        auto addSimplePluginPage = [this](const QString &id,
                                          const QString &title,
                                          const QString &description,
                                          QCheckBox **member) {
            if (!hasPlugin(id)) return;
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(title, pluginPage);
            auto *form = new QFormLayout(group);
            *member = new QCheckBox(QStringLiteral("Show %1 panel").arg(title), group);
            form->addRow(QString(), *member);
            auto *label = new QLabel(description, group);
            label->setWordWrap(true);
            form->addRow(QStringLiteral("Shows:"), label);
            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(title);
            m_pluginStack->addWidget(pluginPage);
        };
        if (hasPlugin(QStringLiteral("krellpkg"))) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("Krellpkg"), pluginPage);
            auto *form = new QFormLayout(group);
            QSettings pkgSettings;

            m_krellpkgEnabled = new QCheckBox(QStringLiteral("Show Krellpkg panel"), group);
            form->addRow(QString(), m_krellpkgEnabled);

            m_krellpkgIncludePatterns = new QLineEdit(group);
            m_krellpkgIncludePatterns->setClearButtonEnabled(true);
            m_krellpkgIncludePatterns->setPlaceholderText(QStringLiteral("kernel*, firefox, openssl"));
            form->addRow(QStringLiteral("Only packages:"), m_krellpkgIncludePatterns);

            m_krellpkgExcludePatterns = new QLineEdit(group);
            m_krellpkgExcludePatterns->setClearButtonEnabled(true);
            m_krellpkgExcludePatterns->setPlaceholderText(QStringLiteral("linux-firmware, *-debug"));
            form->addRow(QStringLiteral("Hide packages:"), m_krellpkgExcludePatterns);

            auto *systems = new QGridLayout;
            const QList<QPair<QString, QString>> packageSystems = {
                {QStringLiteral("pacman"), QStringLiteral("pacman")},
                {QStringLiteral("aur"), QStringLiteral("AUR")},
                {QStringLiteral("apt"), QStringLiteral("apt")},
                {QStringLiteral("dnf"), QStringLiteral("dnf")},
                {QStringLiteral("zypper"), QStringLiteral("zypper")},
                {QStringLiteral("apk"), QStringLiteral("apk")},
                {QStringLiteral("xbps"), QStringLiteral("XBPS")},
                {QStringLiteral("eopkg"), QStringLiteral("eopkg")},
                {QStringLiteral("emerge"), QStringLiteral("Portage")},
                {QStringLiteral("nix"), QStringLiteral("Nix")},
                {QStringLiteral("guix"), QStringLiteral("Guix")},
                {QStringLiteral("freebsd_pkg"), QStringLiteral("FreeBSD pkg")},
                {QStringLiteral("openbsd_pkg_add"), QStringLiteral("OpenBSD pkg_add")},
                {QStringLiteral("netbsd_pkgin"), QStringLiteral("NetBSD pkgin")},
                {QStringLiteral("flatpak"), QStringLiteral("Flatpak")},
                {QStringLiteral("snap"), QStringLiteral("Snap")},
                {QStringLiteral("brew"), QStringLiteral("Homebrew")},
                {QStringLiteral("pipx"), QStringLiteral("pipx")},
                {QStringLiteral("npm"), QStringLiteral("npm global")},
                {QStringLiteral("gem"), QStringLiteral("RubyGems")},
                {QStringLiteral("cargo"), QStringLiteral("cargo-install")},
                {QStringLiteral("composer"), QStringLiteral("Composer global")},
            };
            for (int i = 0; i < packageSystems.size(); ++i) {
                const QString id = packageSystems.at(i).first;
                auto *cb = new QCheckBox(packageSystems.at(i).second, group);
                cb->setProperty("krellpkg_system_id", id);
#ifdef Q_OS_MACOS
                const bool defaultPackageSystem = id == QStringLiteral("brew");
#else
                const bool defaultPackageSystem = false;
#endif
                cb->setChecked(pkgSettings.value(QStringLiteral("plugins/krellpkg/systems/") + id,
                                                  defaultPackageSystem).toBool());
                systems->addWidget(cb, i / 2, i % 2);
                m_krellpkgSystemChecks.append(cb);
            }
            auto *systemsWidget = new QWidget(group);
            systemsWidget->setLayout(systems);
            form->addRow(QStringLiteral("Package systems:"), systemsWidget);

            auto *label = new QLabel(QStringLiteral(
                "Package name filters accept comma-separated names or wildcards. "
                "The plugin stays disabled until Show Krellpkg panel is checked."),
                group);
            label->setWordWrap(true);
            form->addRow(QStringLiteral("Filters:"), label);

            if (RemoteSource::instance()) {
                systemsWidget->setEnabled(false);
                m_krellpkgIncludePatterns->setEnabled(false);
                m_krellpkgExcludePatterns->setEnabled(false);
                label->setText(QStringLiteral("Shows available updates from this server's package lists. Local package-system selections and filters do not apply. The daemon checks every five minutes without installing upgrades."));
            }
            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("Krellpkg"));
            m_pluginStack->addWidget(pluginPage);
        }
        addSimplePluginPage(QStringLiteral("krellwifi"), QStringLiteral("KrellWiFi"),
                            QStringLiteral("Nearby WiFi AP count, strongest signal, busy channels, and security summary."),
                            &m_krellwifiEnabled);
        addSimplePluginPage(QStringLiteral("krellbluetooth"), QStringLiteral("Bluetooth"),
                            QStringLiteral("Connected local Bluetooth devices and battery levels when reported. Refreshes every 15 seconds; hover for full names and battery details. Remote hosts are not supported."),
                            &m_krellbluetoothEnabled);
        addSimplePluginPage(QStringLiteral("krellhealth"), QStringLiteral("KrellHealth"),
                            QStringLiteral("Compact health summary with tooltip details for failed services, storage, SMART, package transactions, certificates, time sync, backups, and reboot state."),
                            &m_krellhealthEnabled);
        addSimplePluginPage(QStringLiteral("krelltop"), QStringLiteral("KrellTop"),
                            QStringLiteral("Top CPU and memory processes from the local host or remote krellixd telemetry."),
                            &m_krelltopEnabled);
        if (hasPlugin(QStringLiteral("krellstack"))) {
            auto *pluginPage = new QWidget(m_pluginStack);
            auto *pluginLayout = new QVBoxLayout(pluginPage);
            auto *group = new QGroupBox(QStringLiteral("KrellStack"), pluginPage);
            auto *form = new QFormLayout(group);

            m_krellstackEnabled = new QCheckBox(QStringLiteral("Show KrellStack panel"), group);
            form->addRow(QString(), m_krellstackEnabled);

            m_krellstackHosts = new QLineEdit(group);
            m_krellstackHosts->setClearButtonEnabled(true);
            m_krellstackHosts->setPlaceholderText(QStringLiteral("mail.quantumbytz.com, mail.vibrixmedia.com"));
            m_krellstackHosts->setToolTip(QStringLiteral(
                "Comma-separated SSH hosts to scan for Docker containers, images, and compose stacks. "
                "Each host must accept non-interactive SSH and allow the user to run docker. "
                "Leave empty to scan only the local Docker/Podman/Kubernetes setup."));
            form->addRow(QStringLiteral("Remote Docker SSH hosts:"), m_krellstackHosts);

            auto *label = new QLabel(QStringLiteral(
                "The panel shows running/total containers, image count, compose stack count, unhealthy/restarting/exited "
                "containers, and whether local or remote hosts were scanned. Remote hosts are never enabled automatically."),
                group);
            label->setWordWrap(true);
            form->addRow(QStringLiteral("Shows:"), label);

            pluginLayout->addWidget(group);
            pluginLayout->addStretch(1);
            m_pluginList->addItem(QStringLiteral("KrellStack"));
            m_pluginStack->addWidget(pluginPage);
        }

        if (m_pluginList->count() == 0) {
            auto *empty = new QLabel(QStringLiteral("No editable plugins installed."), m_pluginStack);
            empty->setObjectName(QStringLiteral("no-plugin-settings"));
            empty->setAlignment(Qt::AlignCenter);
            m_pluginList->addItem(QStringLiteral("(none)"));
            m_pluginStack->addWidget(empty);
        }

        m_pluginList->setCurrentRow(0);
        connect(m_pluginList, &QListWidget::currentRowChanged,
                m_pluginStack, &QStackedWidget::setCurrentIndex);
        addPage(QStringLiteral("Plugins"), page);
    }

    sidebar->setCurrentRow(0);
    connect(sidebar, &QListWidget::currentRowChanged,
            stack, &QStackedWidget::setCurrentIndex);

    // ---------------- Footer: hint + close button ----------------
    auto *liveHint = new QLabel(
        QStringLiteral("Every change applies immediately."), this);
    liveHint->setWordWrap(true);
    QFont hintFont = liveHint->font();
    hintFont.setItalic(true);
    liveHint->setFont(hintFont);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::onAccept);
    auto *footer = new QHBoxLayout;
    footer->addWidget(liveHint, 1);
    footer->addWidget(buttons);
    // The dialog's floating corner grip can paint over the Close button.
    footer->addWidget(new QSizeGrip(this), 0, Qt::AlignBottom);
    root->addLayout(footer);

    // ---------------- Initial values + live wiring ----------------
    {
        QSignalBlocker b1(m_themeCombo);
        QSignalBlocker b2(m_alwaysOnTop);
        QSignalBlocker bSticky(m_stickyWindow);
        QSignalBlocker b3(m_clockAtTop);
        QSignalBlocker b4(m_militaryTime);
        QSignalBlocker b5(m_showFqdn);
        QSignalBlocker b6(m_updateMs);
        QSignalBlocker b7(m_scrollSpeed);
        QSignalBlocker b8(m_panelWidth);
        QSignalBlocker b9(m_krellHeight);
        QSignalBlocker b10(m_chartHeight);
        QSignalBlocker b11(m_hostEnabled);
        QSignalBlocker b12(m_clockEnabled);
        QSignalBlocker b13(m_cpuEnabled);
        QSignalBlocker b14(m_memEnabled);
        QSignalBlocker b15(m_procEnabled);
        QSignalBlocker b16(m_uptimeEnabled);
        QSignalBlocker b17(m_netEnabled);
        QSignalBlocker b18(m_netPortsEnabled);
        QSignalBlocker b19(m_diskEnabled);
        QSignalBlocker b20(m_sensorsEnabled);
        QSignalBlocker b21(m_batteryEnabled);
        QSignalBlocker b22(m_diskMode);
        loadFromSettings();
    }

    if (m_krellmailOAuth) {
        connect(m_krellmailOAuth, &KrellmailOAuthBroker::statusChanged,
                this, &SettingsDialog::setKrellmailOAuthStatus);
        connect(m_krellmailOAuth, &KrellmailOAuthBroker::authorized,
                this, &SettingsDialog::markKrellmailOAuthAuthorized);
        connect(m_krellmailOAuth, &KrellmailOAuthBroker::settingsChanged,
                this, &SettingsDialog::settingsApplied);
    }

    connect(m_themeCombo,
            QOverload<const QString &>::of(&QComboBox::currentTextChanged),
            this, [this](const QString &name) {
                QSettings().setValue(QStringLiteral("theme/name"), name);
                emit themeNameChanged(name);
            });
    connect(m_alwaysOnTop, &QCheckBox::toggled, this, [this](bool v) {
        QSettings().setValue(QStringLiteral("window/always_on_top"), v);
        emit alwaysOnTopChanged(v);
    });
    connect(m_stickyWindow, &QCheckBox::toggled, this, [this](bool v) {
        QSettings().setValue(QStringLiteral("window/sticky"), v);
        emit settingsApplied();
    });
    connect(m_clockAtTop, &QCheckBox::toggled, this, [this](bool v) {
        QSettings().setValue(QStringLiteral("window/clock_at_top"), v);
        emit panelStackChanged();
    });
    connect(m_militaryTime, &QCheckBox::toggled, this, [this](bool v) {
        QSettings().setValue(QStringLiteral("clock/military"), v);
        emit settingsApplied();
    });
    connect(m_showFqdn, &QCheckBox::toggled, this, [this](bool v) {
        QSettings().setValue(QStringLiteral("host/show_fqdn"), v);
        emit settingsApplied();
    });
    connect(m_updateMs, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        QSettings().setValue(QStringLiteral("update/interval_ms"), v);
        emit settingsApplied();
    });
    connect(m_scrollSpeed, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        QSettings().setValue(QStringLiteral("appearance/scroll_pps"), v);
        emit settingsApplied();
    });
    connect(m_panelWidth, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        QSettings().setValue(QStringLiteral("appearance/panel_width"), v);
        emit settingsApplied();
    });
    connect(m_krellHeight, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        QSettings().setValue(QStringLiteral("appearance/krell_height"), v);
        emit settingsApplied();
    });
    connect(m_chartHeight, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
        QSettings().setValue(QStringLiteral("appearance/chart_height"), v);
        emit settingsApplied();
    });

    auto wireMonitorToggle = [this](QCheckBox *cb, const char *key) {
        const QString k = QStringLiteral("monitors/") + QString::fromLatin1(key);
        connect(cb, &QCheckBox::toggled, this, [this, k](bool v) {
            QSettings().setValue(k, v);
            emit panelStackChanged();
        });
    };
    wireMonitorToggle(m_hostEnabled,    "host");
    wireMonitorToggle(m_clockEnabled,   "clock");
    wireMonitorToggle(m_cpuEnabled,     "cpu");
    wireMonitorToggle(m_procEnabled,    "proc");
    wireMonitorToggle(m_memEnabled,     "mem");
    wireMonitorToggle(m_uptimeEnabled,  "uptime");
    wireMonitorToggle(m_netEnabled,     "net");
    wireMonitorToggle(m_netPortsEnabled, "netports");
    wireMonitorToggle(m_diskEnabled,    "disk");
    wireMonitorToggle(m_sensorsEnabled, "sensors");
    wireMonitorToggle(m_batteryEnabled, "battery");

    if (m_sensorsAdvanced) {
        connect(m_sensorsAdvanced, &QPushButton::clicked, this, [this]() {
            QDialog dlg(this);
            dlg.setWindowTitle(QStringLiteral("Sensors Settings"));
            auto *layout = new QVBoxLayout(&dlg);
            auto *form   = new QFormLayout;
            QSettings s;
            auto *showAll = new QCheckBox(QStringLiteral("Show all sensor readings"), &dlg);
            showAll->setChecked(s.value(QStringLiteral("monitors/sensors/show_all"), false).toBool());
            showAll->setToolTip(QStringLiteral("When unchecked, show the hottest temperature per sensor chip instead of every core and probe."));
            form->addRow(showAll);
            auto *unit = new QComboBox(&dlg);
            unit->addItem(QStringLiteral("Celsius"),    false);
            unit->addItem(QStringLiteral("Fahrenheit"), true);
            unit->setCurrentIndex(s.value(QStringLiteral("monitors/sensors/use_fahrenheit"), false).toBool() ? 1 : 0);
            form->addRow(QStringLiteral("Temperature unit:"), unit);
            auto *mode = new QComboBox(&dlg);
            mode->addItem(QStringLiteral("Temperature + Percent"), 0);
            mode->addItem(QStringLiteral("Temperature only"),      1);
            mode->addItem(QStringLiteral("Percent only"),          2);
            const int modeIdx = s.value(QStringLiteral("monitors/sensors/display_mode"), 1).toInt();
            mode->setCurrentIndex(qBound(0, modeIdx, 2));
            form->addRow(QStringLiteral("Display mode:"), mode);
            auto *warn = new QSpinBox(&dlg);
            warn->setRange(20, 100); warn->setSuffix(QStringLiteral(" C"));
            warn->setValue(s.value(QStringLiteral("monitors/sensors/warn_celsius"), 70).toInt());
            form->addRow(QStringLiteral("Warn above:"), warn);
            auto *crit = new QSpinBox(&dlg);
            crit->setRange(20, 120); crit->setSuffix(QStringLiteral(" C"));
            crit->setValue(s.value(QStringLiteral("monitors/sensors/crit_celsius"), 85).toInt());
            form->addRow(QStringLiteral("Critical above:"), crit);
            layout->addLayout(form);
            auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
            connect(bb, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
            connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
            layout->addWidget(bb);
            if (dlg.exec() == QDialog::Accepted) {
                QSettings out;
                out.setValue(QStringLiteral("monitors/sensors/show_all"), showAll->isChecked());
                out.setValue(QStringLiteral("monitors/sensors/use_fahrenheit"), unit->currentData().toBool());
                out.setValue(QStringLiteral("monitors/sensors/display_mode"), mode->currentData().toInt());
                out.setValue(QStringLiteral("monitors/sensors/warn_celsius"), warn->value());
                out.setValue(QStringLiteral("monitors/sensors/crit_celsius"), crit->value());
                emit settingsApplied();
            }
        });
    }

    if (cpuModeCombo) {
        connect(cpuModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this, cpuModeCombo](int) {
                    QSettings().setValue(QStringLiteral("monitors/cpu/mode"),
                                         cpuModeCombo->currentData().toString());
                    emit panelStackChanged();
                });
    }
    if (m_diskMode) {
        connect(m_diskMode, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("monitors/disk/mode"),
                                         m_diskMode->currentData().toString());
                    emit panelStackChanged();
                });
    }
    if (m_cpuAdvanced) {
        connect(m_cpuAdvanced, &QPushButton::clicked, this, [this]() {
            QDialog dlg(this);
            dlg.setWindowTitle(QStringLiteral("CPU Settings"));
            auto *layout = new QVBoxLayout(&dlg);
            auto *form = new QFormLayout;
            QSettings s;

            auto *format = new QLineEdit(&dlg);
            format->setClearButtonEnabled(true);
            format->setPlaceholderText(QStringLiteral("{name}"));
            format->setText(s.value(QStringLiteral("monitors/cpu/label_format"),
                                    QStringLiteral("{name}")).toString());
            form->addRow(QStringLiteral("Name format:"), format);
            auto *formatHint = new QLabel(
                QStringLiteral("{name}/{index} use display numbering; {kernel}/{kernel_index} use OS CPU IDs."),
                &dlg);
            formatHint->setWordWrap(true);
            form->addRow(QString(), formatHint);

            auto *warn = new QSpinBox(&dlg);
            warn->setRange(1, 100);
            warn->setSuffix(QStringLiteral(" %"));
            warn->setValue(s.value(QStringLiteral("monitors/cpu/warn_percent"), 80).toInt());
            form->addRow(QStringLiteral("Warning:"), warn);

            auto *crit = new QSpinBox(&dlg);
            crit->setRange(1, 100);
            crit->setSuffix(QStringLiteral(" %"));
            crit->setValue(s.value(QStringLiteral("monitors/cpu/critical_percent"), 95).toInt());
            form->addRow(QStringLiteral("Critical:"), crit);
            layout->addLayout(form);

            auto *advancedButtons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dlg);
            connect(advancedButtons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
            connect(advancedButtons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
            layout->addWidget(advancedButtons);
            if (dlg.exec() == QDialog::Accepted) {
                QSettings out;
                out.setValue(QStringLiteral("monitors/cpu/label_format"),
                             format->text().trimmed().isEmpty()
                                 ? QStringLiteral("{name}")
                                 : format->text().trimmed());
                out.setValue(QStringLiteral("monitors/cpu/warn_percent"), warn->value());
                out.setValue(QStringLiteral("monitors/cpu/critical_percent"), crit->value());
                emit panelStackChanged();
            }
        });
    }

    if (m_krellkamEnabled) {
        connect(m_krellkamEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellkam/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellkamAllowCommands) {
        connect(m_krellkamAllowCommands, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellkam/allow_command_sources"), v);
            emit settingsApplied();
        });
    }
    if (m_krellkamUpdateMs) {
        connect(m_krellkamUpdateMs, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/interval_ms"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellkamFieldHeight) {
        connect(m_krellkamFieldHeight, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/field_height"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellkamYoutubeCookiesFile) {
        connect(m_krellkamYoutubeCookiesFile, &QLineEdit::textEdited,
                this, [this](const QString &value) {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_cookies_file"),
                                         value.trimmed());
                });
        connect(m_krellkamYoutubeCookiesFile, &QLineEdit::editingFinished,
                this, [this]() {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_cookies_file"),
                                         m_krellkamYoutubeCookiesFile->text().trimmed());
                    emit settingsApplied();
                });
    }
    if (m_krellkamYoutubeCookiesBrowser) {
        connect(m_krellkamYoutubeCookiesBrowser,
                QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_cookies_from_browser"),
                                         m_krellkamYoutubeCookiesBrowser->currentData().toString());
                    emit settingsApplied();
                });
    }
    if (m_krellkamYoutubeExtractorArgs) {
        connect(m_krellkamYoutubeExtractorArgs, &QLineEdit::textEdited,
                this, [this](const QString &value) {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_extractor_args"),
                                         value.trimmed());
                });
        connect(m_krellkamYoutubeExtractorArgs, &QLineEdit::editingFinished,
                this, [this]() {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_extractor_args"),
                                         m_krellkamYoutubeExtractorArgs->text().trimmed());
                    emit settingsApplied();
                });
    }
    if (m_krellkamYoutubeExtraArgs) {
        connect(m_krellkamYoutubeExtraArgs, &QLineEdit::textEdited,
                this, [this](const QString &value) {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_yt_dlp_args"),
                                         value.trimmed());
                });
        connect(m_krellkamYoutubeExtraArgs, &QLineEdit::editingFinished,
                this, [this]() {
                    QSettings().setValue(QStringLiteral("plugins/krellkam/youtube_yt_dlp_args"),
                                         m_krellkamYoutubeExtraArgs->text().trimmed());
                    emit settingsApplied();
                });
    }
    // Krellkam title/type/source edits save to QSettings on tab-out but do
    // NOT trigger settingsApplied — kicking the live monitor on every
    // editingFinished would fire yt-dlp at half-typed URLs and waste cycles.
    // The user pushes the new values into the live panel by clicking the
    // "Update Now" button below.
    for (int i = 0; i < m_krellkamTitles.size(); ++i) {
        QLineEdit *edit = m_krellkamTitles.at(i);
        const QString key = QStringLiteral("plugins/krellkam/title%1").arg(i + 1);
        connect(edit, &QLineEdit::editingFinished, this, [edit, key]() {
            QSettings().setValue(key, edit->text().trimmed());
        });
    }
    for (int i = 0; i < m_krellkamTypes.size(); ++i) {
        QComboBox *type = m_krellkamTypes.at(i);
        const QString key = QStringLiteral("plugins/krellkam/type%1").arg(i + 1);
        connect(type, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [type, key](int) {
                    QSettings().setValue(key, type->currentData().toString());
                });
    }
    for (int i = 0; i < m_krellkamSources.size(); ++i) {
        QLineEdit *edit = m_krellkamSources.at(i);
        const QString key = QStringLiteral("plugins/krellkam/source%1").arg(i + 1);
        connect(edit, &QLineEdit::editingFinished, this, [edit, key]() {
            QSettings().setValue(key, edit->text().trimmed());
        });
    }
    if (m_krellkamApply) {
        connect(m_krellkamApply, &QPushButton::clicked, this, [this]() {
            // Flush any still-focused editingFinished into QSettings before
            // the live tick fires (Qt doesn't auto-fire it on button-click).
            if (QWidget *fw = QApplication::focusWidget())
                fw->clearFocus();
            emit settingsApplied();
        });
    }
    if (m_krelldaciousEnabled) {
        connect(m_krelldaciousEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krelldacious/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellmoonEnabled) {
        connect(m_krellmoonEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellmoon/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellmoonSouthernHemisphere) {
        connect(m_krellmoonSouthernHemisphere, &QCheckBox::toggled,
                this, [this](bool v) {
            QSettings().setValue(
                QStringLiteral("plugins/krellmoon/southern_hemisphere"), v);
            // settingsApplied triggers refreshLiveSettings which repaints the
            // live monitors — the moon widget reads the setting on each paint
            // so this kicks the orientation flip without rebuilding the panel.
            emit settingsApplied();
        });
    }
    if (m_krellweatherEnabled) {
        connect(m_krellweatherEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellweather/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellweatherStation) {
        connect(m_krellweatherStation, &QLineEdit::editingFinished, this, [this]() {
            const QString code = m_krellweatherStation->text().trimmed().toUpper();
            m_krellweatherStation->setText(code);
            QSettings().setValue(QStringLiteral("plugins/krellweather/station"), code);
            emit settingsApplied();
        });
    }
    if (m_krellweatherUnits) {
        connect(m_krellweatherUnits, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("plugins/krellweather/units"),
                                         m_krellweatherUnits->currentData().toString());
                    emit settingsApplied();
                });
    }
    if (m_krellweatherIconMode) {
        connect(m_krellweatherIconMode, &QComboBox::activated, this, [this](int i) {
            QSettings settings;
            const auto key = QStringLiteral("plugins/krellweather/icon_mode");
            const auto mode = m_krellweatherIconMode->itemData(i);
            if (settings.value(key, QStringLiteral("color")) == mode) return;
            settings.setValue(key, mode);
            emit settingsApplied();
        });
    }
    if (m_krellweatherUpdateMs) {
        connect(m_krellweatherUpdateMs, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellweather/interval_ms"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellwireEnabled) {
        connect(m_krellwireEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellwire/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellwireItems) {
        connect(m_krellwireItems, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellwire/items"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellwireUpdateMs) {
        connect(m_krellwireUpdateMs, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellwire/interval_ms"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellwireScrollPps) {
        connect(m_krellwireScrollPps, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellwire/scroll_pps"), v);
                    emit settingsApplied();
                });
    }
    for (int i = 0; i < m_krellwireFeeds.size(); ++i) {
        QLineEdit *feed = m_krellwireFeeds.at(i);
        const QString key = QStringLiteral("plugins/krellwire/feed%1").arg(i + 1);
        connect(feed, &QLineEdit::editingFinished, this, [this, feed, key]() {
            QSettings().setValue(key, feed->text().trimmed());
            emit settingsApplied();
        });
    }
    if (m_krellstockTickerEnabled) {
        connect(m_krellstockTickerEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellstock/ticker_enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellstockQuotesEnabled) {
        connect(m_krellstockQuotesEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellstock/quotes_enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellstockUpdateMs) {
        connect(m_krellstockUpdateMs, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellstock/interval_ms"), v);
                    emit settingsApplied();
                });
    }
    for (int i = 0; i < m_krellstockSymbols.size(); ++i) {
        QLineEdit *edit = m_krellstockSymbols.at(i);
        const QString key = QStringLiteral("plugins/krellstock/symbol%1").arg(i + 1);
        auto saveStockSymbol = [this, edit, key]() {
            const QString value = edit->text().trimmed().toUpper();
            if (edit->text() != value) {
                const QSignalBlocker blocker(edit);
                edit->setText(value);
            }
            QSettings().setValue(key, value);
            emit settingsApplied();
        };
        connect(edit, &QLineEdit::textEdited, this, saveStockSymbol);
        connect(edit, &QLineEdit::editingFinished, this, saveStockSymbol);
    }

    if (m_krellmailEnabled) {
        connect(m_krellmailEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellmail/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellmailUpdateMs) {
        connect(m_krellmailUpdateMs, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellmail/update_ms"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellmailAddAccount)
        connect(m_krellmailAddAccount, &QPushButton::clicked, this, &SettingsDialog::addKrellmailAccount);
    if (m_krellmailIconStyle) {
        connect(m_krellmailIconStyle, &QComboBox::activated, this, [this](int index) {
            QSettings().setValue(QStringLiteral("plugins/krellmail/icon_style"),
                                 m_krellmailIconStyle->itemData(index));
            emit settingsApplied();
        });
    }
    if (m_krellspectrumEnabled) {
        connect(m_krellspectrumEnabled, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellspectrum/enabled"), v);
            emit panelStackChanged();
        });
    }
    if (m_krellspectrumVisualMode) {
        connect(m_krellspectrumVisualMode, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/visual_mode"),
                                         m_krellspectrumVisualMode->currentData().toString());
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumBandCount) {
        connect(m_krellspectrumBandCount, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/bands"),
                                         m_krellspectrumBandCount->currentData().toInt());
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumSensitivity) {
        connect(m_krellspectrumSensitivity, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, [this](double v) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/sensitivity"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumSmoothing) {
        connect(m_krellspectrumSmoothing, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
                this, [this](double v) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/smoothing"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumColorMode) {
        connect(m_krellspectrumColorMode, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/color_mode"),
                                         m_krellspectrumColorMode->currentData().toString());
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumBackend) {
        connect(m_krellspectrumBackend, QOverload<int>::of(&QComboBox::currentIndexChanged),
                this, [this](int) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/backend"),
                                         m_krellspectrumBackend->currentData().toString());
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumDevice) {
        connect(m_krellspectrumDevice, &QLineEdit::editingFinished, this, [this]() {
            QSettings().setValue(QStringLiteral("plugins/krellspectrum/device"),
                                 m_krellspectrumDevice->text().trimmed());
            emit settingsApplied();
        });
    }
    if (m_krellspectrumFps) {
        connect(m_krellspectrumFps, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/fps"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumHeight) {
        connect(m_krellspectrumHeight, QOverload<int>::of(&QSpinBox::valueChanged),
                this, [this](int v) {
                    QSettings().setValue(QStringLiteral("plugins/krellspectrum/height"), v);
                    emit settingsApplied();
                });
    }
    if (m_krellspectrumPeakHold) {
        connect(m_krellspectrumPeakHold, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellspectrum/peak_hold"), v);
            emit settingsApplied();
        });
    }
    if (m_krellspectrumStereoSplit) {
        connect(m_krellspectrumStereoSplit, &QCheckBox::toggled, this, [this](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellspectrum/stereo_split"), v);
            emit settingsApplied();
        });
    }
    auto wireSimplePlugin = [this](QCheckBox *cb, const QString &key) {
        if (!cb) return;
        connect(cb, &QCheckBox::toggled, this, [this, key](bool v) {
            QSettings().setValue(key, v);
            emit panelStackChanged();
        });
    };
    wireSimplePlugin(m_krellpkgEnabled, QStringLiteral("plugins/krellpkg/enabled"));
    for (QCheckBox *cb : std::as_const(m_krellpkgSystemChecks)) {
        if (!cb) continue;
        const QString id = cb->property("krellpkg_system_id").toString();
        connect(cb, &QCheckBox::toggled, this, [this, id](bool v) {
            QSettings().setValue(QStringLiteral("plugins/krellpkg/systems/") + id, v);
            emit settingsApplied();
        });
    }
    if (m_krellpkgIncludePatterns) {
        connect(m_krellpkgIncludePatterns, &QLineEdit::editingFinished, this, [this]() {
            QSettings().setValue(QStringLiteral("plugins/krellpkg/include_patterns"),
                                 m_krellpkgIncludePatterns->text().trimmed());
            emit settingsApplied();
        });
    }
    if (m_krellpkgExcludePatterns) {
        connect(m_krellpkgExcludePatterns, &QLineEdit::editingFinished, this, [this]() {
            QSettings().setValue(QStringLiteral("plugins/krellpkg/exclude_patterns"),
                                 m_krellpkgExcludePatterns->text().trimmed());
            emit settingsApplied();
        });
    }
    wireSimplePlugin(m_krellwifiEnabled, QStringLiteral("plugins/krellwifi/enabled"));
    wireSimplePlugin(m_krellbluetoothEnabled, QStringLiteral("plugins/krellbluetooth/enabled"));
    wireSimplePlugin(m_krellhealthEnabled, QStringLiteral("plugins/krellhealth/enabled"));
    wireSimplePlugin(m_krelltopEnabled, QStringLiteral("plugins/krelltop/enabled"));
    wireSimplePlugin(m_krellstackEnabled, QStringLiteral("plugins/krellstack/enabled"));
    if (m_krellstackHosts) {
        connect(m_krellstackHosts, &QLineEdit::editingFinished, this, [this]() {
            QSettings().setValue(QStringLiteral("plugins/krellstack/hosts"),
                                 m_krellstackHosts->text().trimmed());
            emit settingsApplied();
        });
    }

    populatePlugins();
}

void SettingsDialog::addPluginSettingsPage(const QString &name, QWidget *page)
{
    if (!page) return;
    if (auto *empty = m_pluginStack->findChild<QLabel *>(QStringLiteral("no-plugin-settings"))) {
        m_pluginStack->removeWidget(empty);
        delete empty;
        m_pluginList->clear();
    }
    m_pluginStack->addWidget(page);
    m_pluginList->addItem(name);
    if (m_pluginList->currentRow() < 0) m_pluginList->setCurrentRow(0);
}

SettingsDialog::~SettingsDialog() = default;

void SettingsDialog::closeEvent(QCloseEvent *event)
{
    if (m_krellmailOAuth && m_krellmailOAuth->isActive()) {
        event->ignore();
        const int account = m_krellmailOAuth->activeAccount();
        if (account >= 0 && account < m_krellmailAccounts.size()) {
            m_krellmailAccounts[account].status->setText(QStringLiteral(
                "Finish Google authorization or paste the failed callback URL before closing settings."));
        }
        raise();
        activateWindow();
        return;
    }
    QDialog::closeEvent(event);
}

void SettingsDialog::loadFromSettings()
{
    QSettings s;

    const int themeIdx = m_themeCombo->findText(m_theme->name());
    if (themeIdx >= 0) m_themeCombo->setCurrentIndex(themeIdx);

    m_alwaysOnTop  ->setChecked(s.value(QStringLiteral("window/always_on_top"), false).toBool());
    m_stickyWindow ->setChecked(s.value(QStringLiteral("window/sticky"), false).toBool());
    m_clockAtTop   ->setChecked(s.value(QStringLiteral("window/clock_at_top"),  true ).toBool());
    m_militaryTime ->setChecked(s.value(QStringLiteral("clock/military"),       true ).toBool());
    m_showFqdn     ->setChecked(s.value(QStringLiteral("host/show_fqdn"),       false).toBool());

    m_panelWidth ->setValue(s.value(QStringLiteral("appearance/panel_width"),  100).toInt());
    m_krellHeight->setValue(s.value(QStringLiteral("appearance/krell_height"),
                                    m_theme->metric(QStringLiteral("krell_height"), 8)).toInt());
    m_chartHeight->setValue(s.value(QStringLiteral("appearance/chart_height"),
                                    ThemePreferences::defaultChartHeight).toInt());

    m_updateMs   ->setValue(s.value(QStringLiteral("update/interval_ms"),  1000).toInt());
    m_scrollSpeed->setValue(s.value(QStringLiteral("appearance/scroll_pps"),
                                    kDefaultScrollPps).toInt());

    m_hostEnabled   ->setChecked(s.value(QStringLiteral("monitors/host"),    true).toBool());
    m_cpuEnabled    ->setChecked(s.value(QStringLiteral("monitors/cpu"),     true).toBool());
    m_memEnabled    ->setChecked(s.value(QStringLiteral("monitors/mem"),     true).toBool());
    m_procEnabled   ->setChecked(s.value(QStringLiteral("monitors/proc"),    true).toBool());
    m_clockEnabled  ->setChecked(s.value(QStringLiteral("monitors/clock"),   true).toBool());
    m_uptimeEnabled ->setChecked(s.value(QStringLiteral("monitors/uptime"),  true).toBool());
    m_netEnabled    ->setChecked(s.value(QStringLiteral("monitors/net"),     true).toBool());
    m_netPortsEnabled->setChecked(s.value(QStringLiteral("monitors/netports"), true).toBool());
    m_diskEnabled   ->setChecked(s.value(QStringLiteral("monitors/disk"),    true).toBool());
    m_sensorsEnabled->setChecked(s.value(QStringLiteral("monitors/sensors"), true).toBool());
    m_batteryEnabled->setChecked(s.value(QStringLiteral("monitors/battery"), true).toBool());
    if (m_diskMode) {
        const QString mode = s.value(QStringLiteral("monitors/disk/mode"),
                                     QStringLiteral("per-disk")).toString();
        const int idx = m_diskMode->findData(mode);
        m_diskMode->setCurrentIndex(idx >= 0 ? idx : 0);
    }

    if (m_krellkamEnabled) {
        m_krellkamEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellkam/enabled"), false).toBool());
    }
    if (m_krellkamAllowCommands) {
        m_krellkamAllowCommands->setChecked(
            s.value(QStringLiteral("plugins/krellkam/allow_command_sources"), false).toBool());
    }
    if (m_krellkamUpdateMs) {
        m_krellkamUpdateMs->setValue(
            s.value(QStringLiteral("plugins/krellkam/interval_ms"), 5000).toInt());
    }
    if (m_krellkamFieldHeight) {
        m_krellkamFieldHeight->setValue(
            s.value(QStringLiteral("plugins/krellkam/field_height"), 48).toInt());
    }
    if (m_krellkamYoutubeCookiesFile) {
        m_krellkamYoutubeCookiesFile->setText(
            s.value(QStringLiteral("plugins/krellkam/youtube_cookies_file")).toString());
    }
    if (m_krellkamYoutubeCookiesBrowser) {
        const QString browser =
            s.value(QStringLiteral("plugins/krellkam/youtube_cookies_from_browser"),
                    QStringLiteral("auto")).toString();
        const int idx = m_krellkamYoutubeCookiesBrowser->findData(browser);
        m_krellkamYoutubeCookiesBrowser->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_krellkamYoutubeExtractorArgs) {
        m_krellkamYoutubeExtractorArgs->setText(
            s.value(QStringLiteral("plugins/krellkam/youtube_extractor_args"),
                    QStringLiteral("youtube:player_client=tv,web_safari,mweb,default")).toString());
    }
    if (m_krellkamYoutubeExtraArgs) {
        m_krellkamYoutubeExtraArgs->setText(
            s.value(QStringLiteral("plugins/krellkam/youtube_yt_dlp_args")).toString());
    }
    for (int i = 0; i < m_krellkamTitles.size(); ++i) {
        m_krellkamTitles.at(i)->setText(
            s.value(QStringLiteral("plugins/krellkam/title%1").arg(i + 1)).toString());
    }
    for (int i = 0; i < m_krellkamTypes.size(); ++i) {
        QComboBox *type = m_krellkamTypes.at(i);
        const QString value =
            s.value(QStringLiteral("plugins/krellkam/type%1").arg(i + 1),
                    QStringLiteral("auto")).toString();
        const int idx = type->findData(value);
        type->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    for (int i = 0; i < m_krellkamSources.size(); ++i) {
        m_krellkamSources.at(i)->setText(
            s.value(QStringLiteral("plugins/krellkam/source%1").arg(i + 1)).toString());
    }
    if (m_krelldaciousEnabled) {
        m_krelldaciousEnabled->setChecked(
            s.value(QStringLiteral("plugins/krelldacious/enabled"), false).toBool());
    }
    if (m_krellmoonEnabled) {
        m_krellmoonEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellmoon/enabled"), false).toBool());
    }
    if (m_krellmoonSouthernHemisphere) {
        m_krellmoonSouthernHemisphere->setChecked(s.value(
            QStringLiteral("plugins/krellmoon/southern_hemisphere"),
            krellmoonDefaultSouthernHemisphereFromLocale()).toBool());
    }
    if (m_krellweatherEnabled) {
        m_krellweatherEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellweather/enabled"), false).toBool());
    }
    if (m_krellweatherStation) {
        const QString code = s.value(QStringLiteral("plugins/krellweather/station"),
                                     QStringLiteral("KMIA")).toString().toUpper();
        m_krellweatherStation->setText(code);
    }
    if (m_krellweatherUnits) {
        const QString units = s.value(QStringLiteral("plugins/krellweather/units"),
                                      QStringLiteral("F")).toString().toUpper();
        const int idx = m_krellweatherUnits->findData(units);
        m_krellweatherUnits->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_krellweatherIconMode) {
        const auto mode = s.value(QStringLiteral("plugins/krellweather/icon_mode")).toString();
        m_krellweatherIconMode->setCurrentIndex(qMax(0, m_krellweatherIconMode->findData(mode)));
    }
    if (m_krellweatherUpdateMs) {
        m_krellweatherUpdateMs->setValue(
            s.value(QStringLiteral("plugins/krellweather/interval_ms"), 600000).toInt());
    }
    if (m_krellwireEnabled) {
        m_krellwireEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellwire/enabled"), false).toBool());
    }
    if (m_krellwireItems) {
        m_krellwireItems->setValue(
            s.value(QStringLiteral("plugins/krellwire/items"), 3).toInt());
    }
    if (m_krellwireUpdateMs) {
        m_krellwireUpdateMs->setValue(
            s.value(QStringLiteral("plugins/krellwire/interval_ms"), 600000).toInt());
    }
    if (m_krellwireScrollPps) {
        m_krellwireScrollPps->setValue(
            s.value(QStringLiteral("plugins/krellwire/scroll_pps"), 28).toInt());
    }
    const QStringList wireDefaults = {
        QStringLiteral("https://feeds.bbci.co.uk/news/rss.xml"),
        QStringLiteral("https://feeds.npr.org/1001/rss.xml"),
        QStringLiteral("https://rss.nytimes.com/services/xml/rss/nyt/HomePage.xml"),
    };
    for (int i = 0; i < m_krellwireFeeds.size(); ++i) {
        m_krellwireFeeds.at(i)->setText(
            s.value(QStringLiteral("plugins/krellwire/feed%1").arg(i + 1),
                    i < wireDefaults.size() ? wireDefaults.at(i) : QString()).toString());
    }
    if (m_krellstockTickerEnabled) {
        m_krellstockTickerEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellstock/ticker_enabled"), false).toBool());
    }
    if (m_krellstockQuotesEnabled) {
        m_krellstockQuotesEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellstock/quotes_enabled"), true).toBool());
    }
    if (m_krellstockUpdateMs) {
        m_krellstockUpdateMs->setValue(
            s.value(QStringLiteral("plugins/krellstock/interval_ms"), 300000).toInt());
    }
    const QStringList stockDefaults = {
        QStringLiteral("AAPL"), QStringLiteral("MSFT"),
        QStringLiteral("BTC-USD"), QStringLiteral("ETH-USD"),
        QStringLiteral("NVDA"), QStringLiteral("TSLA"),
        QStringLiteral("BP.L"), QStringLiteral("SAP.DE"),
        QStringLiteral("7203.T"), QStringLiteral("0700.HK"),
    };
    for (int i = 0; i < m_krellstockSymbols.size(); ++i) {
        m_krellstockSymbols.at(i)->setText(
            s.value(QStringLiteral("plugins/krellstock/symbol%1").arg(i + 1),
                    i < stockDefaults.size() ? stockDefaults.at(i) : QString()).toString().toUpper());
    }
    if (m_krellmailEnabled) {
        m_krellmailEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellmail/enabled"), false).toBool());
    }
    if (m_krellmailUpdateMs) {
        m_krellmailUpdateMs->setValue(
            s.value(QStringLiteral("plugins/krellmail/update_ms"), 60000).toInt());
    }
    if (m_krellmailIconStyle) {
        const QString style = s.value(QStringLiteral("plugins/krellmail/icon_style")).toString();
        m_krellmailIconStyle->setCurrentIndex(qMax(0, m_krellmailIconStyle->findData(style)));
    }
    rebuildKrellmailAccounts();
    if (m_krellspectrumEnabled) {
        m_krellspectrumEnabled->setChecked(
            s.value(QStringLiteral("plugins/krellspectrum/enabled"), false).toBool());
    }
    if (m_krellspectrumVisualMode) {
        const QString mode = s.value(QStringLiteral("plugins/krellspectrum/visual_mode"),
                                     QStringLiteral("bars")).toString();
        const int idx = m_krellspectrumVisualMode->findData(mode);
        m_krellspectrumVisualMode->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_krellspectrumBandCount) {
        const int bands = s.value(QStringLiteral("plugins/krellspectrum/bands"), 32).toInt();
        const int idx = m_krellspectrumBandCount->findData(bands);
        m_krellspectrumBandCount->setCurrentIndex(idx >= 0 ? idx : 1);
    }
    if (m_krellspectrumSensitivity) {
        m_krellspectrumSensitivity->setValue(
            s.value(QStringLiteral("plugins/krellspectrum/sensitivity"), 1.35).toDouble());
    }
    if (m_krellspectrumSmoothing) {
        m_krellspectrumSmoothing->setValue(
            s.value(QStringLiteral("plugins/krellspectrum/smoothing"), 0.38).toDouble());
    }
    if (m_krellspectrumColorMode) {
        const QString mode = s.value(QStringLiteral("plugins/krellspectrum/color_mode"),
                                     QStringLiteral("gradient")).toString();
        const int idx = m_krellspectrumColorMode->findData(mode);
        m_krellspectrumColorMode->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_krellspectrumBackend) {
        const QString backend = s.value(QStringLiteral("plugins/krellspectrum/backend"),
                                        QStringLiteral("auto")).toString();
        const int idx = m_krellspectrumBackend->findData(backend);
        m_krellspectrumBackend->setCurrentIndex(idx >= 0 ? idx : 0);
    }
    if (m_krellspectrumDevice) {
        m_krellspectrumDevice->setText(
            s.value(QStringLiteral("plugins/krellspectrum/device")).toString());
    }
    if (m_krellspectrumFps) {
        m_krellspectrumFps->setValue(
            s.value(QStringLiteral("plugins/krellspectrum/fps"), 45).toInt());
    }
    if (m_krellspectrumHeight) {
        m_krellspectrumHeight->setValue(
            s.value(QStringLiteral("plugins/krellspectrum/height"),
                    m_theme->metric(QStringLiteral("chart_height"), 44)).toInt());
    }
    if (m_krellspectrumPeakHold) {
        m_krellspectrumPeakHold->setChecked(
            s.value(QStringLiteral("plugins/krellspectrum/peak_hold"), true).toBool());
    }
    if (m_krellspectrumStereoSplit) {
        m_krellspectrumStereoSplit->setChecked(
            s.value(QStringLiteral("plugins/krellspectrum/stereo_split"), false).toBool());
    }
    if (m_krellpkgEnabled)
        m_krellpkgEnabled->setChecked(s.value(QStringLiteral("plugins/krellpkg/enabled"), false).toBool());
    for (QCheckBox *cb : std::as_const(m_krellpkgSystemChecks)) {
        if (!cb) continue;
        const QString id = cb->property("krellpkg_system_id").toString();
        cb->setChecked(s.value(QStringLiteral("plugins/krellpkg/systems/") + id, false).toBool());
    }
    if (m_krellpkgIncludePatterns)
        m_krellpkgIncludePatterns->setText(
            s.value(QStringLiteral("plugins/krellpkg/include_patterns")).toString());
    if (m_krellpkgExcludePatterns)
        m_krellpkgExcludePatterns->setText(
            s.value(QStringLiteral("plugins/krellpkg/exclude_patterns")).toString());
    if (m_krellwifiEnabled)
        m_krellwifiEnabled->setChecked(s.value(QStringLiteral("plugins/krellwifi/enabled"), false).toBool());
    if (m_krellbluetoothEnabled)
        m_krellbluetoothEnabled->setChecked(s.value(QStringLiteral("plugins/krellbluetooth/enabled"), false).toBool());
    if (m_krellhealthEnabled)
        m_krellhealthEnabled->setChecked(s.value(QStringLiteral("plugins/krellhealth/enabled"), false).toBool());
    if (m_krelltopEnabled)
        m_krelltopEnabled->setChecked(s.value(QStringLiteral("plugins/krelltop/enabled"), false).toBool());
    if (m_krellstackEnabled)
        m_krellstackEnabled->setChecked(s.value(QStringLiteral("plugins/krellstack/enabled"), false).toBool());
    if (m_krellstackHosts)
        m_krellstackHosts->setText(s.value(QStringLiteral("plugins/krellstack/hosts")).toString());
}

int SettingsDialog::krellmailAccountCount() const
{
    QSettings s;
    if (s.contains(QStringLiteral("plugins/krellmail/account_count")))
        return qBound(0, s.value(QStringLiteral("plugins/krellmail/account_count"), 1).toInt(),
                      kMaxKrellmailAccounts);

    int legacyCount = 0;
    for (int i = 0; i < 3; ++i) {
        if (!s.value(krellmailAccountKey(i, QStringLiteral("host"))).toString().trimmed().isEmpty()
            || !s.value(krellmailAccountKey(i, QStringLiteral("username"))).toString().trimmed().isEmpty())
            legacyCount = i + 1;
    }
    return qMax(1, legacyCount);
}

void SettingsDialog::rebuildKrellmailAccounts()
{
    if (!m_krellmailAccountsLayout) return;
    QSettings s;

    while (QLayoutItem *item = m_krellmailAccountsLayout->takeAt(0)) {
        if (QWidget *w = item->widget())
            w->deleteLater();
        delete item;
    }
    m_krellmailAccounts.clear();

    const int count = krellmailAccountCount();
    s.setValue(QStringLiteral("plugins/krellmail/account_count"), count);

    for (int i = 0; i < count; ++i) {
        KrellmailAccountWidgets row;
        row.group = new QGroupBox(QStringLiteral("Account %1").arg(i + 1),
                                  m_krellmailAccountsContainer);
        auto *outer = new QVBoxLayout(row.group);
        auto *top = new QHBoxLayout;
        top->addStretch(1);
        row.remove = new QPushButton(QStringLiteral("-"), row.group);
        row.remove->setFixedWidth(32);
        row.remove->setToolTip(QStringLiteral("Delete mail account"));
        row.remove->setEnabled(count > 1);
        top->addWidget(row.remove);
        outer->addLayout(top);

        auto *form = new QFormLayout;
        row.protocol = new QComboBox(row.group);
        row.protocol->addItem(QStringLiteral("IMAP"), QStringLiteral("imap"));
        row.protocol->addItem(QStringLiteral("POP3"), QStringLiteral("pop3"));
        form->addRow(QStringLiteral("Protocol:"), row.protocol);

        row.auth = new QComboBox(row.group);
        row.auth->addItem(QStringLiteral("Password"), QStringLiteral("password"));
        row.auth->addItem(QStringLiteral("Gmail OAuth"), QStringLiteral("oauth"));
        form->addRow(QStringLiteral("Auth:"), row.auth);

        row.host = new QLineEdit(row.group);
        row.host->setClearButtonEnabled(true);
        row.host->setPlaceholderText(QStringLiteral("imap.gmail.com"));
        form->addRow(QStringLiteral("Server:"), row.host);

        row.port = new QSpinBox(row.group);
        row.port->setRange(1, 65535);
        form->addRow(QStringLiteral("Port:"), row.port);

        row.ssl = new QCheckBox(QStringLiteral("Use SSL/TLS"), row.group);
        form->addRow(QStringLiteral("Security:"), row.ssl);

        row.user = new QLineEdit(row.group);
        row.user->setClearButtonEnabled(true);
        form->addRow(QStringLiteral("User:"), row.user);

        row.password = new QLineEdit(row.group);
        row.password->setEchoMode(QLineEdit::Password);
        row.password->setClearButtonEnabled(true);
        form->addRow(QStringLiteral("Password:"), row.password);

        row.oauthClientId = new QLineEdit(row.group);
        row.oauthClientId->setClearButtonEnabled(true);
        row.oauthClientId->setPlaceholderText(QStringLiteral("Google OAuth desktop client ID"));
        form->addRow(QStringLiteral("OAuth client ID:"), row.oauthClientId);

        row.oauthClientSecret = new QLineEdit(row.group);
        row.oauthClientSecret->setEchoMode(QLineEdit::Password);
        row.oauthClientSecret->setClearButtonEnabled(true);
        row.oauthClientSecret->setPlaceholderText(QStringLiteral("Optional Google OAuth client secret"));
        form->addRow(QStringLiteral("OAuth secret:"), row.oauthClientSecret);

        row.authorize = new QPushButton(QStringLiteral("Authorize Gmail"), row.group);
        form->addRow(QString(), row.authorize);

        row.oauthCallbackUrl = new QLineEdit(row.group);
        row.oauthCallbackUrl->setClearButtonEnabled(true);
        row.oauthCallbackUrl->setPlaceholderText(QStringLiteral("Paste failed 127.0.0.1 callback URL here"));
        form->addRow(QStringLiteral("Callback URL:"), row.oauthCallbackUrl);

        row.oauthComplete = new QPushButton(QStringLiteral("Finish pasted callback"), row.group);
        form->addRow(QString(), row.oauthComplete);

        row.status = new QLabel(row.group);
        row.status->setWordWrap(true);
        row.status->setTextInteractionFlags(Qt::TextSelectableByMouse
                                            | Qt::LinksAccessibleByMouse);
        form->addRow(QString(), row.status);
        outer->addLayout(form);
        m_krellmailAccountsLayout->addWidget(row.group);

        const QString proto = s.value(krellmailAccountKey(i, QStringLiteral("protocol")),
                                      QStringLiteral("imap")).toString();
        row.protocol->setCurrentIndex(qMax(0, row.protocol->findData(proto)));
        const QString auth = s.value(krellmailAccountKey(i, QStringLiteral("auth")),
                                     QStringLiteral("password")).toString();
        row.auth->setCurrentIndex(qMax(0, row.auth->findData(auth)));
        const bool ssl = s.value(krellmailAccountKey(i, QStringLiteral("ssl")), true).toBool();
        row.ssl->setChecked(ssl);
        row.port->setValue(s.value(krellmailAccountKey(i, QStringLiteral("port")),
                                   defaultMailPort(proto, ssl)).toInt());
        row.host->setText(s.value(krellmailAccountKey(i, QStringLiteral("host"))).toString());
        row.user->setText(s.value(krellmailAccountKey(i, QStringLiteral("username"))).toString());
        row.password->setText(s.value(krellmailAccountKey(i, QStringLiteral("password"))).toString());
        row.oauthClientId->setText(s.value(krellmailAccountKey(i, QStringLiteral("oauth_client_id"))).toString());
        row.oauthClientSecret->setText(s.value(krellmailAccountKey(i, QStringLiteral("oauth_client_secret"))).toString());
        row.status->setText(s.value(krellmailAccountKey(i, QStringLiteral("oauth_refresh_token"))).toString().isEmpty()
                            ? QStringLiteral("Not authorized")
                            : QStringLiteral("Gmail authorized"));

        m_krellmailAccounts.append(row);
        const int index = i;
        auto updateAuthUi = [this, index]() {
            if (index < 0 || index >= m_krellmailAccounts.size()) return;
            KrellmailAccountWidgets &widgets = m_krellmailAccounts[index];
            const bool oauth = widgets.auth->currentData().toString() == QLatin1String("oauth");
            widgets.password->setEnabled(!oauth);
            widgets.oauthClientId->setEnabled(oauth);
            widgets.oauthClientSecret->setEnabled(oauth);
            widgets.authorize->setEnabled(oauth);
            widgets.oauthCallbackUrl->setEnabled(oauth);
            widgets.oauthComplete->setEnabled(oauth);
            if (oauth) {
                widgets.protocol->setCurrentIndex(qMax(0, widgets.protocol->findData(QStringLiteral("imap"))));
                widgets.host->setText(QStringLiteral("imap.gmail.com"));
                widgets.ssl->setChecked(true);
                widgets.port->setValue(993);
            }
        };
        updateAuthUi();
        auto save = [this, index]() { saveKrellmailAccount(index); };
        connect(row.protocol, QOverload<int>::of(&QComboBox::currentIndexChanged), this, save);
        connect(row.auth, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this, index, updateAuthUi](int) {
            updateAuthUi();
            saveKrellmailAccount(index);
        });
        connect(row.host, &QLineEdit::textChanged, this, save);
        connect(row.port, QOverload<int>::of(&QSpinBox::valueChanged), this, save);
        connect(row.ssl, &QCheckBox::toggled, this, save);
        connect(row.user, &QLineEdit::textChanged, this, save);
        connect(row.password, &QLineEdit::textChanged, this, save);
        connect(row.oauthClientId, &QLineEdit::textChanged, this, save);
        connect(row.oauthClientSecret, &QLineEdit::textChanged, this, save);
        connect(row.authorize, &QPushButton::clicked, this, [this, index]() {
            saveKrellmailAccount(index);
            beginKrellmailOAuth(index);
        });
        connect(row.oauthComplete, &QPushButton::clicked, this, [this, index]() {
            finishKrellmailOAuthFromCallbackUrl(index);
        });
        connect(row.remove, &QPushButton::clicked, this, [this, index]() { removeKrellmailAccount(index); });
    }
    m_krellmailAccountsLayout->addStretch(1);
}

void SettingsDialog::saveKrellmailAccount(int index)
{
    if (index < 0 || index >= m_krellmailAccounts.size()) return;
    const KrellmailAccountWidgets &row = m_krellmailAccounts.at(index);
    const bool oauth = row.auth->currentData().toString() == QLatin1String("oauth");
    QSettings s;
    s.setValue(krellmailAccountKey(index, QStringLiteral("protocol")),
               oauth ? QStringLiteral("imap") : row.protocol->currentData().toString());
    s.setValue(krellmailAccountKey(index, QStringLiteral("auth")), row.auth->currentData().toString());
    s.setValue(krellmailAccountKey(index, QStringLiteral("host")),
               oauth ? QStringLiteral("imap.gmail.com") : row.host->text().trimmed());
    s.setValue(krellmailAccountKey(index, QStringLiteral("port")), oauth ? 993 : row.port->value());
    s.setValue(krellmailAccountKey(index, QStringLiteral("ssl")), oauth ? true : row.ssl->isChecked());
    s.setValue(krellmailAccountKey(index, QStringLiteral("username")), row.user->text().trimmed());
    s.setValue(krellmailAccountKey(index, QStringLiteral("password")), row.password->text());
    s.setValue(krellmailAccountKey(index, QStringLiteral("oauth_client_id")), row.oauthClientId->text().trimmed());
    s.setValue(krellmailAccountKey(index, QStringLiteral("oauth_client_secret")), row.oauthClientSecret->text().trimmed());
    emit settingsApplied();
}

void SettingsDialog::addKrellmailAccount()
{
    QSettings s;
    const int count = krellmailAccountCount();
    if (count >= kMaxKrellmailAccounts) return;
    s.setValue(QStringLiteral("plugins/krellmail/account_count"), count + 1);
    s.setValue(krellmailAccountKey(count, QStringLiteral("protocol")), QStringLiteral("imap"));
    s.setValue(krellmailAccountKey(count, QStringLiteral("auth")), QStringLiteral("password"));
    s.setValue(krellmailAccountKey(count, QStringLiteral("ssl")), true);
    s.setValue(krellmailAccountKey(count, QStringLiteral("port")), 993);
    rebuildKrellmailAccounts();
    emit settingsApplied();
}

void SettingsDialog::removeKrellmailAccount(int index)
{
    QSettings s;
    const int count = krellmailAccountCount();
    if (index < 0 || index >= count || count <= 1) return;

    for (int dst = index; dst < count - 1; ++dst) {
        const int src = dst + 1;
        const QStringList keys = {QStringLiteral("protocol"), QStringLiteral("auth"), QStringLiteral("host"),
                                  QStringLiteral("port"), QStringLiteral("ssl"), QStringLiteral("username"),
                                  QStringLiteral("password"), QStringLiteral("oauth_client_id"),
                                  QStringLiteral("oauth_client_secret"),
                                  QStringLiteral("oauth_refresh_token")};
        for (const QString &key : keys)
            s.setValue(krellmailAccountKey(dst, key), s.value(krellmailAccountKey(src, key)));
    }
    s.remove(QStringLiteral("plugins/krellmail/account%1").arg(count));
    s.setValue(QStringLiteral("plugins/krellmail/account_count"), count - 1);
    rebuildKrellmailAccounts();
    emit settingsApplied();
}

void SettingsDialog::beginKrellmailOAuth(int index)
{
    if (index < 0 || index >= m_krellmailAccounts.size()) return;
    KrellmailAccountWidgets &row = m_krellmailAccounts[index];
    if (!m_krellmailOAuth) {
        row.status->setText(QStringLiteral("Krellmail OAuth service is not available"));
        return;
    }
    if (row.oauthClientId->text().trimmed().isEmpty() || row.user->text().trimmed().isEmpty()) {
        row.auth->setCurrentIndex(qMax(0, row.auth->findData(QStringLiteral("oauth"))));
        row.status->setText(QStringLiteral(
            "OAuth needs the full Gmail address and a Google desktop OAuth client ID."));
        return;
    }

    row.oauthCallbackUrl->clear();
    row.status->setText(QStringLiteral("Starting OAuth listener..."));
    m_krellmailOAuth->begin(index, row.user->text().trimmed(), row.oauthClientId->text().trimmed(),
                            row.oauthClientSecret->text().trimmed());
}

void SettingsDialog::finishKrellmailOAuthFromCallbackUrl(int index)
{
    if (index < 0 || index >= m_krellmailAccounts.size()) return;
    KrellmailAccountWidgets &row = m_krellmailAccounts[index];
    saveKrellmailAccount(index);
    if (!m_krellmailOAuth) {
        row.status->setText(QStringLiteral("Krellmail OAuth service is not available"));
        return;
    }
    m_krellmailOAuth->finishFromCallbackUrl(index, row.oauthCallbackUrl->text());
}

void SettingsDialog::setKrellmailOAuthStatus(int index, const QString &message)
{
    if (index < 0 || index >= m_krellmailAccounts.size()) return;
    m_krellmailAccounts[index].status->setText(message);
}

void SettingsDialog::markKrellmailOAuthAuthorized(int index)
{
    if (index < 0 || index >= m_krellmailAccounts.size()) return;
    KrellmailAccountWidgets &row = m_krellmailAccounts[index];
    row.auth->setCurrentIndex(qMax(0, row.auth->findData(QStringLiteral("oauth"))));
    row.status->setText(QStringLiteral("Gmail authorized"));
}

void SettingsDialog::saveToSettings()
{
    // No-op: live signals do per-control saves inline. Method kept for ABI.
}

void SettingsDialog::saveMonitorOrder()
{
    if (!m_orderList) return;
    QStringList ids;
    for (int i = 0; i < m_orderList->count(); ++i)
        ids << m_orderList->item(i)->data(Qt::UserRole).toString();
    QSettings().setValue(QStringLiteral("monitors/order"), ids.join(QLatin1Char(',')));
}

void SettingsDialog::populatePlugins()
{
    if (!m_pluginList) return;
    if (m_pluginList->count() > 0) return;

    QStringList found;
    for (const QString &dir : PluginLoader::searchPaths()) {
        QDir d(dir);
        if (!d.exists()) continue;
        const QStringList files = d.entryList(
            QStringList{QStringLiteral("*.so"),
                        QStringLiteral("*.dylib"),
                        QStringLiteral("*.dll")},
            QDir::Files);
        for (const QString &f : files)
            found << QDir(dir).filePath(f);
    }
    if (found.isEmpty()) {
        auto *item = new QListWidgetItem(QStringLiteral("(no plugins installed)"));
        item->setFlags(Qt::NoItemFlags);
        m_pluginList->addItem(item);
    } else {
        for (const QString &p : found) m_pluginList->addItem(p);
    }
}

bool SettingsDialog::hasPlugin(const QString &id) const
{
    const QString needle = QStringLiteral("*") + id + QStringLiteral("*");
    for (const QString &dir : PluginLoader::searchPaths()) {
        QDir d(dir);
        if (!d.exists()) continue;
        const QStringList files = d.entryList(
            QStringList{needle + QStringLiteral(".so"),
                        needle + QStringLiteral(".dylib"),
                        needle + QStringLiteral(".dll")},
            QDir::Files | QDir::Readable);
        if (!files.isEmpty()) return true;
    }
    return false;
}

bool SettingsDialog::hasKrellkamPlugin() const
{
    return hasPlugin(QStringLiteral("krellkam"));
}

bool SettingsDialog::hasKrelldaciousPlugin() const
{
    return hasPlugin(QStringLiteral("krelldacious"));
}

bool SettingsDialog::hasKrellweatherPlugin() const
{
    return hasPlugin(QStringLiteral("krellweather"));
}

bool SettingsDialog::hasKrellwirePlugin() const
{
    return hasPlugin(QStringLiteral("krellwire"));
}

bool SettingsDialog::hasKrellmailPlugin() const
{
    return hasPlugin(QStringLiteral("krellmail"));
}

bool SettingsDialog::hasKrellSpectrumPlugin() const
{
    return hasPlugin(QStringLiteral("krellspectrum"));
}

bool SettingsDialog::hasKrellmoonPlugin() const
{
    return hasPlugin(QStringLiteral("krellmoon"));
}

void SettingsDialog::onAccept()
{
    if (m_krellmailEnabled)
        emit settingsApplied();
    accept();
}

bool SettingsDialog::hasKrellstockPlugin() const
{
    return hasPlugin(QStringLiteral("krellstock"));
}

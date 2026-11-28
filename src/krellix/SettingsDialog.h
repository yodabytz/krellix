#pragma once

#include <QList>
#include <QDialog>
#include <QString>

class PluginLoader;
class KrellmailOAuthBroker;
class Theme;

class QCheckBox;
class QCloseEvent;
class QComboBox;
class QGroupBox;
class QLineEdit;
class QLabel;
class QListWidget;
class QDoubleSpinBox;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QVBoxLayout;

// Single-pane settings dialog covering the basic GKrellM-style toggles:
// theme picker, always-on-top, clock-at-top, monitor enable/disable,
// panel/krell/chart sizing, update interval, and a (read-only for now)
// list of discovered plugins.
//
// Theme switch and Always-on-top apply immediately; everything else is
// persisted but takes effect at the next launch (a hint label says so).
class SettingsDialog : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(Theme *theme, KrellmailOAuthBroker *krellmailOAuth, QWidget *parent = nullptr);
    ~SettingsDialog() override;
    void addPluginSettingsPage(const QString &name, QWidget *page);

signals:
    void themeNameChanged(const QString &name);
    void alwaysOnTopChanged(bool on);
    // Generic settings-changed notification — MainWindow listens to rebuild
    // the panel stack so changes apply live.
    void settingsApplied();
    void panelStackChanged();

private slots:
    void onAccept();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void applyThemePalette();
    void loadFromSettings();
    void saveToSettings();
    void populatePlugins();
    void saveMonitorOrder();
    bool hasPlugin(const QString &id) const;
    bool hasKrellkamPlugin() const;
    bool hasKrelldaciousPlugin() const;
    bool hasKrellweatherPlugin() const;
    bool hasKrellwirePlugin() const;
    bool hasKrellmailPlugin() const;
    bool hasKrellSpectrumPlugin() const;
    bool hasKrellmoonPlugin() const;
    bool hasKrellstockPlugin() const;
    int krellmailAccountCount() const;
    void rebuildKrellmailAccounts();
    void saveKrellmailAccount(int index);
    void addKrellmailAccount();
    void removeKrellmailAccount(int index);
    void beginKrellmailOAuth(int index);
    void finishKrellmailOAuthFromCallbackUrl(int index);
    void setKrellmailOAuthStatus(int index, const QString &message);
    void markKrellmailOAuthAuthorized(int index);

    struct KrellmailAccountWidgets {
        QGroupBox *group = nullptr;
        QComboBox *protocol = nullptr;
        QComboBox *auth = nullptr;
        QLineEdit *host = nullptr;
        QSpinBox *port = nullptr;
        QCheckBox *ssl = nullptr;
        QLineEdit *user = nullptr;
        QLineEdit *password = nullptr;
        QLineEdit *oauthClientId = nullptr;
        QLineEdit *oauthClientSecret = nullptr;
        QLineEdit *oauthCallbackUrl = nullptr;
        QPushButton *authorize = nullptr;
        QPushButton *oauthComplete = nullptr;
        QPushButton *remove = nullptr;
        QLabel *status = nullptr;
    };

    Theme *m_theme;

    QComboBox   *m_themeCombo    = nullptr;
    QCheckBox   *m_alwaysOnTop   = nullptr;
    QCheckBox   *m_stickyWindow  = nullptr;
    QCheckBox   *m_clockAtTop    = nullptr;
    QCheckBox   *m_militaryTime  = nullptr;
    QCheckBox   *m_showFqdn      = nullptr;
    QSpinBox    *m_panelWidth    = nullptr;
    QSpinBox    *m_krellHeight   = nullptr;
    QSpinBox    *m_chartHeight   = nullptr;
    QSpinBox    *m_updateMs      = nullptr;
    QSpinBox    *m_scrollSpeed   = nullptr;
    QCheckBox   *m_hostEnabled   = nullptr;
    QCheckBox   *m_cpuEnabled    = nullptr;
    QCheckBox   *m_memEnabled    = nullptr;
    QCheckBox   *m_procEnabled   = nullptr;
    QCheckBox   *m_clockEnabled  = nullptr;
    QCheckBox   *m_uptimeEnabled  = nullptr;
    QCheckBox   *m_netEnabled     = nullptr;
    QCheckBox   *m_netPortsEnabled = nullptr;
    QCheckBox   *m_diskEnabled    = nullptr;
    QCheckBox   *m_sensorsEnabled = nullptr;
    QPushButton *m_sensorsAdvanced = nullptr;
    QCheckBox   *m_batteryEnabled = nullptr;
    QComboBox   *m_diskMode = nullptr;
    QPushButton *m_cpuAdvanced = nullptr;
    QListWidget *m_pluginList    = nullptr;
    QStackedWidget *m_pluginStack = nullptr;
    QListWidget *m_orderList     = nullptr;
    QCheckBox   *m_krellkamEnabled = nullptr;
    QCheckBox   *m_krellkamAllowCommands = nullptr;
    QSpinBox    *m_krellkamUpdateMs = nullptr;
    QSpinBox    *m_krellkamFieldHeight = nullptr;
    QLineEdit   *m_krellkamYoutubeCookiesFile = nullptr;
    QComboBox   *m_krellkamYoutubeCookiesBrowser = nullptr;
    QLineEdit   *m_krellkamYoutubeExtractorArgs = nullptr;
    QLineEdit   *m_krellkamYoutubeExtraArgs = nullptr;
    QList<QLineEdit *> m_krellkamTitles;
    QList<QComboBox *> m_krellkamTypes;
    QList<QLineEdit *> m_krellkamSources;
    QPushButton *m_krellkamApply = nullptr;
    QCheckBox   *m_krelldaciousEnabled = nullptr;
    QCheckBox   *m_krellweatherEnabled = nullptr;
    QLineEdit   *m_krellweatherStation = nullptr;
    QComboBox   *m_krellweatherUnits = nullptr;
    QComboBox   *m_krellweatherIconMode = nullptr;
    QSpinBox    *m_krellweatherUpdateMs = nullptr;
    QCheckBox   *m_krellwireEnabled = nullptr;
    QSpinBox    *m_krellwireItems = nullptr;
    QSpinBox    *m_krellwireUpdateMs = nullptr;
    QSpinBox    *m_krellwireScrollPps = nullptr;
    QList<QLineEdit *> m_krellwireFeeds;
    QCheckBox   *m_krellmailEnabled = nullptr;
    QSpinBox    *m_krellmailUpdateMs = nullptr;
    QComboBox   *m_krellmailIconStyle = nullptr;
    QWidget     *m_krellmailAccountsContainer = nullptr;
    QVBoxLayout *m_krellmailAccountsLayout = nullptr;
    QPushButton *m_krellmailAddAccount = nullptr;
    QList<KrellmailAccountWidgets> m_krellmailAccounts;
    KrellmailOAuthBroker *m_krellmailOAuth = nullptr;
    QCheckBox   *m_krellspectrumEnabled = nullptr;
    QComboBox   *m_krellspectrumVisualMode = nullptr;
    QCheckBox   *m_krellmoonEnabled = nullptr;
    QCheckBox   *m_krellmoonSouthernHemisphere = nullptr;
    QComboBox   *m_krellspectrumBandCount = nullptr;
    QDoubleSpinBox *m_krellspectrumSensitivity = nullptr;
    QDoubleSpinBox *m_krellspectrumSmoothing = nullptr;
    QComboBox   *m_krellspectrumColorMode = nullptr;
    QComboBox   *m_krellspectrumBackend = nullptr;
    QLineEdit   *m_krellspectrumDevice = nullptr;
    QSpinBox    *m_krellspectrumFps = nullptr;
    QSpinBox    *m_krellspectrumHeight = nullptr;
    QCheckBox   *m_krellspectrumPeakHold = nullptr;
    QCheckBox   *m_krellspectrumStereoSplit = nullptr;
    QCheckBox   *m_krellpkgEnabled = nullptr;
    QCheckBox   *m_krellhealthEnabled = nullptr;
    QCheckBox   *m_krelltopEnabled = nullptr;
    QCheckBox   *m_krellwifiEnabled = nullptr;
    QCheckBox   *m_krellbluetoothEnabled = nullptr;
    QCheckBox   *m_krellstackEnabled = nullptr;
    QLineEdit   *m_krellstackHosts = nullptr;
    QList<QCheckBox *> m_krellpkgSystemChecks;
    QLineEdit   *m_krellpkgIncludePatterns = nullptr;
    QLineEdit   *m_krellpkgExcludePatterns = nullptr;
    QCheckBox   *m_krellstockTickerEnabled = nullptr;
    QCheckBox   *m_krellstockQuotesEnabled = nullptr;
    QSpinBox    *m_krellstockUpdateMs = nullptr;
    QList<QLineEdit *> m_krellstockSymbols;

    Q_DISABLE_COPY_MOVE(SettingsDialog)
};

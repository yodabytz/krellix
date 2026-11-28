#pragma once

#include "sdk/KrellixBackgroundPlugin.h"
#include "sdk/KrellixPlugin.h"

#include <QObject>

class KrellthemePlugin final : public QObject, public IKrellixPlugin, public IKrellixBackgroundPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID KrellixPlugin_iid)
    Q_INTERFACES(IKrellixPlugin IKrellixBackgroundPlugin)

public:
    QString pluginId() const override { return QStringLiteral("io.krellix.krelltheme"); }
    QString pluginName() const override { return QStringLiteral("KrellTheme"); }
    QString pluginVersion() const override { return QStringLiteral("0.1.0"); }
    QList<MonitorBase *> createMonitors(Theme *, QObject *) override { return {}; }

    KrellixBackgroundService *createService(KrellixThemeActions actions, QObject *parent) override;
};

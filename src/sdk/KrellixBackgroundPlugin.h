#pragma once

#include <QObject>
#include <QStringList>
#include <QtPlugin>
#include <functional>

class QWidget;

struct KrellixThemeActions
{
    std::function<QStringList()> available;
    std::function<QString()> current;
    std::function<bool(const QString &)> activate;
};

class KrellixBackgroundService : public QObject
{
public:
    using QObject::QObject;
    virtual QWidget *createSettingsPage(QWidget *parent) = 0;
};

// Optional second interface for an IKrellixPlugin. The host owns each service
// and destroys it on the GUI thread before destroying its theme.
class IKrellixBackgroundPlugin
{
public:
    virtual ~IKrellixBackgroundPlugin() = default;
    virtual QString pluginName() const = 0;
    virtual KrellixBackgroundService *createService(KrellixThemeActions actions, QObject *parent) = 0;
};

#define KrellixBackgroundPlugin_iid "io.krellix.IKrellixBackgroundPlugin/1.0"
Q_DECLARE_INTERFACE(IKrellixBackgroundPlugin, KrellixBackgroundPlugin_iid)

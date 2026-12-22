// The QML plugin of MFruit.Shell: the types registered from their headers,
// and the image provider for app icons, which needs the engine.
#include "iconprovider.h"

#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>

extern void qml_register_types_MFruit_Shell();
Q_GHS_KEEP_REFERENCE(qml_register_types_MFruit_Shell)

class MFruitShellPlugin : public QQmlEngineExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlEngineExtensionInterface_iid)

public:
    explicit MFruitShellPlugin(QObject *parent = nullptr)
        : QQmlEngineExtensionPlugin(parent)
    {
        volatile auto registration = &qml_register_types_MFruit_Shell;
        Q_UNUSED(registration)
    }

    void initializeEngine(QQmlEngine *engine, const char *) override
    {
        if (!engine->imageProvider(QStringLiteral("mfruiticon")))
            engine->addImageProvider(QStringLiteral("mfruiticon"), new IconProvider);
    }
};

#include "plugin.moc"

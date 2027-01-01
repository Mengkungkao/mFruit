// The QML plugin of MFruit.Shell: the types registered from their headers,
// and the image providers for app icons and notifications' pictures, which
// need the engine.
#include "iconprovider.h"
#include "notifications.h"
#include "typingrule.h"

#include <QGuiApplication>
#include <QQmlEngine>
#include <QQmlEngineExtensionPlugin>
#include <QQuickImageProvider>

// image://mfruitnotification/<id>/<serial>: the picture a notification
// carried as image-data. The serial changes with each new picture, so QML
// asks again.
class NotificationImageProvider : public QQuickImageProvider
{
public:
    NotificationImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Image)
    {
    }

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override
    {
        QImage image = Notifications::instance()->image(id.section(u'/', 0, 0).toUInt());
        if (!image.isNull() && requestedSize.isValid())
            image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (size)
            *size = image.size();
        return image;
    }
};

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
        // The shell runs until its session ends. Qt quits when the last
        // window closes, and with no screen the shell can have no window at
        // all (labwc closes a surface it has no output for): it must not
        // quit then, with a clean exit that systemd does not restart.
        QGuiApplication::setQuitOnLastWindowClosed(false);
        // Control Centre and the others take the keyboard, for Escape: only
        // a text field in them brings up the on-screen keyboard.
        TypingRule::install();
        if (!engine->imageProvider(QStringLiteral("mfruiticon")))
            engine->addImageProvider(QStringLiteral("mfruiticon"), new IconProvider);
        if (!engine->imageProvider(QStringLiteral("mfruitnotification")))
            engine->addImageProvider(QStringLiteral("mfruitnotification"), new NotificationImageProvider);
    }
};

#include "plugin.moc"

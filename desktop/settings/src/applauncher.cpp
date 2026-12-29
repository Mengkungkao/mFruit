#include "applauncher.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QVariantMap>

#undef signals
#include <gio/gio.h>

using namespace Qt::StringLiterals;

QString AppLauncher::appFor(const QString &type)
{
    GAppInfo *app = g_app_info_get_default_for_type(type.toUtf8().constData(), FALSE);
    if (!app)
        return {};
    const QString id = QString::fromUtf8(g_app_info_get_id(app));
    g_object_unref(app);
    return id;
}

void AppLauncher::launch(QObject *context, const QString &app, const QStringList &uris,
                         const std::function<void(const QString &)> &failed)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.mfruitos.Core1"_s, u"/org/mfruitos/Core1"_s,
                                                          u"org.mfruitos.Core1.Apps"_s, u"LaunchUris"_s);
    message << app << uris << QVariantMap();
    const QDBusConnection session = QDBusConnection::sessionBus();
    if (!session.isConnected()) {
        // A call would never be answered.
        qCWarning(lcSettings).noquote() << "could not open" << app << "-" << session.lastError().message();
        failed(session.lastError().message());
        return;
    }
    auto *watcher = new QDBusPendingCallWatcher(session.asyncCall(message), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, app, failed] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (!reply.isError()) {
            qCDebug(lcSettings).noquote() << "opened" << app;
            return;
        }
        qCWarning(lcSettings).noquote() << "could not open" << app << "-" << reply.error().message();
        failed(reply.error().type() == QDBusError::ServiceUnknown
                   ? u"mFruit OS's service that opens apps is not installed."_s : reply.error().message());
    });
}

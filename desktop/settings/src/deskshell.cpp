#include "deskshell.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

using namespace Qt::StringLiterals;

void DeskShell::resetDock()
{
    ask(u"ResetDock"_s);
}

void DeskShell::resetHome()
{
    ask(u"ResetHome"_s);
}

void DeskShell::ask(const QString &method)
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.mfruitos.Shell"_s, u"/org/mfruitos/Shell"_s,
                                                       u"org.mfruitos.Shell"_s, method);
    call.setAutoStartService(false);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, method] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcSettings).noquote() << "desktop: the shell did not do" << method << "-"
                                            << reply.error().message();
            Q_EMIT failed(tr("The desktop did not answer. Try again in a moment."));
            return;
        }
        Q_EMIT done();
    });
}

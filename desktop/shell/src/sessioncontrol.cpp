#include "sessioncontrol.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <cerrno>
#include <csignal>
#include <cstring>

using namespace Qt::StringLiterals;

namespace {
const QString service = u"org.freedesktop.login1"_s;
const QString path = u"/org/freedesktop/login1"_s;
const QString manager = u"org.freedesktop.login1.Manager"_s;

pid_t labwcPid()
{
    bool ok = false;
    const long pid = qEnvironmentVariable("LABWC_PID").toLong(&ok);
    return ok && pid > 1 ? pid_t(pid) : 0;
}
} // namespace

SessionControl::SessionControl(QObject *parent)
    : QObject(parent)
{
    ask(u"CanPowerOff"_s, &m_canPowerOff);
    ask(u"CanReboot"_s, &m_canReboot);
}

bool SessionControl::canLogOut() const
{
    return labwcPid() != 0;
}

bool SessionControl::signalCompositor(int signal)
{
    const pid_t pid = labwcPid();
    if (!pid) {
        qCWarning(lcControl) << "LABWC_PID is not set: the shell cannot reach labwc";
        return false;
    }
    if (::kill(pid, signal) != 0) {
        qCWarning(lcControl) << "cannot signal labwc, process" << pid << "-" << std::strerror(errno);
        return false;
    }
    qCDebug(lcControl).noquote() << "control centre: signal" << ::strsignal(signal) << "to labwc" << pid;
    return true;
}

// "yes", or "challenge" (polkit will ask), mean it can be done.
void SessionControl::ask(const QString &method, bool *answer)
{
    const QDBusMessage message = QDBusMessage::createMethodCall(service, path, manager, method);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, answer, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QString> reply = *watcher;
        const bool can = reply.isValid() && (reply.value() == u"yes"_s || reply.value() == u"challenge"_s);
        if (can != *answer) {
            *answer = can;
            Q_EMIT capabilitiesChanged();
        }
    });
}

void SessionControl::call(const QString &method)
{
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, manager, method);
    // Not interactive: an app that blocks this, such as one installing
    // updates, is not to be overruled with a password here.
    message << false;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, method] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcControl).noquote() << "logind refused" << method << "-" << reply.error().message();
            Q_EMIT failed(reply.error().message());
        }
    });
}

void SessionControl::logOut()
{
    qCDebug(lcControl) << "control centre: log out";
    if (!signalCompositor(SIGTERM))
        Q_EMIT failed(tr("The session cannot be ended from here."));
}

void SessionControl::reboot()
{
    qCDebug(lcControl) << "control centre: restart";
    call(u"Reboot"_s);
}

void SessionControl::powerOff()
{
    qCDebug(lcControl) << "control centre: shut down";
    call(u"PowerOff"_s);
}

void SessionControl::act(const QString &action)
{
    if (action == u"logOut")
        logOut();
    else if (action == u"restart")
        reboot();
    else if (action == u"shutDown")
        powerOff();
}

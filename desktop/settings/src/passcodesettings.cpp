#include "passcodesettings.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>

#include <limits>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
// Someone is typing a password.
constexpr int noLimit = std::numeric_limits<int>::max();

QDBusMessage method(const QString &name)
{
    return QDBusMessage::createMethodCall(u"org.mfruitos.System1"_s, u"/org/mfruitos/System1"_s,
                                          u"org.mfruitos.System1.Passcode"_s, name);
}

QString inWords(const QDBusMessage &error)
{
    const QString kind = error.errorName();
    if (kind == u"org.freedesktop.DBus.Error.AccessDenied"_s)
        return u"That was not your password."_s;
    if (kind == u"org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_s)
        return u"Nothing could ask for your password."_s;
    // Not installed, or one from before there were passcodes.
    if (kind == u"org.freedesktop.DBus.Error.ServiceUnknown"_s
        || kind == u"org.freedesktop.DBus.Error.UnknownMethod"_s
        || kind == u"org.freedesktop.DBus.Error.UnknownInterface"_s)
        return u"mFruit OS\u2019s system service is not installed, or is too old. Update the system, then try again."_s;
    return error.errorMessage();
}
} // namespace

QString PasscodeSettings::folder = u"/var/lib/mfruitos-passcode"_s;

PasscodeSettings::PasscodeSettings(QObject *parent)
    : QObject(parent)
{
    refresh();
}

void PasscodeSettings::refresh()
{
    const bool on = QFileInfo::exists(folder + u'/' + QString::number(getuid()));
    if (on == m_on)
        return;
    m_on = on;
    Q_EMIT changed();
}

void PasscodeSettings::authorize()
{
    call(method(u"Authorize"_s), [this] { Q_EMIT authorized(); });
}

void PasscodeSettings::set(const QString &passcode)
{
    call(method(u"Set"_s) << passcode, [] { qCDebug(lcSettings) << "passcode: set"; });
}

void PasscodeSettings::remove()
{
    call(method(u"Remove"_s), [] { qCDebug(lcSettings) << "passcode: removed"; });
}

void PasscodeSettings::call(QDBusMessage message, std::function<void()> then)
{
    if (m_busy)
        return;
    message.setInteractiveAuthorizationAllowed(true);
    setBusy(true);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, then] {
        watcher->deleteLater();
        refresh();
        setBusy(false);
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ReplyMessage) {
            then();
        } else if (reply.errorName() != u"org.mfruitos.System1.Error.Cancelled"_s) {
            qCWarning(lcSettings).noquote() << "passcode:" << reply.errorName() << reply.errorMessage();
            Q_EMIT failed(inWords(reply));
        }
    });
}

void PasscodeSettings::setBusy(bool busy)
{
    m_busy = busy;
    Q_EMIT changed();
}

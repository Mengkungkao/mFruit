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
const QString accessDenied = u"org.freedesktop.DBus.Error.AccessDenied"_s;

QDBusMessage method(const QString &name)
{
    return QDBusMessage::createMethodCall(u"org.mfruitos.System1"_s, u"/org/mfruitos/System1"_s,
                                          u"org.mfruitos.System1.Passcode"_s, name);
}

QString inWords(const QDBusMessage &error)
{
    const QString kind = error.errorName();
    if (kind == accessDenied)
        return u"That was not your password."_s;
    if (kind == u"org.freedesktop.DBus.Error.InteractiveAuthorizationRequired"_s)
        return u"Nothing could ask for your password."_s;
    // Not installed, or one from before there were passcodes, or from before
    // they were set with the password.
    if (kind == u"org.freedesktop.DBus.Error.ServiceUnknown"_s
        || kind == u"org.freedesktop.DBus.Error.InvalidArgs"_s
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
    const QString file = folder + u'/' + QString::number(getuid());
    const bool on = QFileInfo::exists(file);
    const bool usable = on && !QFileInfo::exists(file + u".password"_s);
    const bool opensSaved = on && QFileInfo::exists(file + u".keyring"_s);
    if (on == m_on && usable == m_usable && opensSaved == m_opensSaved)
        return;
    m_on = on;
    m_usable = usable;
    m_opensSaved = opensSaved;
    Q_EMIT changed();
}

void PasscodeSettings::check(const QString &passcode)
{
    call(method(u"Check"_s) << passcode, [this](const QDBusMessage &reply) {
        // Otherwise "wrong"; "wait", which the page sees for itself; or
        // "password", when it is not usable any more.
        if (reply.arguments().value(0).toString() == u"right"_s)
            Q_EMIT confirmed();
        else
            Q_EMIT rejected();
    });
}

void PasscodeSettings::confirm()
{
    call(method(u"Confirm"_s), [this](const QDBusMessage &) { Q_EMIT confirmed(); });
}

void PasscodeSettings::set(const QString &passcode, const QString &password)
{
    call(method(u"Set"_s) << passcode << password, [this](const QDBusMessage &) {
        qCDebug(lcSettings) << "passcode: set";
        Q_EMIT done();
    });
}

void PasscodeSettings::remove(const QString &password)
{
    call(method(u"Remove"_s) << password, [this](const QDBusMessage &) {
        qCDebug(lcSettings) << "passcode: removed";
        Q_EMIT done();
    });
}

void PasscodeSettings::call(QDBusMessage message, std::function<void(const QDBusMessage &)> then)
{
    if (m_busy)
        return;
    message.setInteractiveAuthorizationAllowed(true);
    // The password came with it: the sheet that has the field says so.
    const bool withPassword = message.member() == u"Set"_s || message.member() == u"Remove"_s;
    setBusy(true);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, noLimit), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, then, withPassword] {
        watcher->deleteLater();
        refresh();
        setBusy(false);
        const QDBusMessage reply = watcher->reply();
        if (reply.type() == QDBusMessage::ReplyMessage) {
            then(reply);
        } else if (withPassword && reply.errorName() == accessDenied) {
            Q_EMIT denied();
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

#include "passcode.h"

#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QFileInfo>

#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

// Long enough for D-Bus to start the service on a busy card.
constexpr int timeoutMs = 15000;

QString file(QLatin1StringView ending)
{
    return u"/var/lib/mfruitos-passcode/"_s + QString::number(getuid()) + ending;
}

QDBusMessage call(const QString &method, const Secret &secret)
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.mfruitos.System1"_s, u"/org/mfruitos/System1"_s,
                                                          u"org.mfruitos.System1.Passcode"_s, method);
    message << QString::fromUtf8(secret.bytes());
    return QDBusConnection::systemBus().call(message, QDBus::Block, timeoutMs);
}

} // namespace

bool passcodeUsable()
{
    return QFileInfo::exists(file(""_L1)) && !QFileInfo::exists(file(".password"_L1));
}

PasswordCheck::Answer askPasscode(const Secret &secret)
{
    const QDBusMessage reply = call(u"Check"_s, secret);
    if (reply.type() != QDBusMessage::ReplyMessage) {
        qCWarning(lcLock).noquote() << "lock: the passcode cannot be checked -" << reply.errorName();
        return PasswordCheck::Failed;
    }
    // "wait" too: the screen sees the wait for itself (TryWait).
    return reply.arguments().value(0).toString() == "right"_L1 ? PasswordCheck::Right : PasswordCheck::Wrong;
}

bool passwordWaits(const Secret &password)
{
    const QDBusMessage reply = call(u"Try"_s, password);
    if (reply.type() == QDBusMessage::ReplyMessage)
        return !reply.arguments().value(0, true).toBool();
    qCWarning(lcLock).noquote() << "lock: the password is not counted -" << reply.errorName();
    return false;
}

void renewPasscode(const Secret &password)
{
    if (!QFileInfo::exists(file(".tries"_L1)) && !QFileInfo::exists(file(".password"_L1))
        && !QFileInfo::exists(file(".password-tries"_L1)))
        return;
    const QDBusMessage reply = call(u"Renew"_s, password);
    if (reply.type() != QDBusMessage::ReplyMessage)
        qCWarning(lcLock).noquote() << "lock: the passcode cannot be renewed -" << reply.errorName();
}

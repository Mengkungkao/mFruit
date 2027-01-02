#include "keyringkey.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QFileInfo>

#include <strings.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
// It may still have to start, and a wrong password takes its time.
constexpr int timeout = 60 * 1000;
} // namespace

QString KeyringKey::folder = u"/var/lib/mfruitos-passcode"_s;

bool KeyringKey::has(const QString &ending) const
{
    return QFileInfo::exists(folder + u'/' + QString::number(getuid()) + ending);
}

bool KeyringKey::kept() const
{
    return has(u".keyring"_s);
}

bool KeyringKey::withPasscode() const
{
    return kept() && has({}) && !has(u".password"_s);
}

void KeyringKey::open(const QString &secret, QObject *context, std::function<void(Said, const QByteArray &)> then) const
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.mfruitos.System1"_s, u"/org/mfruitos/System1"_s,
                                                          u"org.mfruitos.System1.Passcode"_s, u"Open"_s);
    message << secret;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message, timeout), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, then] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage) {
            qCWarning(lcKeyring).noquote() << "keyring: mfruitos-system:" << reply.errorName() << reply.errorMessage();
            then(AsTyped, {});
            return;
        }
        const QString said = reply.arguments().value(0).toString();
        if (said == u"right"_s) {
            QByteArray key = reply.arguments().value(1).toString().toUtf8();
            then(Right, key);
            explicit_bzero(key.data(), size_t(key.size()));
        } else {
            then(said == u"wrong"_s      ? Wrong
                 : said == u"wait"_s     ? Waits
                 : said == u"password"_s ? NeedsPassword
                                         : AsTyped,
                 {});
        }
    });
}

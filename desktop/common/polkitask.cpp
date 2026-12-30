#include "polkitask.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QLoggingCategory>
#include <QMap>
#include <QVariantMap>
#include <limits>

using namespace Qt::StringLiterals;

Q_LOGGING_CATEGORY(lcPolkit, "mfruit.polkit", QtInfoMsg)

namespace {
const QString service = u"org.freedesktop.PolicyKit1"_s;
const QString path = u"/org/freedesktop/PolicyKit1/Authority"_s;
const QString interface = u"org.freedesktop.PolicyKit1.Authority"_s;
// It may ask for a password.
constexpr uint allowUserInteraction = 1;

struct Subject {
    QString kind;
    QVariantMap details;
};

QDBusArgument &operator<<(QDBusArgument &argument, const Subject &subject)
{
    argument.beginStructure();
    argument << subject.kind << subject.details;
    argument.endStructure();
    return argument;
}

const QDBusArgument &operator>>(const QDBusArgument &argument, Subject &subject)
{
    argument.beginStructure();
    argument >> subject.kind >> subject.details;
    argument.endStructure();
    return argument;
}

PolkitAsk::Answer answerOf(const QDBusMessage &reply)
{
    bool allowed = false;
    bool challenge = false;
    QMap<QString, QString> details;
    const QDBusArgument argument = reply.arguments().constFirst().value<QDBusArgument>();
    argument.beginStructure();
    argument >> allowed >> challenge >> details;
    argument.endStructure();
    if (allowed)
        return PolkitAsk::Answer::Allowed;
    return details.value(u"polkit.dismissed"_s).isEmpty() ? PolkitAsk::Answer::Denied : PolkitAsk::Answer::Cancelled;
}
} // namespace

Q_DECLARE_METATYPE(Subject)

void PolkitAsk::ask(QObject *context, const QString &action, const std::function<void(Answer)> &done)
{
    qDBusRegisterMetaType<Subject>();
    qDBusRegisterMetaType<QMap<QString, QString>>();
    const QDBusConnection bus = QDBusConnection::systemBus();
    QDBusMessage message = QDBusMessage::createMethodCall(service, path, interface, u"CheckAuthorization"_s);
    message << QVariant::fromValue(Subject{u"system-bus-name"_s, {{u"name"_s, bus.baseService()}}}) << action
            << QVariant::fromValue(QMap<QString, QString>()) << allowUserInteraction << QString();
    // No limit: someone may be typing a password.
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(message, std::numeric_limits<int>::max()), context);
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, context, [watcher, action, done] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.signature() != u"(bba{ss})"_s) {
            qCWarning(lcPolkit).noquote() << "cannot ask about" << action << "-" << reply.errorMessage();
            done(Answer::Allowed);
            return;
        }
        const Answer answer = answerOf(reply);
        qCDebug(lcPolkit).noquote() << action
                                    << (answer == Answer::Allowed     ? "allowed"
                                        : answer == Answer::Cancelled ? "cancelled"
                                                                      : "not allowed");
        done(answer);
    });
}

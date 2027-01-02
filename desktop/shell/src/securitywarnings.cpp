#include "securitywarnings.h"

#include "logging.h"
#include "notifications.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDateTime>
#include <QLocale>

using namespace Qt::StringLiterals;

namespace {

const QString service = u"org.mfruitos.Light1"_s;
const QString path = u"/org/mfruitos/Light1"_s;
const QString interface = u"org.mfruitos.Light1.Warnings"_s;

// A name somebody typed, short and on one line.
QString shortened(const QString &name)
{
    QString text = name.simplified();
    text.removeIf([](QChar c) { return !c.isPrint(); });
    return text.size() > 40 ? text.left(39) + u'…' : text;
}

} // namespace

SecurityWarnings *SecurityWarnings::create(QQmlEngine *, QJSEngine *)
{
    return new SecurityWarnings(QDBusConnection::systemBus(), Notifications::instance());
}

SecurityWarnings::SecurityWarnings(const QDBusConnection &bus, Notifications *notifications, QObject *parent)
    : QObject(parent)
    , m_bus(bus)
    , m_notifications(notifications)
{
    connect(notifications, &Notifications::notificationClosed, this, &SecurityWarnings::closed);
    auto *watcher = new QDBusServiceWatcher(service, m_bus, QDBusServiceWatcher::WatchForOwnerChange, this);
    connect(watcher, &QDBusServiceWatcher::serviceRegistered, this, &SecurityWarnings::look);
    connect(watcher, &QDBusServiceWatcher::serviceUnregistered, this, &SecurityWarnings::gone);
    m_bus.connect(service, path, interface, u"Changed"_s, this, SLOT(look()));
    look();
}

void SecurityWarnings::look()
{
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, u"GetWarnings"_s);
    call.setAutoStartService(false);
    connect(new QDBusPendingCallWatcher(m_bus.asyncCall(call), this), &QDBusPendingCallWatcher::finished, this,
            &SecurityWarnings::looked);
}

void SecurityWarnings::looked(QDBusPendingCallWatcher *watcher)
{
    watcher->deleteLater();
    const QDBusMessage reply = watcher->reply();
    if (reply.type() != QDBusMessage::ReplyMessage) {
        if (watcher->error().type() != QDBusError::ServiceUnknown)
            qCWarning(lcNotifications) << "warnings:" << reply.errorMessage();
        return;
    }
    if (reply.signature() != u"a(tsxss)") {
        qCWarning(lcNotifications) << "warnings: not what was expected:" << reply.signature();
        return;
    }
    QList<Warning> warnings;
    const QDBusArgument list = reply.arguments().constFirst().value<QDBusArgument>();
    list.beginArray();
    while (!list.atEnd()) {
        Warning one;
        list.beginStructure();
        list >> one.id >> one.kind >> one.when >> one.who >> one.from;
        list.endStructure();
        warnings << one;
    }
    list.endArray();

    // Those put away elsewhere go here too.
    const QHash<quint64, uint> shown = m_shown;
    for (auto it = shown.begin(); it != shown.end(); ++it) {
        if (std::none_of(warnings.cbegin(), warnings.cend(), [&it](const Warning &one) { return one.id == it.key(); })) {
            m_shown.remove(it.key());
            m_notifications->closeNotification(it.value());
        }
    }
    for (const Warning &one : std::as_const(warnings)) {
        if (m_shown.contains(one.id))
            continue;
        qCInfo(lcNotifications) << "warnings: number" << one.id << one.kind;
        m_shown.insert(one.id, m_notifications->notify(tr("Security"), 0, u"dialog-warning"_s, title(one), text(one), {},
                                                       {{u"urgency"_s, 2}}, 0));
    }
}

// Its numbers start again when it does: the notifications stay, as words.
void SecurityWarnings::gone()
{
    m_shown.clear();
}

void SecurityWarnings::closed(uint notification)
{
    const quint64 id = m_shown.key(notification, 0);
    if (id == 0)
        return;
    m_shown.remove(id);
    QDBusMessage call = QDBusMessage::createMethodCall(service, path, interface, u"Dismiss"_s);
    call.setAutoStartService(false);
    call << id;
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [watcher] {
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcNotifications) << "warnings: not put away:" << reply.error().message();
        watcher->deleteLater();
    });
}

QString SecurityWarnings::title(const Warning &warning)
{
    if (warning.kind == u"passwords")
        return tr("Many Wrong Passwords");
    if (warning.kind == u"newDevice")
        return tr("A New Device Logged In");
    return tr("Security Warning");
}

QString SecurityWarnings::text(const Warning &warning)
{
    const QString who = shortened(warning.who);
    const QString from = shortened(warning.from);
    const QString time = QLocale().toString(QDateTime::fromSecsSinceEpoch(warning.when), QLocale::ShortFormat);
    // All the arguments at once: a name with %1 in it stays a name.
    if (warning.kind == u"passwords") {
        const QString advice = tr("If this was not you, somebody may be trying to get in.");
        const QString what = from.isEmpty()
                ? (who.isEmpty() ? tr("Five wrong passwords or passcodes were typed at this computer, the last at %1.").arg(time)
                                 : tr("Five wrong passwords or passcodes were typed at this computer, the last for “%1” at %2.").arg(who, time))
                : tr("Five wrong passwords came over the network (SSH), the last for “%1” from %2 at %3.").arg(who, from, time);
        return what + u' ' + advice;
    }
    if (warning.kind == u"newDevice")
        return tr("“%1” logged in over the network (SSH) from %2 at %3. That device had not logged in here before. "
                  "If this was not you, change your password and turn SSH off in Settings.").arg(who, from, time);
    return tr("Something happened at %1 that may be somebody trying to get in.").arg(time);
}

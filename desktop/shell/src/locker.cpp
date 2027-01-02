#include "locker.h"

#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QPointer>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace {

void startLockScreen()
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                                       u"org.freedesktop.systemd1.Manager"_s, u"StartUnit"_s);
    call << u"mfruitos-lock.service"_s << u"replace"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call));
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [watcher] {
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcLock) << "lock: systemd does not start the lock screen:" << reply.error().message();
        watcher->deleteLater();
    });
}

// systemd has the unit's state at this path whether it is loaded or not.
void askLockScreen(std::function<void(bool)> answer)
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1/unit/mfruitos_2dlock_2eservice"_s,
        u"org.freedesktop.DBus.Properties"_s, u"Get"_s);
    call << u"org.freedesktop.systemd1.Unit"_s << u"ActiveState"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call));
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [watcher, answer] {
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        watcher->deleteLater();
        if (reply.isError()) {
            // Whoever does not know does not open anything.
            qCWarning(lcLock) << "lock: systemd does not say whether it is locked:" << reply.error().message();
            answer(true);
            return;
        }
        const QString state = reply.value().variant().toString();
        answer(state != u"inactive" && state != u"failed");
    });
}

} // namespace

Locker *Locker::create(QQmlEngine *, QJSEngine *)
{
    return new Locker(!QStandardPaths::findExecutable(u"mfruit-lock"_s).isEmpty(), startLockScreen, askLockScreen);
}

Locker::Locker(bool available, Start start, Ask ask, QObject *parent)
    : QObject(parent)
    , m_available(available)
    , m_start(std::move(start))
    , m_ask(std::move(ask))
{
    m_wait.setSingleShot(true);
    connect(&m_wait, &QTimer::timeout, this, [this] {
        // The password may have gone since: nobody is locked out.
        m_choices.refresh();
        if (m_choices.seconds() == LockChoices::never)
            return;
        qCDebug(lcLock) << "lock: the screen has been off for long enough";
        m_start();
    });
    connect(&m_choices, &LockChoices::changed, this, &Locker::follow);
}

void Locker::setScreenOff(bool off)
{
    if (off == m_screenOff)
        return;
    m_screenOff = off;
    // A password may have come since the last time.
    if (off)
        m_choices.refresh();
    follow();
    Q_EMIT screenOffChanged();
}

void Locker::follow()
{
    const int seconds = m_choices.seconds();
    if (!m_available || !m_screenOff || seconds == LockChoices::never) {
        m_wait.stop();
        return;
    }
    qCDebug(lcLock) << "lock: in" << seconds << "seconds";
    m_wait.start(seconds * 1000);
}

void Locker::now()
{
    qCDebug(lcLock) << "lock: asked for";
    if (m_available)
        m_start();
}

void Locker::look()
{
    if (!m_available) {
        Q_EMIT looked(false);
        return;
    }
    m_ask([self = QPointer(this)](bool locked) {
        if (!self)
            return;
        qCDebug(lcLock) << "lock: it is" << (locked ? "locked" : "not locked");
        Q_EMIT self->looked(locked);
    });
}

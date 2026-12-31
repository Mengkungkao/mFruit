#include "locker.h"

#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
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

} // namespace

Locker *Locker::create(QQmlEngine *, QJSEngine *)
{
    return new Locker(!QStandardPaths::findExecutable(u"mfruit-lock"_s).isEmpty(), startLockScreen);
}

Locker::Locker(bool available, Start start, QObject *parent)
    : QObject(parent)
    , m_available(available)
    , m_start(std::move(start))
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

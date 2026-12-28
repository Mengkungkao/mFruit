#include "screensound.h"
#include "hdmiports.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFuture>
#include <QPromise>
#include <QSocketNotifier>
#include <QThreadPool>

#include <libudev.h>

#include <memory>

using namespace Qt::StringLiterals;

namespace {

// Restarts that did not help, after which it stops trying.
constexpr int enough = 2;

// WirePlumber, if it runs, as a service of the person's.
void restartWirePlumber()
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                                       u"org.freedesktop.systemd1.Manager"_s, u"TryRestartUnit"_s);
    call << u"wireplumber.service"_s << u"replace"_s;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call));
    QObject::connect(watcher, &QDBusPendingCallWatcher::finished, watcher, [watcher] {
        const QDBusPendingReply<> reply = *watcher;
        if (reply.isError())
            qCWarning(lcSound) << "sound: systemd does not start WirePlumber again:" << reply.error().message();
        watcher->deleteLater();
    });
}

} // namespace

ScreenSound::ScreenSound(QObject *parent)
    : ScreenSound(hdmiPorts, restartWirePlumber, Waits{}, parent)
{
    watchScreens();
}

ScreenSound::ScreenSound(Look ports, Restart restart, const Waits &waits, QObject *parent)
    : QObject(parent)
    , m_look(std::move(ports))
    , m_restart(std::move(restart))
    , m_waits(waits)
{
    m_next.setSingleShot(true);
    m_later.setSingleShot(true);
    connect(&m_next, &QTimer::timeout, this, &ScreenSound::look);
    connect(&m_later, &QTimer::timeout, this, [this] {
        // Not when one is on its way.
        if (!m_next.isActive() && !m_looking)
            look();
    });
    m_next.start(m_waits.start);
}

ScreenSound::~ScreenSound()
{
    // It watches the monitor's socket: it goes first.
    delete m_notifier;
    if (m_monitor)
        udev_monitor_unref(m_monitor);
    if (m_udev)
        udev_unref(m_udev);
}

void ScreenSound::watchScreens()
{
    m_udev = udev_new();
    if (!m_udev)
        return;
    m_monitor = udev_monitor_new_from_netlink(m_udev, "udev");
    if (!m_monitor || udev_monitor_filter_add_match_subsystem_devtype(m_monitor, "drm", nullptr) < 0
        || udev_monitor_enable_receiving(m_monitor) < 0) {
        qCWarning(lcSound) << "sound: udev does not say when a screen comes or goes";
        return;
    }
    m_notifier = new QSocketNotifier(udev_monitor_get_fd(m_monitor), QSocketNotifier::Read, this);
    connect(m_notifier, &QSocketNotifier::activated, this, [this] {
        while (udev_device *device = udev_monitor_receive_device(m_monitor))
            udev_device_unref(device);
        screenChanged();
    });
}

ScreenSound::Verdict ScreenSound::judge(const Ports &ports)
{
    Verdict verdict = Verdict::Fine;
    for (const Port &port : ports) {
        if (!port.listed)
            verdict = Verdict::Wait;
        else if (!port.offered && port.playable)
            return Verdict::Missing;
    }
    return verdict;
}

bool ScreenSound::offers(const QStringList &profiles)
{
    for (const QString &profile : profiles) {
        if (profile != "off"_L1 && profile != "pro-audio"_L1)
            return true;
    }
    return false;
}

void ScreenSound::screenChanged()
{
    m_stale = m_looking;
    m_waited = 0;
    m_leftAlone = false;
    // After a restart its look comes first: too soon, it would seem not to
    // have helped.
    if (!m_restarted) {
        m_missing = false;
        m_next.start(m_waits.change);
    }
    m_later.start(m_waits.later);
}

void ScreenSound::look()
{
    if (m_looking) {
        m_again = true;
        return;
    }
    m_looking = true;
    m_stale = false;
    const auto promise = std::make_shared<QPromise<Ports>>();
    // With this as the context, nothing comes once this has gone.
    promise->future().then(this, [this](const Ports &ports) { seen(ports); });
    promise->start();
    QThreadPool::globalInstance()->start([promise, look = m_look] {
        promise->addResult(look());
        promise->finish();
    });
}

void ScreenSound::seen(const Ports &ports)
{
    m_looking = false;
    if (m_again) {
        // It was due meanwhile.
        m_again = false;
        look();
        return;
    }
    // Its successor is on its way.
    if (m_stale && m_next.isActive())
        return;
    const Verdict verdict = judge(ports);
    qCDebug(lcSound) << "sound:" << ports.size() << "HDMI ports," << verdict;
    switch (verdict) {
    case Verdict::Fine:
        if (m_restarted) {
            qCInfo(lcSound) << "sound: the screen's sound output is back";
            m_unhelpful = 0;
        }
        m_restarted = false;
        m_missing = false;
        m_waited = 0;
        return;
    case Verdict::Wait:
        if (m_waited++ < m_waits.retries)
            m_next.start(m_waits.retry);
        else
            m_restarted = false;
        return;
    case Verdict::Missing:
        break;
    }
    if (m_restarted) {
        qCWarning(lcSound) << "sound: starting WirePlumber again did not bring the screen's sound output back";
        m_restarted = false;
        m_leftAlone = true;
        ++m_unhelpful;
        return;
    }
    if (m_leftAlone || m_unhelpful >= enough)
        return;
    if (!m_missing) {
        m_missing = true;
        m_next.start(m_waits.confirm);
        return;
    }
    if (m_sinceRestart.isValid() && m_sinceRestart.elapsed() < m_waits.apart) {
        m_next.start(int(m_waits.apart - m_sinceRestart.elapsed()));
        return;
    }
    qCInfo(lcSound) << "sound: a screen on HDMI takes sound and has no output: starting WirePlumber again";
    m_missing = false;
    m_restarted = true;
    m_waited = 0;
    m_sinceRestart.start();
    m_restart();
    m_next.start(m_waits.after);
}

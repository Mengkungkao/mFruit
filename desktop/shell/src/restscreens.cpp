#include "restscreens.h"

#include "logging.h"

#include <QGuiApplication>
#include <QScreen>

using namespace Qt::StringLiterals;

namespace {

// How long after the last touch the button and the mouse are let go of.
constexpr uint quietAfter = 1000;

struct ::wl_seat *seat()
{
    const auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
    return wayland ? wayland->seat() : nullptr;
}

} // namespace

IdleNotifier::IdleNotifier()
    : QWaylandClientExtensionTemplate<IdleNotifier>(2)
{
    initialize();
}

IdleNotifier::~IdleNotifier()
{
    if (isActive())
        destroy();
}

struct ::ext_idle_notification_v1 *IdleNotifier::inputIdle(uint milliseconds, struct ::wl_seat *seat)
{
    if (ext_idle_notifier_v1_get_version(object()) >= EXT_IDLE_NOTIFIER_V1_GET_INPUT_IDLE_NOTIFICATION_SINCE_VERSION)
        return get_input_idle_notification(milliseconds, seat);
    return get_idle_notification(milliseconds, seat);
}

IdleNotification::IdleNotification(struct ::ext_idle_notification_v1 *object, QObject *parent)
    : QObject(parent)
    , QtWayland::ext_idle_notification_v1(object)
{
}

IdleNotification::~IdleNotification()
{
    destroy();
}

PowerManager::PowerManager()
    : QWaylandClientExtensionTemplate<PowerManager>(1)
{
    initialize();
}

PowerManager::~PowerManager()
{
    if (isActive())
        destroy();
}

ScreenPower::ScreenPower(struct ::zwlr_output_power_v1 *object, const QString &name, QObject *parent)
    : QObject(parent)
    , QtWayland::zwlr_output_power_v1(object)
    , m_name(name)
{
}

void ScreenPower::zwlr_output_power_v1_mode(uint32_t mode)
{
    qCDebug(lcRest).noquote() << "rest:" << m_name << (mode == mode_on ? "is on" : "is off");
}

ScreenPower::~ScreenPower()
{
    destroy();
}

// Here, for the tests have no compositor.
Rest *Rest::create(QQmlEngine *, QJSEngine *)
{
    return new Rest(new WaylandRestScreens);
}

WaylandRestScreens::WaylandRestScreens(QObject *parent)
    : RestScreens(parent)
    , m_notifier(new IdleNotifier)
    , m_manager(new PowerManager)
    , m_folder(qEnvironmentVariable("MFRUIT_SHELL_DRM", u"/sys/class/drm"_s))
{
    m_notifier->setParent(this);
    m_manager->setParent(this);
    qCDebug(lcRest) << "rest: idle notifier" << (m_notifier->isActive() ? "bound" : "not offered") << "output power"
                    << (m_manager->isActive() ? "bound" : "not offered");
    connect(m_notifier, &IdleNotifier::activeChanged, this, [this] {
        watch(m_watched);
        Q_EMIT changed();
    });
    connect(m_manager, &PowerManager::activeChanged, this, &RestScreens::changed);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &RestScreens::changed);
    // It is still among them as this is said.
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &RestScreens::changed, Qt::QueuedConnection);
}

QList<QScreen *> WaylandRestScreens::monitors() const
{
    QList<QScreen *> monitors;
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        if (screen->nativeInterface<QNativeInterface::QWaylandScreen>() && Rest::isMonitor(m_folder, screen->name()))
            monitors.append(screen);
    }
    return monitors;
}

bool WaylandRestScreens::canTurnOff() const
{
    return m_notifier->isActive() && m_manager->isActive() && seat() && !monitors().isEmpty();
}

void WaylandRestScreens::turn(bool on)
{
    qDeleteAll(m_powers);
    m_powers.clear();
    if (!m_manager->isActive())
        return;
    const QList<QScreen *> screens = monitors();
    for (QScreen *screen : screens) {
        struct ::wl_output *output = screen->nativeInterface<QNativeInterface::QWaylandScreen>()->output();
        auto *power = new ScreenPower(m_manager->get_output_power(output), screen->name(), this);
        m_powers.append(power);
        connect(power, &ScreenPower::failed, this, [this, name = screen->name(), on] {
            qCWarning(lcRest).noquote() << "rest:" << name << "does not turn" << (on ? "on" : "off");
            // Not from inside its own event: this deletes it.
            QMetaObject::invokeMethod(this, &RestScreens::failed, Qt::QueuedConnection);
        });
        power->set_mode(on ? ScreenPower::mode_on : ScreenPower::mode_off);
    }
}

void WaylandRestScreens::watch(int milliseconds)
{
    m_watched = milliseconds;
    delete m_watch;
    m_watch = nullptr;
    if (milliseconds <= 0 || !m_notifier->isActive() || !seat())
        return;
    m_watch = new IdleNotification(m_notifier->get_idle_notification(uint(milliseconds), seat()), this);
    connect(m_watch, &IdleNotification::idled, this, &RestScreens::idled);
    connect(m_watch, &IdleNotification::resumed, this, &RestScreens::resumed);
}

// Its own signal may ask for no more of it.
void WaylandRestScreens::listen(bool on)
{
    if (m_listen) {
        m_listen->disconnect(this);
        m_listen->deleteLater();
        m_listen = nullptr;
    }
    if (!on || !m_notifier->isActive() || !seat())
        return;
    m_listen = new IdleNotification(m_notifier->inputIdle(quietAfter, seat()), this);
    connect(m_listen, &IdleNotification::idled, this, &RestScreens::quiet);
    connect(m_listen, &IdleNotification::resumed, this, &RestScreens::input);
}

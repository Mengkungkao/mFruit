#include "sessionlock.h"

#include "logging.h"

#include <QGuiApplication>
#include <QScreen>
#include <QWindow>
#include <QtWaylandClient/private/qwaylandwindow_p.h>

#include <wayland-client.h>

using namespace Qt::StringLiterals;

namespace {

class LockIntegration : public QtWaylandClient::QWaylandShellIntegration
{
public:
    explicit LockIntegration(SessionLock *lock)
        : m_lock(lock)
    {
    }
    bool initialize(QtWaylandClient::QWaylandDisplay *) override { return true; }
    QtWaylandClient::QWaylandShellSurface *createShellSurface(QtWaylandClient::QWaylandWindow *window) override
    {
        return new LockSurface(m_lock, window);
    }

private:
    SessionLock *m_lock;
};

} // namespace

LockManager::LockManager()
    : QWaylandClientExtensionTemplate<LockManager>(1)
{
    initialize();
}

LockManager::~LockManager()
{
    if (isActive())
        destroy();
}

SessionLock::SessionLock(MakeWindow makeWindow, QObject *parent)
    : QObject(parent)
    , m_makeWindow(std::move(makeWindow))
    , m_integration(std::make_unique<LockIntegration>(this))
{
}

SessionLock::~SessionLock()
{
    qDeleteAll(m_windows);
}

bool SessionLock::lock()
{
    if (!m_manager.isActive())
        return false;
    init(m_manager.lock());
    connect(qGuiApp, &QGuiApplication::screenAdded, this, &SessionLock::cover);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, &SessionLock::uncover);
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens)
        cover(screen);
    return true;
}

void SessionLock::cover(QScreen *screen)
{
    // With no screen at all Qt makes a stand-in, which has no output.
    if (!isInitialized() || m_windows.contains(screen) || !screen->nativeInterface<QNativeInterface::QWaylandScreen>())
        return;
    QWindow *window = m_makeWindow(screen);
    if (!window)
        return;
    m_windows.insert(screen, window);
    window->setFlag(Qt::FramelessWindowHint);
    window->setScreen(screen);
    window->setGeometry(screen->geometry());
    window->create();
    auto *platform = dynamic_cast<QtWaylandClient::QWaylandWindow *>(window->handle());
    if (!platform) {
        qCWarning(lcLock) << "lock: no Wayland window for" << screen->name();
        return;
    }
    platform->setShellIntegration(m_integration.get());
    window->show();
    qCInfo(lcLock).noquote() << "lock: covers" << screen->name();
}

void SessionLock::uncover(QScreen *screen)
{
    // Its surface goes with it. Qt would move the window to another screen,
    // which has one.
    delete m_windows.take(screen);
}

bool SessionLock::unlock()
{
    if (!isInitialized() || !m_locked)
        return false;
    // The windows go after the lock: before it, the screens would be black for
    // a moment.
    unlock_and_destroy();
    m_locked = false;
    // Until the compositor has done it: ending before would leave it locked.
    if (const auto *wayland = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>())
        wl_display_roundtrip(wayland->display());
    qCInfo(lcLock) << "lock: unlocked";
    return true;
}

void SessionLock::ext_session_lock_v1_locked()
{
    m_locked = true;
    qCInfo(lcLock) << "lock: locked";
    Q_EMIT locked();
}

void SessionLock::ext_session_lock_v1_finished()
{
    qCWarning(lcLock) << "lock: the compositor" << (m_locked ? "ended the lock" : "does not give the lock");
    // Not from inside its own event.
    QMetaObject::invokeMethod(this, &SessionLock::finished, Qt::QueuedConnection);
}

LockSurface::LockSurface(SessionLock *lock, QtWaylandClient::QWaylandWindow *window)
    : QWaylandShellSurface(window)
    , m_lock(lock)
{
    // Qt commits the surface once more as it sets the window up, with no
    // picture, which the protocol takes for a fault from a lock surface. So it
    // becomes one right after that.
    QMetaObject::invokeMethod(this, &LockSurface::takeRole, Qt::QueuedConnection);
}

LockSurface::~LockSurface()
{
    if (isInitialized())
        destroy();
}

void LockSurface::takeRole()
{
    const QScreen *screen = window()->window()->screen();
    const auto *wayland = screen ? screen->nativeInterface<QNativeInterface::QWaylandScreen>() : nullptr;
    if (!wayland || !m_lock->isInitialized())
        return;
    init(m_lock->get_lock_surface(wlSurface(), wayland->output()));
}

void LockSurface::ext_session_lock_surface_v1_configure(uint32_t serial, uint32_t width, uint32_t height)
{
    // A picture has to have just this size. With none there is nothing to
    // show, and another size comes.
    if (width == 0 || height == 0)
        return;
    m_serial = serial;
    m_size = QSize(int(width), int(height));
    if (m_configured) {
        // Not while a picture of the old size is being drawn.
        applyConfigureWhenPossible();
        return;
    }
    m_configured = true;
    applyConfigure();
    window()->sendRecursiveExposeEvent();
}

void LockSurface::applyConfigure()
{
    resizeFromApplyConfigure(m_size);
    ack_configure(m_serial);
}

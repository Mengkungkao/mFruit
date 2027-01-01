// Locks the session through the compositor (ext-session-lock-v1): it shows
// nothing on any screen but this program's windows, one for each, and gives
// them all the keys and the mouse. Only unlock() ends that. Should the program
// end in any other way the compositor keeps the screens black and locked, and
// takes the lock of the next one that asks.
//
// Qt has no public way to give a window this role, so this uses the interface
// Qt's own shells are made with (QtWaylandClient's private headers).
#pragma once

#include "qwayland-ext-session-lock-v1.h"

#include <QHash>
#include <QObject>
#include <QtWaylandClient/QWaylandClientExtension>
#include <QtWaylandClient/private/qwaylandshellintegration_p.h>
#include <QtWaylandClient/private/qwaylandshellsurface_p.h>

#include <functional>
#include <memory>

class QScreen;
class QWindow;

class LockManager : public QWaylandClientExtensionTemplate<LockManager>, public QtWayland::ext_session_lock_manager_v1
{
    Q_OBJECT

public:
    LockManager();
    ~LockManager() override;
};

class SessionLock : public QObject, private QtWayland::ext_session_lock_v1
{
    Q_OBJECT

public:
    // Makes a window for the screen, not yet shown.
    using MakeWindow = std::function<QWindow *(QScreen *)>;

    explicit SessionLock(MakeWindow makeWindow, QObject *parent = nullptr);
    ~SessionLock() override;

    // Asks for the lock and puts a window on every screen, now and as they
    // come. False when the compositor has no such thing.
    bool lock();
    bool isLocked() const { return m_locked; }
    // The windows go, and the desktop is back once this returns. False when
    // there is no lock to end.
    bool unlock();

Q_SIGNALS:
    void locked();
    // The compositor refuses the lock, as when another program holds it, or
    // has ended it.
    void finished();

protected:
    void ext_session_lock_v1_locked() override;
    void ext_session_lock_v1_finished() override;

private:
    friend class LockSurface;

    void cover(QScreen *screen);
    void uncover(QScreen *screen);

    MakeWindow m_makeWindow;
    LockManager m_manager;
    std::unique_ptr<QtWaylandClient::QWaylandShellIntegration> m_integration;
    QHash<QScreen *, QWindow *> m_windows;
    bool m_locked = false;
};

// The role of one window: it covers a screen while the session is locked.
class LockSurface : public QtWaylandClient::QWaylandShellSurface, private QtWayland::ext_session_lock_surface_v1
{
    Q_OBJECT

public:
    LockSurface(SessionLock *lock, QtWaylandClient::QWaylandWindow *window);
    ~LockSurface() override;

    bool isExposed() const override { return m_configured; }
    void applyConfigure() override;

protected:
    void ext_session_lock_surface_v1_configure(uint32_t serial, uint32_t width, uint32_t height) override;

private:
    void takeRole();

    SessionLock *m_lock;
    QSize m_size;
    uint32_t m_serial = 0;
    bool m_configured = false;
};

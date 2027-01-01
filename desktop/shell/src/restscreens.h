// The compositor's side of Rest: ext-idle-notify says when nobody has touched
// anything for a while, and wlr-output-power-management turns the monitors
// off and on. A monitor that is off stays part of the desktop: no window
// moves.
#pragma once

#include "rest.h"

#include <QtWaylandClient/QWaylandClientExtension>

#include "qwayland-ext-idle-notify-v1.h"
#include "qwayland-wlr-output-power-management-unstable-v1.h"

class QScreen;

class IdleNotifier : public QWaylandClientExtensionTemplate<IdleNotifier>, public QtWayland::ext_idle_notifier_v1
{
    Q_OBJECT

public:
    IdleNotifier();
    ~IdleNotifier() override;

    // Which asks when nobody touches anything, whatever plays; before that
    // version, a video keeps it waiting.
    struct ::ext_idle_notification_v1 *inputIdle(uint milliseconds, struct ::wl_seat *seat);
};

class IdleNotification : public QObject, public QtWayland::ext_idle_notification_v1
{
    Q_OBJECT

public:
    explicit IdleNotification(struct ::ext_idle_notification_v1 *object, QObject *parent);
    ~IdleNotification() override;

Q_SIGNALS:
    void idled();
    void resumed();

protected:
    void ext_idle_notification_v1_idled() override { Q_EMIT idled(); }
    void ext_idle_notification_v1_resumed() override { Q_EMIT resumed(); }
};

class PowerManager : public QWaylandClientExtensionTemplate<PowerManager>,
                     public QtWayland::zwlr_output_power_manager_v1
{
    Q_OBJECT

public:
    PowerManager();
    ~PowerManager() override;
};

class ScreenPower : public QObject, public QtWayland::zwlr_output_power_v1
{
    Q_OBJECT

public:
    ScreenPower(struct ::zwlr_output_power_v1 *object, const QString &name, QObject *parent);
    ~ScreenPower() override;

Q_SIGNALS:
    void failed();

protected:
    // As the compositor has it now, and whenever it changes.
    void zwlr_output_power_v1_mode(uint32_t mode) override;
    void zwlr_output_power_v1_failed() override { Q_EMIT failed(); }

private:
    QString m_name;
};

class WaylandRestScreens : public RestScreens
{
    Q_OBJECT

public:
    explicit WaylandRestScreens(QObject *parent = nullptr);

    bool canTurnOff() const override;
    void turn(bool on) override;
    void watch(int milliseconds) override;
    void listen(bool on) override;

private:
    QList<QScreen *> monitors() const;

    IdleNotifier *m_notifier;
    PowerManager *m_manager;
    QString m_folder;
    // One for each monitor while they are turned off.
    QList<ScreenPower *> m_powers;
    IdleNotification *m_watch = nullptr;
    IdleNotification *m_listen = nullptr;
    int m_watched = 0;
};

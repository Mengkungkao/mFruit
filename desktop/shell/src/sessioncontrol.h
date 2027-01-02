// Log out, restart and shut down, for Control Centre. Logging out ends
// labwc, as its own Exit does: the session ends with it and greetd shows the
// login screen. Restart and Shut Down go through systemd-logind on the
// system bus, which asks polkit; it lets the active local session do it, and
// the shell itself has no privileges.
//
// canPowerOff and canReboot are asked once, when it is made; nothing polls.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class SessionControl : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(bool canPowerOff READ canPowerOff NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canReboot READ canReboot NOTIFY capabilitiesChanged)
    // The shell runs in a labwc session ($LABWC_PID is set).
    Q_PROPERTY(bool canLogOut READ canLogOut CONSTANT)

public:
    explicit SessionControl(QObject *parent = nullptr);

    bool canPowerOff() const { return m_canPowerOff; }
    bool canReboot() const { return m_canReboot; }
    bool canLogOut() const;

    Q_INVOKABLE void logOut();
    Q_INVOKABLE void reboot();
    Q_INVOKABLE void powerOff();
    // By the name PowerQuestion.qml has for it: "logOut", "restart", "shutDown".
    Q_INVOKABLE void act(const QString &action);

    // Sends labwc a signal: SIGTERM ends it (labwc --exit), SIGHUP makes it
    // read its settings again (labwc --reconfigure). False if $LABWC_PID is
    // not set or not a process of this person's.
    static bool signalCompositor(int signal);

Q_SIGNALS:
    void capabilitiesChanged();
    void failed(const QString &why);

private:
    void ask(const QString &method, bool *answer);
    void call(const QString &method);

    bool m_canPowerOff = false;
    bool m_canReboot = false;
};

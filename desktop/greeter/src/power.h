// Power: shut down or restart from the login screen, through systemd-logind
// on the system bus. logind asks polkit, which lets the active local session
// do it; the greeter itself has no privileges.
//
//     Button { visible: power.canPowerOff; onClicked: power.powerOff() }
//
// canPowerOff and canReboot are asked once, when it is made; nothing polls.
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class Power : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool canPowerOff READ canPowerOff NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canReboot READ canReboot NOTIFY capabilitiesChanged)

public:
    explicit Power(QObject *parent = nullptr);

    bool canPowerOff() const { return m_canPowerOff; }
    bool canReboot() const { return m_canReboot; }

    Q_INVOKABLE void powerOff();
    Q_INVOKABLE void reboot();

Q_SIGNALS:
    void capabilitiesChanged();
    void failed(const QString &why);

private:
    void ask(const QString &method, bool *answer);
    void call(const QString &method);

    bool m_canPowerOff = false;
    bool m_canReboot = false;
};

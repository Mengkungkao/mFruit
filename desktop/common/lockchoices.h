// When the desktop asks for the password after the screen has turned off, as
// the person chose it on Settings' Lock Screen page, in GNOME's settings
// (GSettings, kept by dconf):
//
//   org.gnome.desktop.screensaver  lock-enabled  whether it asks at all
//                                  lock-delay    how long after, in seconds
//
//     LockChoices { id: lock }
//     ... lock.seconds
//
// Settings writes it, and the shell follows it (Locker). Until the person has
// chosen, it does not ask someone who logs in automatically. A change made by
// anyone, `gsettings set` too, is announced: nothing is polled.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <functional>

class LockChoices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // GNOME's settings are installed (gsettings-desktop-schemas).
    Q_PROPERTY(bool available READ available CONSTANT)
    // The person has a password. Without one they could not unlock, so they
    // are never locked out.
    Q_PROPERTY(bool hasPassword READ hasPassword NOTIFY changed)
    // How long after the screen turned off; -1 is never.
    Q_PROPERTY(int seconds READ seconds WRITE setSeconds NOTIFY changed)

public:
    static constexpr int never = -1;

    explicit LockChoices(QObject *parent = nullptr);
    ~LockChoices() override;

    bool available() const { return m_screensaver != nullptr; }
    bool hasPassword() const { return m_hasPassword; }
    int seconds() const;
    void setSeconds(int seconds);

    // Looks again whether there is a password.
    Q_INVOKABLE void refresh();

    // Whether the login screen logs this person in by itself: raspi-config's
    // drop-in for the text login, which it reads (desktop/greeter).
    static bool logsInAutomatically(const QByteArray &dropIn, const QString &name);

    // The tests have their own.
    static std::function<bool()> askPassword;
    static std::function<bool()> askAutomatic;

Q_SIGNALS:
    void changed();

private:
    // GSettings, as an opaque pointer: GLib's headers stay out of this one.
    void *m_screensaver = nullptr;
    bool m_hasPassword = false;
};

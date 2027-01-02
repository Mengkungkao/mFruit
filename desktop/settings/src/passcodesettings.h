// The person's passcode: six digits that open the login screen and the lock
// screen in place of their password. mfruitos-system keeps it
// (org.mfruitos.System1.Passcode), and asks for their password before it is
// set, changed or removed: nobody who only finds the desktop open can.
//
//     PasscodeSettings { id: passcode; onAuthorized: sheet.show() }
//     ... passcode.authorize(), then passcode.set("123456")
//
// The Lock Screen page shows itself only to them: check("123456") and
// confirm(), which asks for their password, end with confirmed() or rejected().
//
// When the person puts the password prompt away, nothing is said.
#pragma once

#include <QDBusMessage>
#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <functional>

class PasscodeSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // They have one.
    Q_PROPERTY(bool on READ on NOTIFY changed)
    // And it was not wrong too often.
    Q_PROPERTY(bool usable READ usable NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Where its waits are (TryWait).
    Q_PROPERTY(QString files READ files CONSTANT)

public:
    explicit PasscodeSettings(QObject *parent = nullptr);

    bool on() const { return m_on; }
    bool usable() const { return m_usable; }
    bool busy() const { return m_busy; }
    QString files() const { return folder; }

    // Looks again whether they have one.
    Q_INVOKABLE void refresh();
    // Asks for their password; authorized() when it was right, or was given
    // a moment ago.
    Q_INVOKABLE void authorize();
    // Whether it is theirs: a wrong one counts as at the lock screen.
    Q_INVOKABLE void check(const QString &passcode);
    // Asks for their password, each time.
    Q_INVOKABLE void confirm();
    Q_INVOKABLE void set(const QString &passcode);
    Q_INVOKABLE void remove();

    // Where mfruitos-system keeps them; the tests have their own.
    static QString folder;

Q_SIGNALS:
    void changed();
    void authorized();
    void confirmed();
    void rejected();
    void failed(const QString &message);

private:
    void call(QDBusMessage message, std::function<void(const QDBusMessage &)> then);
    void setBusy(bool busy);

    bool m_on = false;
    bool m_usable = false;
    bool m_busy = false;
};

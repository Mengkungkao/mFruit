// BlueZ's pairing agent (org.bluez.Agent1): BlueZ asks it what pairing a
// device needs the person for. Bluetooth registers it with BlueZ only while
// it pairs a device, and it answers only BlueZ, and only about that device;
// anything else is refused.
//
// A question stays open until answer(), refuse() or BlueZ's own Cancel.
#pragma once

#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QObject>
#include <QString>

class BluetoothAgent : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")

public:
    static const QString path;
    // It can show a code, compare one and have one typed.
    static const QString capability;

    explicit BluetoothAgent(QObject *parent = nullptr);

    // BlueZ's unique name on the bus.
    void setBluez(const QString &owner) { m_bluez = owner; }
    // The device being paired; empty for none.
    void setDevice(const QString &device);

    // Answers the open question: the codes are the same, or the PIN.
    void answer();
    void answer(const QString &pin);
    // Turns the open question down.
    void refuse();

public Q_SLOTS:
    // org.bluez.Agent1, called by BlueZ.
    Q_SCRIPTABLE void Release();
    Q_SCRIPTABLE QString RequestPinCode(const QDBusObjectPath &device);
    Q_SCRIPTABLE void DisplayPinCode(const QDBusObjectPath &device, const QString &pincode);
    Q_SCRIPTABLE uint RequestPasskey(const QDBusObjectPath &device);
    Q_SCRIPTABLE void DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered);
    Q_SCRIPTABLE void RequestConfirmation(const QDBusObjectPath &device, uint passkey);
    Q_SCRIPTABLE void RequestAuthorization(const QDBusObjectPath &device);
    Q_SCRIPTABLE void AuthorizeService(const QDBusObjectPath &device, const QString &uuid);
    Q_SCRIPTABLE void Cancel();

Q_SIGNALS:
    // Show the code, to type on the device; typed keys of it have been.
    void codeShown(const QString &code, int typed);
    // Is this the code the device shows? answer() or refuse().
    void codeToCompare(const QString &code);
    // Type the device's PIN, or the number it shows: answer(pin) or refuse().
    void pinNeeded(bool number);
    // BlueZ no longer needs an answer.
    void questionOver();

private:
    enum class Question { None, Compare, Pin, Number };

    bool allowed(const QDBusObjectPath &device);
    void ask(Question question);

    QString m_bluez;
    QString m_device;
    Question m_question = Question::None;
    QDBusMessage m_asked;
};

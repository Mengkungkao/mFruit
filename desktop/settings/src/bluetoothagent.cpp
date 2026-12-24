#include "bluetoothagent.h"
#include "bluetoothlogic.h"
#include "logging.h"

#include <QDBusConnection>

using namespace Qt::StringLiterals;

const QString BluetoothAgent::path = u"/org/mfruitos/Settings/BluetoothAgent"_s;
const QString BluetoothAgent::capability = u"KeyboardDisplay"_s;

namespace {
const QString rejected = u"org.bluez.Error.Rejected"_s;
}

BluetoothAgent::BluetoothAgent(QObject *parent)
    : QObject(parent)
{
}

void BluetoothAgent::setDevice(const QString &device)
{
    refuse();
    m_device = device;
}

void BluetoothAgent::answer()
{
    if (m_question != Question::Compare)
        return;
    m_question = Question::None;
    QDBusConnection::systemBus().send(m_asked.createReply());
}

void BluetoothAgent::answer(const QString &pin)
{
    if (m_question != Question::Pin && m_question != Question::Number)
        return;
    const QVariant value = m_question == Question::Pin ? QVariant(pin) : QVariant(pin.toUInt());
    m_question = Question::None;
    QDBusConnection::systemBus().send(m_asked.createReply(value));
}

void BluetoothAgent::refuse()
{
    if (m_question == Question::None)
        return;
    m_question = Question::None;
    QDBusConnection::systemBus().send(m_asked.createErrorReply(rejected, u"Turned down"_s));
}

bool BluetoothAgent::allowed(const QDBusObjectPath &device)
{
    if (calledFromDBus() && message().service() == m_bluez && !m_device.isEmpty() && device.path() == m_device)
        return true;
    // Another program's device, or not BlueZ at all.
    qCWarning(lcSettings).noquote() << "bluetooth: refused" << message().member() << "from" << message().service();
    sendErrorReply(rejected, u"Not pairing this device"_s);
    return false;
}

void BluetoothAgent::ask(Question question)
{
    refuse();
    setDelayedReply(true);
    m_question = question;
    m_asked = message();
}

void BluetoothAgent::Release()
{
    // BlueZ no longer uses the agent; it says so when it stops.
}

QString BluetoothAgent::RequestPinCode(const QDBusObjectPath &device)
{
    if (allowed(device)) {
        ask(Question::Pin);
        Q_EMIT pinNeeded(false);
    }
    return {};
}

void BluetoothAgent::DisplayPinCode(const QDBusObjectPath &device, const QString &pincode)
{
    if (allowed(device))
        Q_EMIT codeShown(pincode, 0);
}

uint BluetoothAgent::RequestPasskey(const QDBusObjectPath &device)
{
    if (allowed(device)) {
        ask(Question::Number);
        Q_EMIT pinNeeded(true);
    }
    return 0;
}

void BluetoothAgent::DisplayPasskey(const QDBusObjectPath &device, uint passkey, ushort entered)
{
    if (allowed(device))
        Q_EMIT codeShown(BluetoothLogic::code(passkey), entered);
}

void BluetoothAgent::RequestConfirmation(const QDBusObjectPath &device, uint passkey)
{
    if (allowed(device)) {
        ask(Question::Compare);
        Q_EMIT codeToCompare(BluetoothLogic::code(passkey));
    }
}

void BluetoothAgent::RequestAuthorization(const QDBusObjectPath &device)
{
    // Tapping the device to pair it was the person's leave.
    allowed(device);
}

void BluetoothAgent::AuthorizeService(const QDBusObjectPath &device, const QString &)
{
    allowed(device);
}

void BluetoothAgent::Cancel()
{
    if (!calledFromDBus() || message().service() != m_bluez)
        return;
    m_question = Question::None;
    Q_EMIT questionOver();
}

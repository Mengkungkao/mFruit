#include "board.h"
#include "logging.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

using Header = QList<QVariantMap>;
using Interfaces = QMap<QString, QVariantMap>;

namespace {

QDBusPendingCall call(const QString &method)
{
    return QDBusConnection::sessionBus().asyncCall(
        QDBusMessage::createMethodCall(u"org.mfruitos.Hardware1"_s, u"/org/mfruitos/Hardware1"_s,
                                       u"org.mfruitos.Hardware1.Board"_s, method));
}

} // namespace

Board::Board(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<Header>();
    qDBusRegisterMetaType<Interfaces>();
}

void Board::ask()
{
    if (m_asking)
        return;
    m_asking = true;
    auto *header = new QDBusPendingCallWatcher(call(u"GetHeader"_s), this);
    connect(header, &QDBusPendingCallWatcher::finished, this, [this, header] {
        header->deleteLater();
        const QDBusPendingReply<Header> reply = *header;
        if (reply.isError()) {
            qCWarning(lcGpio).noquote() << "mfruitos-hardware:" << reply.error().message();
            m_problem = reply.error().message();
            m_asking = false;
            Q_EMIT answered();
            return;
        }
        m_problem.clear();
        m_header.clear();
        for (const QVariantMap &pin : reply.value()) {
            m_header.append({.number = pin.value(u"pin"_s).toInt(),
                             .name = pin.value(u"name"_s).toString(),
                             .gpio = pin.value(u"gpio"_s, -1).toInt(),
                             .functions = pin.value(u"functions"_s).toStringList()});
        }

        auto *interfaces = new QDBusPendingCallWatcher(call(u"GetInterfaces"_s), this);
        connect(interfaces, &QDBusPendingCallWatcher::finished, this, [this, interfaces] {
            interfaces->deleteLater();
            const QDBusPendingReply<Interfaces> reply = *interfaces;
            m_i2cBus = -1;
            if (reply.isError())
                qCWarning(lcGpio).noquote() << "mfruitos-hardware:" << reply.error().message();
            // Its device node says the bus's number: "/dev/i2c-1".
            static const QRegularExpression node(u"i2c-(\\d+)$"_s);
            const QVariantMap i2c = reply.isError() ? QVariantMap() : reply.value().value(u"i2c"_s);
            for (const QString &device : i2c.value(u"devices"_s).toStringList()) {
                if (const auto match = node.match(device); match.hasMatch() && m_i2cBus < 0)
                    m_i2cBus = match.captured(1).toInt();
            }
            m_asking = false;
            Q_EMIT answered();
        });
    });
}

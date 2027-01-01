// For the tests: a stand-in for polkit on the tests' system bus, in this
// process. It says what a test wants, and keeps what it was asked.
#pragma once

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusVirtualObject>
#include <QMap>
#include <QStringList>

#include <utility>

struct MockPolkitResult
{
    bool allowed = false;
    bool challenge = false;
    QMap<QString, QString> details;
};
Q_DECLARE_METATYPE(MockPolkitResult)

inline QDBusArgument &operator<<(QDBusArgument &argument, const MockPolkitResult &result)
{
    argument.beginStructure();
    argument << result.allowed << result.challenge << result.details;
    argument.endStructure();
    return argument;
}

inline const QDBusArgument &operator>>(const QDBusArgument &argument, MockPolkitResult &result)
{
    argument.beginStructure();
    argument >> result.allowed >> result.challenge >> result.details;
    argument.endStructure();
    return argument;
}

class MockPolkit : public QDBusVirtualObject
{
    Q_OBJECT

public:
    enum Answer { Yes, No, Cancelled };

    explicit MockPolkit(QObject *parent = nullptr)
        : QDBusVirtualObject(parent)
        , m_bus(QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SYSTEM_BUS_ADDRESS"),
                                              QStringLiteral("mockpolkit")))
    {
        qDBusRegisterMetaType<QMap<QString, QString>>();
        qDBusRegisterMetaType<MockPolkitResult>();
    }

    bool start()
    {
        return m_bus.registerVirtualObject(QStringLiteral("/org/freedesktop/PolicyKit1/Authority"), this)
               && m_bus.registerService(QStringLiteral("org.freedesktop.PolicyKit1"));
    }
    void stop()
    {
        m_bus.unregisterService(QStringLiteral("org.freedesktop.PolicyKit1"));
        m_bus.unregisterObject(QStringLiteral("/org/freedesktop/PolicyKit1/Authority"));
    }

    // Yes, and nothing asked, from now on.
    void reset()
    {
        m_answer = Yes;
        m_asked.clear();
        release();
    }
    void says(Answer answer) { m_answer = answer; }
    // Someone is typing a password, until release().
    void hold() { m_holds = true; }
    void release()
    {
        m_holds = false;
        for (const QDBusMessage &question : std::exchange(m_held, {}))
            answer(question);
    }
    // The actions, in order, with " may ask" where a password may be asked for.
    QStringList asked() const { return m_asked; }

    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override
    {
        if (message.member() != QLatin1StringView("CheckAuthorization"))
            return false;
        const QVariantList arguments = message.arguments();
        m_asked << arguments.value(1).toString()
                       + (arguments.value(3).toUInt() == 1 ? QStringLiteral(" may ask") : QString());
        if (m_holds)
            m_held << message;
        else
            answer(message);
        return true;
    }

private:
    void answer(const QDBusMessage &question)
    {
        MockPolkitResult result;
        result.allowed = m_answer == Yes;
        if (m_answer == Cancelled)
            result.details.insert(QStringLiteral("polkit.dismissed"), QStringLiteral("true"));
        m_bus.send(question.createReply(QVariant::fromValue(result)));
    }

    QDBusConnection m_bus;
    Answer m_answer = Yes;
    QStringList m_asked;
    bool m_holds = false;
    QList<QDBusMessage> m_held;
};

// For the tests: stand-ins for what GPIO & Sensors talks to. MockHelper is
// the helper that drives the pins, and MockBoard and MockCore play
// mfruitos-hardware and mfruitos-core on a session bus of the tests' own.
#pragma once

#include "helper.h"

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMetaType>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStringList>
#include <QVariantMap>

using Header = QList<QVariantMap>;
using Interfaces = QMap<QString, QVariantMap>;
Q_DECLARE_METATYPE(Header)
Q_DECLARE_METATYPE(Interfaces)

// Notes what it is told, in short, and says what a test has it say.
class MockHelper : public Helper
{
    Q_OBJECT

public:
    using Helper::Helper;

    // Answers as the helper does when all goes well.
    Q_INVOKABLE void setObedient(bool obedient) { m_obedient = obedient; }
    Q_INVOKABLE int starts() const { return m_starts; }

    // "output 17 true", in the order of the names; forgets them.
    Q_INVOKABLE QStringList told()
    {
        const QStringList told = m_told;
        m_told.clear();
        return told;
    }
    Q_INVOKABLE void say(const QString &json)
    {
        QJsonParseError error;
        const QJsonObject event = QJsonDocument::fromJson(json.toUtf8(), &error).object();
        if (event.isEmpty())
            qFatal("no event: %s in %s", qPrintable(error.errorString()), qPrintable(json));
        Q_EMIT said(event);
    }
    Q_INVOKABLE void crash() { Q_EMIT ended(QStringLiteral("it crashed")); }

    void start() override
    {
        ++m_starts;
        if (m_obedient)
            QMetaObject::invokeMethod(this, [this] { say(QStringLiteral(R"({"event":"ready"})")); },
                                      Qt::QueuedConnection);
    }
    void tell(const QJsonObject &line) override
    {
        QStringList words{line.value(u"do").toString()};
        for (auto it = line.begin(); it != line.end(); ++it) {
            if (it.key() != u"do")
                words << QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("x"), it.value()}})
                                               .toJson(QJsonDocument::Compact)).chopped(1).sliced(5);
        }
        m_told << words.join(u' ');
        if (m_obedient)
            QMetaObject::invokeMethod(this, [this, line] { obey(line); }, Qt::QueuedConnection);
    }

private:
    void obey(QJsonObject line)
    {
        const QString what = line.take(u"do").toString();
        if (what == u"release") {
            line.insert(u"event", QStringLiteral("released"));
        } else if (what == u"output" || what == u"blink" || what == u"pwm" || what == u"input") {
            line.insert(u"event", QStringLiteral("pin"));
            line.insert(u"as", what);
            line.insert(u"file", QStringLiteral("%1_gpio%2.py").arg(what).arg(line.value(u"gpio").toInt()));
            line.insert(u"program", QStringLiteral("# %1 on GPIO%2\n").arg(what).arg(line.value(u"gpio").toInt()));
        } else {
            return;
        }
        Q_EMIT said(line);
    }

    QStringList m_told;
    int m_starts = 0;
    bool m_obedient = true;
};

// A board with a header of twelve pins: enough for every kind of pin.
class MockBoard : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Hardware1.Board")

public:
    using QObject::QObject;

    bool start()
    {
        qDBusRegisterMetaType<Header>();
        qDBusRegisterMetaType<Interfaces>();
        reset();
        QDBusConnection bus = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"),
                                                            QStringLiteral("mockboard"));
        return bus.registerObject(QStringLiteral("/org/mfruitos/Hardware1"), this,
                                  QDBusConnection::ExportScriptableSlots)
               && bus.registerService(QStringLiteral("org.mfruitos.Hardware1"));
    }

    Q_INVOKABLE void reset()
    {
        m_known = true;
        m_i2c = QStringLiteral("/dev/i2c-1");
    }
    Q_INVOKABLE void setKnown(bool known) { m_known = known; }
    // Its device node; "" for off.
    Q_INVOKABLE void setI2c(const QString &device) { m_i2c = device; }

public Q_SLOTS:
    Q_SCRIPTABLE Header GetHeader() const
    {
        if (!m_known)
            return {};
        return {pin(1, "3V3"), pin(2, "5V"), pin(3, "GPIO2", 2, {QStringLiteral("SDA")}), pin(4, "5V"),
                pin(5, "GPIO3", 3, {QStringLiteral("SCL")}), pin(6, "GND"),
                pin(7, "GPIO4", 4, {QStringLiteral("GPCLK0")}), pin(8, "GPIO14", 14, {QStringLiteral("TXD")}),
                pin(9, "GND"), pin(10, "GPIO0", 0, {QStringLiteral("ID_SD")}), pin(11, "GPIO17", 17),
                pin(12, "GPIO18", 18, {QStringLiteral("PCM_CLK"), QStringLiteral("PWM0")})};
    }
    Q_SCRIPTABLE Interfaces GetInterfaces() const
    {
        if (!m_known)
            return {};
        const QStringList devices = m_i2c.isEmpty() ? QStringList() : QStringList{m_i2c};
        return {{QStringLiteral("i2c"), {{QStringLiteral("on"), !m_i2c.isEmpty()},
                                         {QStringLiteral("devices"), devices}}}};
    }

private:
    static QVariantMap pin(uint number, const char *name, int gpio = -1, const QStringList &functions = {})
    {
        return {{QStringLiteral("pin"), number}, {QStringLiteral("name"), QString::fromLatin1(name)},
                {QStringLiteral("gpio"), gpio}, {QStringLiteral("functions"), functions}};
    }

    bool m_known = true;
    QString m_i2c;
};

// Only notes which apps it was asked to bring forward.
class MockShell : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Shell")

public:
    using QObject::QObject;

    bool start()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"),
                                                            QStringLiteral("mockshell"));
        return bus.registerObject(QStringLiteral("/org/mfruitos/Shell"), this,
                                  QDBusConnection::ExportScriptableSlots)
               && bus.registerService(QStringLiteral("org.mfruitos.Shell"));
    }

    QStringList shown;

public Q_SLOTS:
    Q_SCRIPTABLE bool ShowApp(const QString &id)
    {
        shown << id;
        return true;
    }
};

// Only notes what it was asked to start.
class MockCore : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Core1.Apps")

public:
    using QObject::QObject;

    bool start()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(qEnvironmentVariable("DBUS_SESSION_BUS_ADDRESS"),
                                                            QStringLiteral("mockcore"));
        return bus.registerObject(QStringLiteral("/org/mfruitos/Core1"), this,
                                  QDBusConnection::ExportScriptableSlots)
               && bus.registerService(QStringLiteral("org.mfruitos.Core1"));
    }

    // "<desktop file> <file>..."; the next one fails with this error.
    Q_INVOKABLE QStringList launched() const { return m_launched; }
    Q_INVOKABLE void reset(const QString &error = {})
    {
        m_launched.clear();
        m_error = error;
    }

public Q_SLOTS:
    Q_SCRIPTABLE uint LaunchUris(const QString &id, const QStringList &uris, const QVariantMap &options)
    {
        if (!options.isEmpty())
            qFatal("no options are asked for");
        return launch(QStringList{id} + uris);
    }
    Q_SCRIPTABLE uint Launch(const QString &id) { return launch({id}); }

private:
    uint launch(const QStringList &words)
    {
        m_launched << words.join(u' ');
        if (!m_error.isEmpty())
            sendErrorReply(QStringLiteral("org.mfruitos.Core1.Error.") + m_error, QStringLiteral("refused"));
        return 42;
    }

    QStringList m_launched;
    QString m_error;
};

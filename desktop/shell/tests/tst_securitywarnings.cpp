// The warnings of mfruitos-light as notifications, from a service of the
// test's own on a private bus.
#include "notifications.h"
#include "securitywarnings.h"
#include "testbus.h"

#include <QDBusMessage>
#include <QDBusMetaType>
#include <QTest>

using namespace Qt::StringLiterals;

struct Row
{
    quint64 id = 0;
    QString kind;
    qint64 when = 0;
    QString who, from;
};
Q_DECLARE_METATYPE(Row)

QDBusArgument &operator<<(QDBusArgument &to, const Row &r)
{
    to.beginStructure();
    to << r.id << r.kind << r.when << r.who << r.from;
    to.endStructure();
    return to;
}
const QDBusArgument &operator>>(const QDBusArgument &from, Row &r)
{
    from.beginStructure();
    from >> r.id >> r.kind >> r.when >> r.who >> r.from;
    from.endStructure();
    return from;
}

class Light : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Light1.Warnings")

public:
    QList<Row> rows;
    QList<quint64> dismissed;

public Q_SLOTS:
    Q_SCRIPTABLE QList<Row> GetWarnings() { return rows; }
    Q_SCRIPTABLE void Dismiss(quint64 id)
    {
        dismissed << id;
        rows.removeIf([id](const Row &r) { return r.id == id; });
        Q_EMIT Changed();
    }

Q_SIGNALS:
    Q_SCRIPTABLE void Changed();
};

class TestSecurityWarnings : public QObject
{
    Q_OBJECT

private:
    TestBus m_bus{TestBus::System};
    Light m_light;
    QDBusConnection m_service{u"none"_s};
    std::unique_ptr<Notifications> m_notifications;
    std::unique_ptr<SecurityWarnings> m_warnings;

    void start() { m_warnings = std::make_unique<SecurityWarnings>(QDBusConnection::connectToBus(m_bus.address(), u"shell"_s),
                                                                   m_notifications.get()); }
    QVariant at(int row, int role) const { return m_notifications->data(m_notifications->index(row), role); }
    uint idAt(int row) const { return at(row, Notifications::IdRole).toUInt(); }

private Q_SLOTS:
    void initTestCase()
    {
        if (!m_bus.start())
            QSKIP(qPrintable(m_bus.why()));
        qDBusRegisterMetaType<Row>();
        qDBusRegisterMetaType<QList<Row>>();
        m_service = QDBusConnection::connectToBus(m_bus.address(), u"light"_s);
        QVERIFY(m_service.registerObject(u"/org/mfruitos/Light1"_s, &m_light,
                                         QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals));
    }
    void init()
    {
        m_light.rows.clear();
        m_light.dismissed.clear();
        m_notifications = std::make_unique<Notifications>(false);
        QVERIFY(m_service.registerService(u"org.mfruitos.Light1"_s));
    }
    void cleanup()
    {
        m_warnings.reset();
        m_notifications.reset();
        m_service.unregisterService(u"org.mfruitos.Light1"_s);
    }

    void doNotDisturbWithoutGnomesSettings()
    {
        QCOMPARE(m_notifications->doNotDisturb(), false);
        m_notifications->setDoNotDisturb(true);
        QCOMPARE(m_notifications->doNotDisturb(), true);
        QCOMPARE(Notifications(false).doNotDisturb(), true);
        // An app's notification comes as ever.
        m_notifications->notifyFromApp(u"backup"_s, 0, {}, u"Done"_s, {}, {}, {}, -1);
        QCOMPARE(m_notifications->rowCount(), 1);
        m_notifications->setDoNotDisturb(false);
        QCOMPARE(Notifications(false).doNotDisturb(), false);
    }

    void oneIsShownUntilItIsClosed()
    {
        m_light.rows = {{1, u"passwords"_s, 1798850000, u"ann"_s, u"192.0.2.7"_s}};
        start();
        QTRY_COMPARE(m_notifications->rowCount(), 1);
        QCOMPARE(at(0, Notifications::SummaryRole).toString(), u"Many Wrong Passwords"_s);
        QVERIFY(at(0, Notifications::BodyRole).toString().contains(u"“ann” from 192.0.2.7"_s));
        // It stays, and Do Not Disturb does not hide it.
        QCOMPARE(at(0, Notifications::UrgencyRole).toInt(), 2);
        // Another comes; the first is not shown again.
        m_light.rows << Row{2, u"newDevice"_s, 1798850001, u"ann"_s, u"192.0.2.8"_s};
        Q_EMIT m_light.Changed();
        QTRY_COMPARE(m_notifications->rowCount(), 2);
        QCOMPARE(at(0, Notifications::SummaryRole).toString(), u"A New Device Logged In"_s);
        QVERIFY(m_light.dismissed.isEmpty());
        // Its banner put away is not the same as closing it.
        m_notifications->hideBanner(idAt(0));
        QTest::qWait(100);
        QVERIFY(m_light.dismissed.isEmpty());
        m_notifications->dismiss(idAt(0));
        QTRY_COMPARE(m_light.dismissed, QList<quint64>{2});
        m_notifications->clear();
        QTRY_COMPARE(m_light.dismissed, (QList<quint64>{2, 1}));
        QTest::qWait(100);
        QCOMPARE(m_notifications->rowCount(), 0);
    }

    void putAwayElsewhere()
    {
        m_light.rows = {{5, u"newDevice"_s, 1798850000, u"ann"_s, u"192.0.2.8"_s}};
        start();
        QTRY_COMPARE(m_notifications->rowCount(), 1);
        m_light.rows.clear();
        Q_EMIT m_light.Changed();
        QTRY_COMPARE(m_notifications->rowCount(), 0);
        QVERIFY(m_light.dismissed.isEmpty());
    }

    void theServiceComesLaterAndStartsAgain()
    {
        m_service.unregisterService(u"org.mfruitos.Light1"_s);
        start();
        QTest::qWait(100);
        m_light.rows = {{1, u"passwords"_s, 1798850000, u""_s, u""_s}};
        m_service.registerService(u"org.mfruitos.Light1"_s);
        QTRY_COMPARE(m_notifications->rowCount(), 1);
        // Its numbers begin again: another one with the same is another.
        m_service.unregisterService(u"org.mfruitos.Light1"_s);
        QTest::qWait(100);
        m_light.rows = {{1, u"newDevice"_s, 1798850000, u"bob"_s, u"192.0.2.9"_s}};
        m_service.registerService(u"org.mfruitos.Light1"_s);
        QTRY_COMPARE(m_notifications->rowCount(), 2);
    }

    void whatAStrangerTyped()
    {
        SecurityWarnings::Warning one{1, u"passwords"_s, 1798850000, u"%1%2\n<b>x</b>"_s + QString(200, u'a'), u"192.0.2.7"_s};
        const QString text = SecurityWarnings::text(one);
        QVERIFY2(text.contains(u"“%1%2 <b>x</b>aaaa"_s) && text.contains(u"…” from 192.0.2.7"_s), qPrintable(text));
        QVERIFY(text.size() < 260);
        one.kind = u"somethingNew"_s;
        QCOMPARE(SecurityWarnings::title(one), u"Security Warning"_s);
        QVERIFY(!SecurityWarnings::text(one).isEmpty());
        one = {1, u"passwords"_s, 1798850000, {}, {}};
        QVERIFY(SecurityWarnings::text(one).startsWith(u"Five wrong passwords or passcodes were typed at this computer, the last at "_s));
    }
};

int main(int argc, char *argv[])
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    TestBus::isolate();
    QTemporaryDir home;
    // No settings of GNOME's: Do Not Disturb is in the shell's own file.
    qputenv("GSETTINGS_BACKEND", "memory");
    qunsetenv("GSETTINGS_SCHEMA_DIR");
    qputenv("XDG_DATA_HOME", home.path().toUtf8());
    qputenv("XDG_DATA_DIRS", home.path().toUtf8());
    qputenv("XDG_STATE_HOME", home.path().toUtf8());
    QCoreApplication app(argc, argv);
    TestSecurityWarnings test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_securitywarnings.moc"

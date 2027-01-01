// An app's own systemd units: which of the running ones are its, and ending
// them, against a systemd of the test's own on a private bus.
#include "appunits.h"
#include "testbus.h"

#include <QDBusContext>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

struct UnitRow
{
    QString name, description, load, active, sub, following;
    QDBusObjectPath path;
    uint job = 0;
    QString jobType;
    QDBusObjectPath jobPath;
};
Q_DECLARE_METATYPE(UnitRow)

QDBusArgument &operator<<(QDBusArgument &to, const UnitRow &u)
{
    to.beginStructure();
    to << u.name << u.description << u.load << u.active << u.sub << u.following << u.path << u.job << u.jobType << u.jobPath;
    to.endStructure();
    return to;
}
const QDBusArgument &operator>>(const QDBusArgument &from, UnitRow &u)
{
    from.beginStructure();
    from >> u.name >> u.description >> u.load >> u.active >> u.sub >> u.following >> u.path >> u.job >> u.jobType >> u.jobPath;
    from.endStructure();
    return from;
}

class Systemd : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.systemd1.Manager")

public:
    QStringList units;
    QStringList patterns;
    QStringList killed;
    QString refusal;

public Q_SLOTS:
    Q_SCRIPTABLE QList<UnitRow> ListUnitsByPatterns(const QStringList &, const QStringList &asked)
    {
        patterns = asked;
        QList<UnitRow> list;
        for (const QString &name : std::as_const(units)) {
            UnitRow unit;
            unit.name = name;
            unit.path = unit.jobPath = QDBusObjectPath(u"/"_s);
            list << unit;
        }
        return list;
    }
    Q_SCRIPTABLE void KillUnit(const QString &name, const QString &whom, int signal)
    {
        killed << u"%1 %2 %3"_s.arg(name, whom).arg(signal);
        if (!refusal.isEmpty())
            sendErrorReply(QDBusError::AccessDenied, refusal);
    }
};

class TestAppUnits : public QObject
{
    Q_OBJECT

    TestBus m_bus{TestBus::Session};
    Systemd m_systemd;

private Q_SLOTS:
    void initTestCase()
    {
        if (!m_bus.start())
            QSKIP(qPrintable(m_bus.why()));
        qDBusRegisterMetaType<UnitRow>();
        qDBusRegisterMetaType<QList<UnitRow>>();
        auto bus = QDBusConnection::connectToBus(m_bus.address(), u"systemd"_s);
        QVERIFY(bus.registerObject(u"/org/freedesktop/systemd1"_s, &m_systemd, QDBusConnection::ExportScriptableSlots));
        QVERIFY(bus.registerService(u"org.freedesktop.systemd1"_s));
    }

    void init()
    {
        m_systemd.units.clear();
        m_systemd.killed.clear();
        m_systemd.refusal.clear();
    }

    void whichAreItsOwn()
    {
        const QString id = u"org.gnome.Text-Editor.desktop"_s;
        const QStringList its = {
            uR"(app-mfruit-org.gnome.Text\x2dEditor-1f00.scope)"_s,
            uR"(app-org.gnome.Text\x2dEditor-77.scope)"_s,
            uR"(app-mfruit-org.gnome.Text\x2dEditor@9a.service)"_s,
            uR"(app-org.gnome.Text\x2dEditor@autostart.service)"_s,
        };
        const QStringList others = {
            // An app whose name starts the same, or is only the end of it.
            uR"(app-mfruit-org.gnome.Text\x2dEditor\x2dNew-1f00.scope)"_s,
            u"app-mfruit-org.gnome.Text-1f00.scope"_s,
            u"app-mfruit-Editor-1f00.scope"_s,
            // Its ID where a launcher's name or the random part goes.
            uR"(app-org.gnome.Text\x2dEditor-mfruit-1f00.scope)"_s,
            uR"(app-mfruit-other-org.gnome.Text\x2dEditor.scope)"_s,
            // Not an app's unit.
            u"mfruit-shell.service"_s,
            uR"(org.gnome.Text\x2dEditor.service)"_s,
            u"app.slice"_s,
            u"app-.scope"_s,
            u""_s,
        };
        QCOMPARE(AppUnits::ofApp(its + others, id), its);
        QCOMPARE(AppUnits::ofApp(its, QString()), QStringList());
        QCOMPARE(AppUnits::ofApp(its, u".desktop"_s), QStringList());
    }

    void findsAndEnds()
    {
        AppUnits units;
        QSignalSpy found(&units, &AppUnits::found);
        QSignalSpy failed(&units, &AppUnits::failed);
        m_systemd.units = {u"app-mfruit-thonny-1.scope"_s, u"app-mfruit-thonny-2.scope"_s, u"app-mfruit-other-1.scope"_s};
        units.find(u"thonny.desktop"_s);
        QVERIFY(found.wait());
        QCOMPARE(found.takeFirst(), QVariantList({u"thonny.desktop"_s, true}));
        QCOMPARE(m_systemd.patterns, QStringList{u"app-*"_s});
        QVERIFY(m_systemd.killed.isEmpty());
        units.find(u"nothing.desktop"_s);
        QVERIFY(found.wait());
        QCOMPARE(found.takeFirst(), QVariantList({u"nothing.desktop"_s, false}));

        units.end(u"thonny.desktop"_s);
        QTRY_COMPARE(m_systemd.killed, QStringList({u"app-mfruit-thonny-1.scope all 9"_s, u"app-mfruit-thonny-2.scope all 9"_s}));
        QTest::qWait(50);
        QCOMPARE(failed.count(), 0);

        m_systemd.units = {u"app-mfruit-thonny-1.scope"_s};
        m_systemd.refusal = u"not today"_s;
        units.end(u"thonny.desktop"_s);
        QVERIFY(failed.wait());
        QCOMPARE(failed.takeFirst(), QVariantList({u"thonny.desktop"_s, u"not today"_s}));
        // It has gone by itself meanwhile: nothing to say.
        m_systemd.units.clear();
        units.end(u"thonny.desktop"_s);
        QTest::qWait(100);
        QCOMPARE(failed.count(), 0);
    }
};

QTEST_GUILESS_MAIN(TestAppUnits)
#include "tst_appunits.moc"

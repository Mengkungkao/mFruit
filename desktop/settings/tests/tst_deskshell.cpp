// Asking the shell to put the dock and the home screen back (DeskShell),
// against a stand-in for it on a bus of the test's own.
#include "deskshell.h"
#include "testbus.h"

#include <QDBusConnection>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class Shell : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Shell")

public:
    QStringList asked;

public Q_SLOTS:
    Q_SCRIPTABLE void ResetDock() { asked << u"dock"_s; }
    Q_SCRIPTABLE void ResetHome() { asked << u"home"_s; }
};

class TestDeskShell : public QObject
{
    Q_OBJECT

private:
    TestBus m_bus{TestBus::Session};
    Shell m_shell;

private Q_SLOTS:
    void initTestCase() { QVERIFY2(m_bus.start(), qPrintable(m_bus.why())); }

    void withoutTheShell()
    {
        DeskShell desk;
        QSignalSpy failed(&desk, &DeskShell::failed);
        desk.resetDock();
        QTRY_COMPARE(failed.count(), 1);
        QVERIFY(!failed.at(0).at(0).toString().isEmpty());
    }

    void asks()
    {
        QDBusConnection bus = QDBusConnection::connectToBus(m_bus.address(), u"shell"_s);
        QVERIFY(bus.registerObject(u"/org/mfruitos/Shell"_s, &m_shell, QDBusConnection::ExportScriptableSlots));
        QVERIFY(bus.registerService(u"org.mfruitos.Shell"_s));
        DeskShell desk;
        QSignalSpy done(&desk, &DeskShell::done);
        QSignalSpy failed(&desk, &DeskShell::failed);
        desk.resetDock();
        QTRY_COMPARE(done.count(), 1);
        desk.resetHome();
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(m_shell.asked, (QStringList{u"dock"_s, u"home"_s}));
        QCOMPARE(failed.count(), 0);
    }
};

int main(int argc, char **argv)
{
    TestBus::isolate();
    QCoreApplication app(argc, argv);
    TestDeskShell test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_deskshell.moc"

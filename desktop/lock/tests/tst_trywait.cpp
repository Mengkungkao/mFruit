// How long the next passcode or password has to wait (desktop/common/trywait.h),
// by files as mfruitos-system writes them.
#include "trywait.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <ctime>
#include <unistd.h>

class TryWaitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void reads_data()
    {
        QTest::addColumn<QByteArray>("text");
        QTest::addColumn<qint64>("now");
        QTest::addColumn<int>("left");
        QTest::newRow("just begun") << QByteArray("this 1600 600\n") << qint64(1000) << 600;
        QTest::newRow("half over") << QByteArray("this 1600 600\n") << qint64(1300) << 300;
        QTest::newRow("over") << QByteArray("this 1600 600\n") << qint64(1600) << 0;
        QTest::newRow("long over") << QByteArray("this 1600 600\n") << qint64(999999) << 0;
        QTest::newRow("turned off meanwhile") << QByteArray("another 999999 600\n") << qint64(20) << 580;
        QTest::newRow("over since the start") << QByteArray("another 999999 600\n") << qint64(600) << 0;
        QTest::newRow("longer than it takes") << QByteArray("this 999999 600\n") << qint64(10) << 600;
        QTest::newRow("empty") << QByteArray() << qint64(10) << 0;
        QTest::newRow("nonsense") << QByteArray("this is nonsense\n") << qint64(10) << 0;
        QTest::newRow("takes nothing") << QByteArray("this 1600 0\n") << qint64(10) << 0;
        QTest::newRow("a word too many") << QByteArray("this 1600 600 x\n") << qint64(1000) << 0;
    }

    void reads()
    {
        QFETCH(QByteArray, text);
        QFETCH(qint64, now);
        QFETCH(int, left);
        const TryWait::Wait wait = TryWait::read(text, "this", now);
        QCOMPARE(wait.left, left);
        QCOMPARE(wait.takes, left > 0 ? 600 : 0);
    }

    void countsDown()
    {
        QTemporaryDir folder;
        QFile start(QStringLiteral("/proc/sys/kernel/random/boot_id"));
        QVERIFY(start.open(QIODevice::ReadOnly));
        timespec now = {};
        clock_gettime(CLOCK_BOOTTIME, &now);
        const QByteArray until = start.readAll().trimmed() + ' ' + QByteArray::number(qint64(now.tv_sec) + 2);
        QFile file(folder.filePath(QString::number(getuid()) + QStringLiteral(".password-wait")));
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(until + " 60\n");
        file.close();

        TryWait wait;
        QSignalSpy changed(&wait, &TryWait::changed);
        wait.setFolder(folder.path());
        QVERIFY(wait.password() >= 1 && wait.password() <= 2);
        QCOMPARE(wait.passwordTakes(), 60);
        QCOMPARE(wait.passcode(), 0);
        QCOMPARE(changed.count(), 1);
        // Nothing changed: nothing is told.
        wait.look();
        QVERIFY(changed.count() <= 2);
        QTRY_COMPARE_WITH_TIMEOUT(wait.password(), 0, 4000);
        QCOMPARE(wait.passwordTakes(), 0);
        // Somebody else, and back.
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("another-start 5 999999999\n");
        file.close();
        wait.setPerson(getuid() + 1);
        QCOMPARE(wait.password(), 0);
        wait.setPerson(getuid());
        QVERIFY(wait.password() > 0);
        QFile::remove(file.fileName());
        wait.look();
        QCOMPARE(wait.password(), 0);
    }
};

QTEST_GUILESS_MAIN(TryWaitTest)
#include "tst_trywait.moc"

// Who is logged in, and whether they have a password.
#include "account.h"

#include <QTemporaryDir>
#include <QtTest>

class TestAccount : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void names_data()
    {
        QTest::addColumn<QString>("gecos");
        QTest::addColumn<QString>("realName");
        QTest::addColumn<QString>("initials");
        QTest::newRow("two names") << "Alice Liddell,,," << "Alice Liddell" << "AL";
        QTest::newRow("one name") << "Carol" << "Carol" << "C";
        QTest::newRow("three names") << "Ann Mary Lee" << "Ann Mary Lee" << "AM";
        QTest::newRow("none") << "" << "alice" << "A";
        QTest::newRow("only commas") << ",,," << "alice" << "A";
        QTest::newRow("as the system was set up") << "Raspberry Pi OS" << "alice" << "A";
    }
    void names()
    {
        QFETCH(QString, gecos);
        const Account account = Account::from(QStringLiteral("alice"), gecos);
        QCOMPARE(account.name, QStringLiteral("alice"));
        QTEST(account.realName, "realName");
        QTEST(account.initials, "initials");
    }

    void whetherThereIsAPassword_data()
    {
        QTest::addColumn<QByteArray>("said");
        QTest::addColumn<Account::Password>("password");
        QTest::newRow("one") << QByteArray("alice P 2026-12-30 0 99999 7 -1\n") << Account::Usable;
        QTest::newRow("none") << QByteArray("alice NP 2026-12-30 0 99999 7 -1\n") << Account::None;
        QTest::newRow("locked") << QByteArray("alice L 2026-12-30 0 99999 7 -1\n") << Account::None;
        QTest::newRow("nothing") << QByteArray() << Account::Unknown;
        QTest::newRow("another person") << QByteArray("bob P 2026-12-30 0 99999 7 -1\n") << Account::Unknown;
        QTest::newRow("something else") << QByteArray("passwd: no such thing\n") << Account::Unknown;
    }
    void whetherThereIsAPassword()
    {
        QFETCH(QByteArray, said);
        QTEST(Account::passwordFrom(said, QStringLiteral("alice")), "password");
    }

    void itAsksPasswd()
    {
        QTemporaryDir folder;
        const QString program = folder.filePath(QStringLiteral("passwd"));
        const auto write = [&](const QByteArray &script) {
            QFile file(program);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write("#!/bin/sh\n" + script);
            file.close();
            file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        };
        const Account account = Account::from(QStringLiteral("alice"), {});
        write("echo \"alice P $LC_ALL $*\"\n");
        QCOMPARE(account.password(program), Account::Usable);
        write("echo alice P; exit 1\n");
        QCOMPARE(account.password(program), Account::Unknown);
        QCOMPARE(account.password(folder.filePath(QStringLiteral("missing"))), Account::Unknown);
    }
};

QTEST_GUILESS_MAIN(TestAccount)

#include "tst_account.moc"

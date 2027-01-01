// Checking a password: one at a time, on a thread of its own, with nothing
// left behind of what was typed.
#include "passwordcheck.h"

#include <QSemaphore>
#include <QSignalSpy>
#include <QtTest>

#include <atomic>

// A field, as PasswordField is one.
class Field : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString text MEMBER text)

public:
    QString text;
    Q_INVOKABLE void clear() { text.clear(); }
};

class TestPasswordCheck : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void theRightOneIsAccepted()
    {
        QThread *where = nullptr;
        PasswordCheck check([&](const Secret &secret) {
            where = QThread::currentThread();
            return secret.bytes() == "s\xc3\xa9same" ? PasswordCheck::Right : PasswordCheck::Wrong;
        });
        QSignalSpy accepted(&check, &PasswordCheck::accepted);
        QSignalSpy rejected(&check, &PasswordCheck::rejected);
        Field field;
        field.text = QStringLiteral("s\u00e9same");
        check.check(&field);
        // The field is empty at once, and says it waits.
        QVERIFY(field.text.isEmpty());
        QVERIFY(check.checking());
        QTRY_COMPARE(accepted.count(), 1);
        QCOMPARE(rejected.count(), 0);
        QVERIFY(where && where != QThread::currentThread());
        // Until the lock has gone nothing more can be typed.
        QVERIFY(check.done());
    }

    void aWrongOneIsNot()
    {
        PasswordCheck check([](const Secret &) { return PasswordCheck::Wrong; });
        QSignalSpy accepted(&check, &PasswordCheck::accepted);
        QSignalSpy rejected(&check, &PasswordCheck::rejected);
        Field field;
        for (int i = 1; i <= 2; ++i) {
            field.text = QStringLiteral("nope");
            check.check(&field);
            QTRY_COMPARE(rejected.count(), i);
            QCOMPARE(rejected.last().first().toBool(), true);
            QVERIFY(!check.checking());
        }
        QCOMPARE(accepted.count(), 0);
        QVERIFY(!check.done());
    }

    void aFaultIsNotAWrongPassword()
    {
        PasswordCheck check([](const Secret &) { return PasswordCheck::Failed; });
        QSignalSpy accepted(&check, &PasswordCheck::accepted);
        QSignalSpy rejected(&check, &PasswordCheck::rejected);
        Field field;
        field.text = QStringLiteral("secret");
        check.check(&field);
        QTRY_COMPARE(rejected.count(), 1);
        QCOMPARE(rejected.first().first().toBool(), false);
        QCOMPARE(accepted.count(), 0);
    }

    void nothingTypedIsNotChecked()
    {
        std::atomic_int asked = 0;
        PasswordCheck check([&](const Secret &) {
            ++asked;
            return PasswordCheck::Right;
        });
        Field field;
        check.check(&field);
        check.check(nullptr);
        QVERIFY(!check.checking());
        QTest::qWait(50);
        QCOMPARE(asked.load(), 0);
    }

    void oneAtATime()
    {
        std::atomic_int asked = 0;
        QSemaphore go;
        PasswordCheck check([&](const Secret &) {
            ++asked;
            go.acquire();
            return PasswordCheck::Wrong;
        });
        QSignalSpy rejected(&check, &PasswordCheck::rejected);
        Field field;
        field.text = QStringLiteral("one");
        check.check(&field);
        // From another screen meanwhile: it stays in its field.
        Field other;
        other.text = QStringLiteral("two");
        check.check(&other);
        QCOMPARE(other.text, QStringLiteral("two"));
        go.release();
        QTRY_COMPARE(rejected.count(), 1);
        QCOMPARE(asked.load(), 1);
    }

    void itEndsWhileOneIsChecked()
    {
        auto check = std::make_unique<PasswordCheck>([](const Secret &) {
            QThread::msleep(100);
            return PasswordCheck::Right;
        });
        QSignalSpy accepted(check.get(), &PasswordCheck::accepted);
        Field field;
        field.text = QStringLiteral("secret");
        check->check(&field);
        check.reset();
        QTest::qWait(50);
        QCOMPARE(accepted.count(), 0);
    }

    void aPasscode()
    {
        // Two wrong ones, and it cannot be used any more.
        std::atomic_int left = 2;
        PasswordCheck check([](const Secret &) { return PasswordCheck::Right; });
        QVERIFY(!check.passcode());
        Field pane;
        pane.text = QStringLiteral("000000");
        // There is none: nothing is asked, and nothing taken.
        check.checkPasscode(&pane);
        QVERIFY(!check.checking());
        QCOMPARE(pane.text, QStringLiteral("000000"));

        check.setPasscode(
            [&](const Secret &secret) {
                if (secret.bytes() == "123456")
                    return PasswordCheck::Right;
                --left;
                return PasswordCheck::Wrong;
            },
            [&] { return left > 0; });
        QVERIFY(check.passcode());
        QSignalSpy accepted(&check, &PasswordCheck::accepted);
        QSignalSpy rejected(&check, &PasswordCheck::rejected);
        check.checkPasscode(&pane);
        QVERIFY(pane.text.isEmpty());
        QTRY_COMPARE(rejected.count(), 1);
        QVERIFY(check.passcode());
        pane.text = QStringLiteral("000000");
        check.checkPasscode(&pane);
        QTRY_COMPARE(rejected.count(), 2);
        QVERIFY(!check.passcode());
        pane.text = QStringLiteral("123456");
        check.checkPasscode(&pane);
        QVERIFY(!check.checking());
        QCOMPARE(accepted.count(), 0);
        // The password still opens it.
        Field field;
        field.text = QStringLiteral("secret");
        check.check(&field);
        QTRY_COMPARE(accepted.count(), 1);
    }

    void aSecretIsWiped()
    {
        QString typed = QStringLiteral("secret");
        typed.detach();
        Secret secret = Secret::from(typed);
        QCOMPARE(secret.bytes(), QByteArray("secret"));
        QVERIFY(typed.isEmpty());
        const Secret moved = std::move(secret);
        QCOMPARE(moved.bytes(), QByteArray("secret"));
        QVERIFY(secret.bytes().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestPasswordCheck)

#include "tst_passwordcheck.moc"

// The people (Users), a person's own password (PasswordChange) and picture,
// against stand-ins for mfruitos-system, AccountsService and passwd.
#include "mockbus.h"
#include "mockpeople.h"
#include "ownpicture.h"
#include "person.h"
#include "personpicture.h"
#include "users.h"

#include <QImage>
#include <QSignalSpy>
#include <QTest>

using namespace Qt::StringLiterals;

class TestUsers : public QObject
{
    Q_OBJECT

private:
    MockBus m_bus;
    MockPeople *m_people = nullptr;

    static QStringList others(const Users &users)
    {
        QStringList list;
        for (const QVariant &value : users.others()) {
            const QVariantMap p = value.toMap();
            list.append(p.value(u"login"_s).toString() + u'/' + p.value(u"name"_s).toString() + u'/'
                        + p.value(u"initials"_s).toString()
                        + (p.value(u"administrator"_s).toBool() ? u" administrator"_s : QString())
                        + (p.value(u"loggedIn"_s).toBool() ? u" here"_s : QString()));
        }
        return list;
    }

private Q_SLOTS:
    void initTestCase()
    {
        MockBus::isolate();
        if (!MockBus::available())
            QSKIP("needs dbus-daemon and python3-dbusmock");
        QVERIFY2(m_bus.start(), qPrintable(m_bus.why()));
        m_people = new MockPeople(this);
        QVERIFY(m_people->start());
    }

    void init() { m_people->reset(); }

    void everybodyElse()
    {
        Users users;
        QTRY_VERIFY(users.known());
        QVERIFY(users.administrator());
        QCOMPARE(others(users), (QStringList{u"bob/Bob/B"_s, u"cleo/Cleo/C administrator here"_s}));
    }

    void addsAndDeletes()
    {
        Users users;
        QTRY_VERIFY(users.known());
        QSignalSpy done(&users, &Users::done);
        users.add(u" Dora "_s, u"dora"_s, u"secret1"_s, false);
        QVERIFY(users.busy());
        // One at a time.
        users.add(u"Eve"_s, u"eve"_s, u"secret1"_s, false);
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done.at(0).at(0).toString(), u"add"_s);
        QCOMPARE(m_people->calls(), QStringList{u"Add dora Dora secret1 false"_s});
        QTRY_COMPARE(users.others().size(), 3);
        const uint bob = users.others().at(0).toMap().value(u"uid"_s).toUInt();
        users.remove(bob, true);
        QTRY_COMPARE(done.count(), 2);
        QCOMPARE(done.at(1), (QVariantList{u"delete"_s, u"/home/bob"_s}));
        QTRY_COMPARE(others(users).first(), u"cleo/Cleo/C administrator here"_s);
    }

    void whatWentWrong_data()
    {
        QTest::addColumn<QString>("how");
        QTest::addColumn<QString>("says");
        QTest::newRow("put away") << u"Cancelled"_s << QString();
        QTest::newRow("wrong password") << u"AccessDenied"_s << u"That was not an administrator’s password."_s;
        QTest::newRow("a reason") << u"the computer needs an administrator"_s
                                  << u"The computer needs an administrator."_s;
        QTest::newRow("a login name") << u"bob is logged in"_s << u"bob is logged in."_s;
    }

    void whatWentWrong()
    {
        QFETCH(QString, how);
        QFETCH(QString, says);
        Users users;
        QSignalSpy failed(&users, &Users::failed);
        QSignalSpy done(&users, &Users::done);
        m_people->fail(u"SetAdministrator"_s, how);
        users.setAdministrator(getuid() + 1, true);
        QTRY_VERIFY(!users.busy());
        QCOMPARE(done.count(), 0);
        QCOMPARE(failed.count(), says.isEmpty() ? 0 : 1);
        if (!says.isEmpty())
            QCOMPARE(failed.at(0).at(0).toString(), says);
    }

    void ownNameAndPicture()
    {
        Users users;
        Person person;
        QSignalSpy done(&users, &Users::done);
        users.setOwnName(u"Ann B. Lee"_s);
        QTRY_COMPARE(done.count(), 1);
        person.refresh();
        QCOMPARE(person.realName(), u"Ann B. Lee"_s);
        QVERIFY(person.picture().isEmpty());

        users.setOwnPicture(QUrl(m_people->picture()));
        QTRY_COMPARE(done.count(), 2);
        person.refresh();
        const QImage image(person.picture().toLocalFile());
        // Its middle, cut round.
        QCOMPARE(image.size(), QSize(256, 256));
        QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
        QVERIFY(image.pixelColor(128, 128).red() > 240);
        QVERIFY(image.pixelColor(10, 128).red() > 200);

        users.removeOwnPicture();
        QTRY_COMPARE(done.count(), 3);
        person.refresh();
        QVERIFY(person.picture().isEmpty());

        QSignalSpy failed(&users, &Users::failed);
        users.setOwnPicture(QUrl(u"file:///etc/hostname"_s));
        QCOMPARE(failed.count(), 1);
        QVERIFY(!users.busy());
    }

    // The login screen opens these: what is no PNG is left alone.
    void onlyPngPictures()
    {
        QFile file(PersonPicture::folder() + u"/ann"_s);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("<svg xmlns='http://www.w3.org/2000/svg'/>");
        file.close();
        QVERIFY(PersonPicture::of(u"ann"_s).isEmpty());
        QVERIFY(PersonPicture::of(u"../ann"_s).isEmpty());
        QVERIFY(PersonPicture::of({}).isEmpty());
    }

    void ownPassword_data()
    {
        QTest::addColumn<QString>("old");
        QTest::addColumn<QString>("fresh");
        QTest::addColumn<QString>("says");
        QTest::newRow("right") << u"apple pie"_s << u"pear cake"_s << QString();
        QTest::newRow("wrong") << u"apple"_s << u"pear cake"_s << u"That was not your password."_s;
        QTest::newRow("the same") << u"apple pie"_s << u"apple pie"_s << u"That is the password you have."_s;
        QTest::newRow("similar") << u"apple pie"_s << u"apple pie1"_s
                                 << u"The new password is too much like the old one."_s;
    }

    void ownPassword()
    {
        QFETCH(QString, old);
        QFETCH(QString, fresh);
        QFETCH(QString, says);
        Users users;
        QSignalSpy done(&users, &Users::done);
        QSignalSpy failed(&users, &Users::failed);
        users.setOwnPassword(old, fresh);
        QTRY_VERIFY(!users.busy());
        QCOMPARE(done.count(), says.isEmpty() ? 1 : 0);
        QCOMPARE(failed.value(0).value(0).toString(), says);
        QCOMPARE(m_people->password(), says.isEmpty() ? fresh : u"apple pie"_s);
    }

    void passwdsOwnWords()
    {
        QCOMPARE(PasswordChange::inWords(u"passwd: Authentication token manipulation error\n"
                                          "passwd: password unchanged"_s),
                 u"The password was not changed."_s);
        QCOMPARE(PasswordChange::inWords(u"You must choose a longer password."_s),
                 u"The new password is too short."_s);
    }

    void loginNames()
    {
        Users users;
        QTRY_VERIFY(users.known());
        QCOMPARE(users.suggestLogin(u"Zoë O'Brien"_s), u"zoe"_s);
        QCOMPARE(users.suggestLogin(u"Bob Jones"_s), u"bob2"_s);
        QCOMPARE(users.suggestLogin(u"2nd User"_s), u"nd"_s);
        QCOMPARE(users.suggestLogin(u"李"_s), QString());
        QCOMPARE(users.loginProblem(u"dora"_s), QString());
        for (const QString &wrong : {QString(), u"Dora"_s, u"2d"_s, u"bob"_s, u"ann"_s, QString(33, u'a')})
            QVERIFY2(!users.loginProblem(wrong).isEmpty(), qPrintable(wrong));
        QVERIFY(!Users::nameProblem(u" "_s).isEmpty());
        QVERIFY(!Users::nameProblem(u"a,b"_s).isEmpty());
        QVERIFY(Users::nameProblem(u"Zoë"_s).isEmpty());
        QVERIFY(!Users::passwordProblem(u"short"_s).isEmpty());
        QVERIFY(Users::passwordProblem(u"longer"_s).isEmpty());
    }
};

QTEST_MAIN(TestUsers)
#include "tst_users.moc"

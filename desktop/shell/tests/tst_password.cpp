// Asking for an administrator's password: PasswordAgent with a stand-in for
// the check, and PolkitAgent's listener called as polkit's library calls it.
// polkit's helper is never run: it would check a real password on the
// computer that runs the tests, and log a failure there.
#define POLKIT_AGENT_I_KNOW_API_IS_SUBJECT_TO_CHANGE
#include <polkitagent/polkitagent.h>

#include "passwordagent.h"
#include "polkitagent.h"

#include <QQmlEngine>
#include <QSignalSpy>
#include <QTest>

#include <pwd.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

// A check that does what the test says and keeps what it was asked.
class FakeCheck : public PasswordCheck
{
    Q_OBJECT

public:
    explicit FakeCheck(uint uid)
        : uid(uid)
    {
        all.append(this);
    }
    ~FakeCheck() override { all.removeAll(this); }

    void start() override
    {
        ++started;
        if (cannot) {
            Q_EMIT finished(false);
            return;
        }
        if (asksAtOnce)
            Q_EMIT asked(u"Password: "_s, false);
    }
    void answer(const QByteArray &text) override { answers.append(QByteArray(text.constData(), text.size())); }

    const uint uid;
    QList<QByteArray> answers;

    static inline QList<FakeCheck *> all;
    static inline int started = 0;
    static inline bool asksAtOnce = true;
    static inline bool cannot = false;
};

class TestPassword : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void init()
    {
        FakeCheck::started = 0;
        FakeCheck::asksAtOnce = true;
        FakeCheck::cannot = false;
    }
    void cleanup()
    {
        // Every check goes with its request.
        QTRY_VERIFY(FakeCheck::all.isEmpty());
    }

    void nobodyAsks();
    void rightPassword();
    void wrongPassword();
    void cancelled();
    void anotherPerson();
    void themselvesFirst();
    void oneAfterTheOther();
    void withdrawn();
    void typedBeforeAsked();
    void cannotCheck();
    void anotherQuestion();
    void whatTheCheckSays();
    void onlyOneAnswerAtATime();
    void initials_data();
    void initials();

    void listenerAllows();
    void listenerCancelled();
    void listenerWithdrawn();
    void listenerNamesPeople();
    void listenerWithNobodyToAsk();

    void qmlsAgentWorksForPolkit();

private:
    // What polkit's library was told, once it was.
    struct Outcome {
        int count = 0;
        bool allowed = false;
        bool cancelled = false;
        QString error;
    };
    static void concluded(GObject *source, GAsyncResult *result, gpointer data)
    {
        auto *outcome = static_cast<Outcome *>(data);
        GError *error = nullptr;
        ++outcome->count;
        outcome->allowed = polkit_agent_listener_initiate_authentication_finish(POLKIT_AGENT_LISTENER(source), result, &error);
        outcome->cancelled = g_error_matches(error, POLKIT_ERROR, POLKIT_ERROR_CANCELLED);
        outcome->error = error ? QString::fromUtf8(error->message) : QString();
        g_clear_error(&error);
    }
    static void initiate(PolkitAgent &polkit, const QList<uint> &uids, GCancellable *cancellable, Outcome *outcome)
    {
        GList *identities = nullptr;
        for (const uint uid : uids)
            identities = g_list_append(identities, polkit_unix_user_new(gint(uid)));
        PolkitDetails *details = polkit_details_new();
        polkit_agent_listener_initiate_authentication(polkit.listener(), "org.example.change", "To change it.", "",
                                                      details, "cookie-1", identities, cancellable, concluded, outcome);
        g_object_unref(details);
        g_list_free_full(identities, g_object_unref);
    }

    static PasswordRequest request(const QString &message, QList<int> *done, const QList<uint> &uids = {4000001})
    {
        PasswordRequest out;
        out.action = u"org.example.change"_s;
        out.message = message;
        for (const uint uid : uids)
            out.people.append({uid, u"user%1"_s.arg(uid), u"Person %1"_s.arg(uid)});
        out.check = [](const PasswordRequest::Person &person) { return new FakeCheck(person.uid); };
        out.done = [done](bool allowed) { done->append(allowed); };
        return out;
    }
};

void TestPassword::nobodyAsks()
{
    PasswordAgent agent(nullptr);
    QVERIFY(!agent.asking());
    QCOMPARE(agent.message(), QString());
    QVERIFY(agent.people().isEmpty());
    // Nothing to answer, and nothing happens.
    agent.answer(u"secret"_s);
    agent.choose(1);
    agent.cancel();
    agent.withdraw(1);
    QVERIFY(!agent.asking());
}

void TestPassword::rightPassword()
{
    PasswordAgent agent(nullptr);
    QSignalSpy changed(&agent, &PasswordAgent::changed);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    QVERIFY(agent.asking());
    QVERIFY(!changed.isEmpty());
    QCOMPARE(agent.message(), u"To change it."_s);
    QCOMPARE(agent.people().size(), 1);
    QCOMPARE(agent.people().first().toMap(),
             (QVariantMap{{u"name"_s, u"user4000001"_s}, {u"realName"_s, u"Person 4000001"_s}, {u"initials"_s, u"P4"_s}}));
    QCOMPARE(agent.question(), QString());
    QVERIFY(!agent.answerVisible());
    QVERIFY(!agent.checking());
    QCOMPARE(FakeCheck::all.size(), 1);
    FakeCheck *check = FakeCheck::all.first();
    QCOMPARE(check->uid, 4000001u);

    agent.answer(u"pâsswörd"_s);
    QCOMPARE(check->answers, QList<QByteArray>{"p\xc3\xa2ssw\xc3\xb6rd"});
    QVERIFY(agent.checking());
    QVERIFY(done.isEmpty());

    Q_EMIT check->finished(true);
    QCOMPARE(done, QList<int>{1});
    QVERIFY(!agent.asking());
    QVERIFY(!agent.checking());
}

void TestPassword::wrongPassword()
{
    PasswordAgent agent(nullptr);
    QSignalSpy wrong(&agent, &PasswordAgent::wrong);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    agent.answer(u"no"_s);
    Q_EMIT FakeCheck::all.first()->finished(false);
    QCOMPARE(wrong.size(), 1);
    QVERIFY(agent.asking());
    QVERIFY(!agent.checking());
    QCOMPARE(agent.problem(), u"That password did not work. Try again."_s);
    QVERIFY(done.isEmpty());
    // A new check waits for the next one.
    QCOMPARE(FakeCheck::started, 2);
    QTRY_COMPARE(FakeCheck::all.size(), 1);
    agent.answer(u"yes"_s);
    QCOMPARE(agent.problem(), QString());
    QCOMPARE(FakeCheck::all.first()->answers, QList<QByteArray>{"yes"});
    Q_EMIT FakeCheck::all.first()->finished(true);
    QCOMPARE(done, QList<int>{1});
}

void TestPassword::cancelled()
{
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"One."_s, &done));
    agent.cancel();
    QCOMPARE(done, QList<int>{0});
    QVERIFY(!agent.asking());
    QTRY_VERIFY(FakeCheck::all.isEmpty());
    // While a password is being checked too. What the check says afterwards
    // counts no more.
    agent.begin(request(u"Two."_s, &done));
    agent.answer(u"yes"_s);
    FakeCheck *check = FakeCheck::all.first();
    agent.cancel();
    Q_EMIT check->finished(true);
    QCOMPARE(done, (QList<int>{0, 0}));
    QVERIFY(!agent.asking());
    QVERIFY(!agent.checking());
}

void TestPassword::anotherPerson()
{
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done, {4000001, 4000002}));
    QCOMPARE(agent.person(), 0);
    agent.answer(u"no"_s);
    Q_EMIT FakeCheck::all.first()->finished(false);
    QVERIFY(!agent.problem().isEmpty());
    agent.choose(1);
    QCOMPARE(agent.person(), 1);
    // The first one's wrong password says nothing about the second's.
    QCOMPARE(agent.problem(), QString());
    QTRY_COMPARE(FakeCheck::all.size(), 1);
    QCOMPARE(FakeCheck::all.first()->uid, 4000002u);
    // The same one again starts nothing.
    const int started = FakeCheck::started;
    agent.choose(1);
    agent.choose(2);
    agent.choose(-1);
    QCOMPARE(agent.person(), 1);
    QCOMPARE(FakeCheck::started, started);
    // Not while one is being checked.
    agent.answer(u"yes"_s);
    agent.choose(0);
    QCOMPARE(agent.person(), 1);
    Q_EMIT FakeCheck::all.first()->finished(true);
    QCOMPARE(done, QList<int>{1});
}

void TestPassword::themselvesFirst()
{
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done, {4000001, getuid(), 4000002}));
    QCOMPARE(agent.person(), 1);
    QCOMPARE(FakeCheck::all.first()->uid, uint(getuid()));
    agent.cancel();
}

void TestPassword::oneAfterTheOther()
{
    PasswordAgent agent(nullptr);
    QList<int> first, second;
    QCOMPARE(agent.request(), 0);
    const int one = agent.begin(request(u"One."_s, &first, {4000001, 4000002}));
    const int two = agent.begin(request(u"Two."_s, &second));
    QVERIFY(one != 0 && two != 0 && one != two);
    QCOMPARE(agent.request(), one);
    QCOMPARE(agent.message(), u"One."_s);
    QCOMPARE(FakeCheck::started, 1);
    agent.choose(1);
    agent.answer(u"no"_s);
    Q_EMIT FakeCheck::all.last()->finished(false);
    agent.cancel();
    QCOMPARE(first, QList<int>{0});
    // The second starts afresh.
    QVERIFY(agent.asking());
    QCOMPARE(agent.request(), two);
    QCOMPARE(agent.message(), u"Two."_s);
    QCOMPARE(agent.person(), 0);
    QCOMPARE(agent.problem(), QString());
    QVERIFY(second.isEmpty());
    agent.answer(u"yes"_s);
    Q_EMIT FakeCheck::all.last()->finished(true);
    QCOMPARE(second, QList<int>{1});
    QVERIFY(!agent.asking());
}

void TestPassword::withdrawn()
{
    PasswordAgent agent(nullptr);
    QList<int> first, second, third;
    const int one = agent.begin(request(u"One."_s, &first));
    const int two = agent.begin(request(u"Two."_s, &second));
    agent.begin(request(u"Three."_s, &third));
    // One that waits, unseen; then the one being asked about.
    agent.withdraw(two);
    QCOMPARE(second, QList<int>{0});
    QCOMPARE(agent.message(), u"One."_s);
    QCOMPARE(FakeCheck::started, 1);
    agent.withdraw(one);
    QCOMPARE(first, QList<int>{0});
    QCOMPARE(agent.message(), u"Three."_s);
    agent.withdraw(one);
    QCOMPARE(first, QList<int>{0});
    QVERIFY(agent.asking());
    agent.cancel();
}

void TestPassword::typedBeforeAsked()
{
    FakeCheck::asksAtOnce = false;
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    agent.answer(u"quick"_s);
    QVERIFY(agent.checking());
    FakeCheck *check = FakeCheck::all.first();
    QVERIFY(check->answers.isEmpty());
    Q_EMIT check->asked(u"Password: "_s, false);
    QCOMPARE(check->answers, QList<QByteArray>{"quick"});
    QVERIFY(agent.checking());
    agent.cancel();
}

void TestPassword::cannotCheck()
{
    // polkit's helper is not there, or cannot run: it ends at once. It must
    // not be started again and again.
    FakeCheck::cannot = true;
    PasswordAgent agent(nullptr);
    QSignalSpy wrong(&agent, &PasswordAgent::wrong);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    QCOMPARE(FakeCheck::started, 1);
    QVERIFY(agent.asking());
    QVERIFY(!agent.checking());
    QCOMPARE(agent.problem(), u"The password cannot be checked now."_s);
    QCOMPARE(wrong.size(), 0);
    // Allow tries once more.
    agent.answer(u"yes"_s);
    QCOMPARE(FakeCheck::started, 2);
    QVERIFY(!agent.checking());
    FakeCheck::cannot = false;
    agent.answer(u"yes"_s);
    QCOMPARE(FakeCheck::started, 3);
    QVERIFY(agent.checking());
    QCOMPARE(FakeCheck::all.last()->answers, QList<QByteArray>{"yes"});
    Q_EMIT FakeCheck::all.last()->finished(true);
    QCOMPARE(done, QList<int>{1});
}

void TestPassword::anotherQuestion()
{
    // PAM may ask for more than a password: a code from a phone, say.
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    FakeCheck *check = FakeCheck::all.first();
    agent.answer(u"right"_s);
    Q_EMIT check->asked(u"Verification code: "_s, true);
    QVERIFY(!agent.checking());
    QCOMPARE(agent.question(), u"Verification code"_s);
    QVERIFY(agent.answerVisible());
    agent.answer(u"123456"_s);
    QCOMPARE(check->answers, (QList<QByteArray>{"right", "123456"}));
    Q_EMIT check->finished(true);
    QCOMPARE(done, QList<int>{1});
    // The next request asks for a password again.
    agent.begin(request(u"To change it."_s, &done));
    QCOMPARE(agent.question(), QString());
    QVERIFY(!agent.answerVisible());
    agent.cancel();
}

void TestPassword::whatTheCheckSays()
{
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    agent.answer(u"right"_s);
    Q_EMIT FakeCheck::all.first()->said(u"Your account has expired."_s, true);
    Q_EMIT FakeCheck::all.first()->finished(false);
    QCOMPARE(agent.problem(), u"Your account has expired."_s);
    agent.cancel();
}

void TestPassword::onlyOneAnswerAtATime()
{
    PasswordAgent agent(nullptr);
    QList<int> done;
    agent.begin(request(u"To change it."_s, &done));
    agent.answer(u"one"_s);
    agent.answer(u"two"_s);
    QCOMPARE(FakeCheck::all.first()->answers, QList<QByteArray>{"one"});
    agent.cancel();
}

void TestPassword::initials_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("letters");
    QTest::newRow("two names") << u"Alex Rivera"_s << u"AR"_s;
    QTest::newRow("one") << u"mfruit"_s << u"M"_s;
    QTest::newRow("three") << u"ana de souza"_s << u"AD"_s;
    QTest::newRow("spaces") << u"  Émile   Ngo "_s << u"ÉN"_s;
    QTest::newRow("none") << u""_s << u"?"_s;
}

void TestPassword::initials()
{
    QFETCH(QString, name);
    QFETCH(QString, letters);
    QCOMPARE(PasswordAgent::initials(name), letters);
}

// PolkitAgent -----------------------------------------------------------------

void TestPassword::listenerAllows()
{
    PasswordAgent agent(nullptr);
    QByteArray cookie;
    PolkitAgent polkit(&agent, [&cookie](uint uid, const QByteArray &c) {
        cookie = c;
        return new FakeCheck(uid);
    });
    Outcome outcome;
    initiate(polkit, {getuid()}, nullptr, &outcome);
    QVERIFY(agent.asking());
    QCOMPARE(agent.message(), u"To change it."_s);
    QCOMPARE(cookie, "cookie-1");
    agent.answer(u"right"_s);
    Q_EMIT FakeCheck::all.first()->finished(true);
    QTRY_COMPARE(outcome.count, 1);
    QVERIFY(outcome.allowed);
}

void TestPassword::listenerCancelled()
{
    PasswordAgent agent(nullptr);
    PolkitAgent polkit(&agent, [](uint uid, const QByteArray &) { return new FakeCheck(uid); });
    Outcome outcome;
    initiate(polkit, {getuid()}, nullptr, &outcome);
    agent.cancel();
    QTRY_COMPARE(outcome.count, 1);
    QVERIFY(!outcome.allowed);
    // polkit tells an app that a prompt was put away only by this error.
    QVERIFY2(outcome.cancelled, qPrintable(outcome.error));
}

void TestPassword::listenerWithdrawn()
{
    PasswordAgent agent(nullptr);
    PolkitAgent polkit(&agent, [](uint uid, const QByteArray &) { return new FakeCheck(uid); });
    GCancellable *cancellable = g_cancellable_new();
    Outcome outcome;
    initiate(polkit, {getuid()}, cancellable, &outcome);
    QVERIFY(agent.asking());
    g_cancellable_cancel(cancellable);
    QTRY_COMPARE(outcome.count, 1);
    QVERIFY(!outcome.allowed);
    QVERIFY(!agent.asking());
    // Cancelled again, after it is over: nothing.
    g_cancellable_reset(cancellable);
    g_cancellable_cancel(cancellable);
    QCOMPARE(outcome.count, 1);
    g_object_unref(cancellable);
}

void TestPassword::listenerNamesPeople()
{
    const passwd *me = getpwuid(getuid());
    QVERIFY(me);
    PasswordAgent agent(nullptr);
    PolkitAgent polkit(&agent, [](uint uid, const QByteArray &) { return new FakeCheck(uid); });
    Outcome outcome;
    // One that is not a user of this computer is left out.
    initiate(polkit, {4000000001u, getuid()}, nullptr, &outcome);
    QCOMPARE(agent.people().size(), 1);
    const QVariantMap person = agent.people().first().toMap();
    QCOMPARE(person.value(u"name"_s).toString(), QString::fromLocal8Bit(me->pw_name));
    QVERIFY(!person.value(u"realName"_s).toString().isEmpty());
    QVERIFY(!person.value(u"realName"_s).toString().contains(u','));
    agent.cancel();
    QTRY_COMPARE(outcome.count, 1);
}

void TestPassword::listenerWithNobodyToAsk()
{
    PasswordAgent agent(nullptr);
    PolkitAgent polkit(&agent, [](uint uid, const QByteArray &) { return new FakeCheck(uid); });
    Outcome outcome;
    initiate(polkit, {4000000001u}, nullptr, &outcome);
    QVERIFY(!agent.asking());
    QTRY_COMPARE(outcome.count, 1);
    QVERIFY(!outcome.allowed);
    // Not put away by anyone: the app is to say that it was refused.
    QVERIFY(!outcome.cancelled);
}

// The one that QML gets is polkit's agent: Qt makes it with create(), which
// it passes over for a type that it can construct itself.
void TestPassword::qmlsAgentWorksForPolkit()
{
    // Nothing answers there: it must not register with this computer's polkit.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/nonexistent/mfruit-shell-test-bus");
    qmlRegisterTypesAndRevisions<PasswordAgent>("PasswordTest", 1);
    QQmlEngine engine;
    auto *agent = engine.singletonInstance<PasswordAgent *>("PasswordTest", "PasswordAgent");
    QVERIFY(agent);
    QVERIFY(agent->findChild<PolkitAgent *>());
}

QTEST_GUILESS_MAIN(TestPassword)
#include "tst_password.moc"

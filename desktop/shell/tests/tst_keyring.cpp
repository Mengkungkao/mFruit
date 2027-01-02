// Asking for what opens the saved passwords: KeyringAgent on its own, then as
// a program asks it over D-Bus with GNOME's library, and as gnome-keyring
// does when its login keyring is locked. All on a bus and in a home of the
// test's own.
#define GCR_API_SUBJECT_TO_CHANGE
#include <gcr/gcr.h>

#include "keyringagent.h"
#include "keyringprompter.h"
#include "testbus.h"

#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDir>
#include <QProcess>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {
constexpr char prompterName[] = "org.gnome.keyring.SystemPrompter";

// A program that asks, with GNOME's library.
class Program
{
public:
    ~Program()
    {
        if (m_cancellable)
            g_cancellable_cancel(m_cancellable);
        g_clear_object(&m_cancellable);
        g_clear_object(&prompt);
    }

    bool open()
    {
        gcr_system_prompt_open_for_prompter_async(
            prompterName, 5, nullptr,
            [](GObject *, GAsyncResult *result, gpointer self) {
                static_cast<Program *>(self)->prompt = gcr_system_prompt_open_finish(result, nullptr);
                static_cast<Program *>(self)->opened = true;
            },
            this);
        return QTest::qWaitFor([this] { return opened; }) && prompt;
    }
    void askPassword()
    {
        answered = false;
        m_cancellable = m_cancellable ? m_cancellable : g_cancellable_new();
        gcr_prompt_password_async(
            GCR_PROMPT(prompt), m_cancellable,
            [](GObject *source, GAsyncResult *result, gpointer self) {
                const char *secret = gcr_prompt_password_finish(GCR_PROMPT(source), result, nullptr);
                static_cast<Program *>(self)->secret = secret ? QByteArray(secret) : QByteArray();
                static_cast<Program *>(self)->given = secret;
                static_cast<Program *>(self)->answered = true;
            },
            this);
    }
    void askConfirmation()
    {
        answered = false;
        gcr_prompt_confirm_async(
            GCR_PROMPT(prompt), nullptr,
            [](GObject *source, GAsyncResult *result, gpointer self) {
                static_cast<Program *>(self)->given =
                    gcr_prompt_confirm_finish(GCR_PROMPT(source), result, nullptr) == GCR_PROMPT_REPLY_CONTINUE;
                static_cast<Program *>(self)->answered = true;
            },
            this);
    }
    void stopWaiting() { g_cancellable_cancel(m_cancellable); }
    // Not the one that waits: the prompter is in this process too.
    void close() { gcr_system_prompt_close_async(GCR_SYSTEM_PROMPT(prompt), nullptr, nullptr, nullptr); }

    GcrPrompt *prompt = nullptr;
    bool opened = false;
    bool answered = false;
    bool given = false;
    QByteArray secret;

private:
    GCancellable *m_cancellable = nullptr;
};
} // namespace

class TestKeyring : public QObject
{
    Q_OBJECT

private:
    TestBus m_bus{TestBus::Session};
    bool m_busRuns = false;

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        m_busRuns = m_bus.start();
    }

    // The agent alone.
    void answers()
    {
        KeyringAgent agent(nullptr);
        QSignalSpy wrong(&agent, &KeyringAgent::wrong);
        QList<QByteArray> got;
        const auto reply = [&](const KeyringAgent::Answer &answer) {
            got << (answer.given ? QByteArray(answer.secret.constData(), answer.secret.size()) : QByteArray("-"));
        };
        QVERIFY(!agent.asking());
        agent.cancel();
        agent.answer(u"early"_s, false);
        QVERIFY(got.isEmpty());

        agent.ask({.title = u"Open it"_s, .choice = u"Always"_s}, reply, {});
        const int first = agent.request();
        QVERIFY(agent.asking() && first != 0 && !agent.checking());
        agent.answer(u"pässword"_s, true);
        QVERIFY(agent.checking() && agent.choiceChosen());
        // Once is enough.
        agent.answer(u"again"_s, false);
        QCOMPARE(got, QList<QByteArray>{"pässword"});

        // It was wrong: the same request, once more.
        agent.ask({.title = u"Open it"_s, .warning = u"Wrong"_s}, reply, {});
        QCOMPARE(wrong.size(), 1);
        QCOMPARE(agent.request(), first);
        QCOMPARE(agent.problem(), u"Wrong"_s);
        agent.cancel();
        QCOMPARE(got.constLast(), "-");
        QVERIFY(!agent.asking());

        // The next one has another number.
        agent.ask({.title = u"Open it"_s}, reply, {});
        QVERIFY(agent.request() != first);
        QCOMPARE(wrong.size(), 1);
        agent.withdraw();
        QVERIFY(!agent.asking());
        QCOMPARE(got.size(), 2);
    }

    // Putting it away while an answer is being checked.
    void cancelledWhileChecking()
    {
        KeyringAgent agent(nullptr);
        int told = 0;
        int replies = 0;
        agent.ask({}, [&](const KeyringAgent::Answer &) { ++replies; }, [&] { ++told; });
        agent.answer(u"x"_s, false);
        agent.cancel();
        QVERIFY(!agent.asking());
        QCOMPARE(told, 1);
        QCOMPARE(replies, 1);
    }

    // The shell ends before it ever was on the bus: GLib says nothing.
    void endsAtOnce()
    {
        if (!m_busRuns)
            QSKIP(qPrintable(m_bus.why()));
        QTest::failOnWarning();
        g_log_set_always_fatal(GLogLevelFlags(G_LOG_LEVEL_CRITICAL | G_LOG_FATAL_MASK));
        KeyringAgent agent(nullptr);
        KeyringPrompter prompter(&agent);
        prompter.start();
    }

    void aProgramAsks()
    {
        if (!m_busRuns)
            QSKIP(qPrintable(m_bus.why()));
        KeyringAgent agent(nullptr);
        KeyringPrompter prompter(&agent);
        QSignalSpy ready(&prompter, &KeyringPrompter::ready);
        QSignalSpy wrong(&agent, &KeyringAgent::wrong);
        prompter.start();
        QVERIFY(ready.wait());

        Program program;
        QVERIFY(program.open());
        QVERIFY(!agent.asking());
        gcr_prompt_set_title(program.prompt, "Unlock Keyring");
        gcr_prompt_set_message(program.prompt, "Authentication required");
        gcr_prompt_set_description(program.prompt, "An application wants access to the keyring “Work”.");
        gcr_prompt_set_choice_label(program.prompt, "Automatically _unlock it");
        gcr_prompt_set_continue_label(program.prompt, "_Unlock");
        program.askPassword();
        QTRY_VERIFY(agent.asking());
        QCOMPARE(agent.kind(), KeyringAgent::Password);
        QCOMPARE(agent.title(), u"Unlock Keyring"_s);
        QCOMPARE(agent.message(), u"An application wants access to the keyring “Work”."_s);
        QCOMPARE(agent.choice(), u"Automatically unlock it"_s);
        QCOMPARE(agent.continueText(), u"Unlock"_s);
        agent.answer(u"grün 1"_s, true);
        QTRY_VERIFY(program.answered);
        QVERIFY(program.given);
        QCOMPARE(program.secret, "grün 1");
        QVERIFY(gcr_prompt_get_choice_chosen(program.prompt));
        QVERIFY(agent.checking());

        // Wrong: it asks again and says so.
        gcr_prompt_set_warning(program.prompt, "The unlock password was incorrect");
        program.askPassword();
        QTRY_COMPARE(wrong.size(), 1);
        QCOMPARE(agent.problem(), u"The unlock password was incorrect"_s);
        QVERIFY(!agent.checking());
        agent.answer(u"blau"_s, false);
        QTRY_VERIFY(program.answered);
        QCOMPARE(program.secret, "blau");
        // Right: it is done.
        program.close();
        QTRY_VERIFY(!agent.asking());
    }

    void otherQuestions()
    {
        if (!m_busRuns)
            QSKIP(qPrintable(m_bus.why()));
        KeyringAgent agent(nullptr);
        KeyringPrompter prompter(&agent);
        QSignalSpy ready(&prompter, &KeyringPrompter::ready);
        prompter.start();
        QVERIFY(ready.wait());

        Program program;
        QVERIFY(program.open());
        gcr_prompt_set_message(program.prompt, "Store passwords unencrypted?");
        program.askConfirmation();
        QTRY_VERIFY(agent.asking());
        QCOMPARE(agent.kind(), KeyringAgent::Confirmation);
        QCOMPARE(agent.title(), u"Store passwords unencrypted?"_s);
        QCOMPARE(agent.message(), QString());
        agent.answer({}, false);
        QTRY_VERIFY(program.answered);
        QVERIFY(program.given);

        gcr_prompt_set_password_new(program.prompt, TRUE);
        program.askPassword();
        QTRY_VERIFY(!agent.checking());
        QCOMPARE(agent.kind(), KeyringAgent::NewPassword);
        agent.cancel();
        QVERIFY(!agent.asking());
        QTRY_VERIFY(program.answered);
        QVERIFY(!program.given);
    }

    // The program stops waiting, or ends.
    void theProgramGoes()
    {
        if (!m_busRuns)
            QSKIP(qPrintable(m_bus.why()));
        KeyringAgent agent(nullptr);
        KeyringPrompter prompter(&agent);
        QSignalSpy ready(&prompter, &KeyringPrompter::ready);
        prompter.start();
        QVERIFY(ready.wait());

        Program program;
        QVERIFY(program.open());
        program.askPassword();
        QTRY_VERIFY(agent.asking());
        program.stopWaiting();
        QTRY_VERIFY(program.answered);
        program.close();
        QTRY_VERIFY(!agent.asking());

        // Put away while the program checks: it hears of it.
        Program other;
        QVERIFY(other.open());
        other.askPassword();
        QTRY_VERIFY(agent.asking());
        agent.answer(u"x"_s, false);
        QTRY_VERIFY(other.answered);
        agent.cancel();
        QVERIFY(!agent.asking());
        other.askPassword();
        QTRY_VERIFY(other.answered);
        QVERIFY(!other.given);
        QVERIFY(!agent.asking());
    }

    // gnome-keyring itself, whose login keyring was locked: a wrong password,
    // then the right one.
    void gnomeKeyring()
    {
        if (!m_busRuns)
            QSKIP(qPrintable(m_bus.why()));
        const QString program = QStandardPaths::findExecutable(u"gnome-keyring-daemon"_s);
        if (program.isEmpty())
            QSKIP("gnome-keyring is not installed");
        KeyringAgent agent(nullptr);
        KeyringPrompter prompter(&agent);
        QSignalSpy ready(&prompter, &KeyringPrompter::ready);
        QSignalSpy wrong(&agent, &KeyringAgent::wrong);
        prompter.start();
        QVERIFY(ready.wait());

        QTemporaryDir home;
        QVERIFY(home.isValid());
        QDir(home.path()).mkdir(u"run"_s);
        QProcess daemon;
        QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"HOME"_s, home.path());
        environment.insert(u"XDG_DATA_HOME"_s, home.filePath(u"data"_s));
        environment.insert(u"XDG_CONFIG_HOME"_s, home.filePath(u"config"_s));
        environment.insert(u"XDG_CACHE_HOME"_s, home.filePath(u"cache"_s));
        environment.insert(u"XDG_RUNTIME_DIR"_s, home.filePath(u"run"_s));
        environment.insert(u"DBUS_SESSION_BUS_ADDRESS"_s, m_bus.address());
        daemon.setProcessEnvironment(environment);
        daemon.setStandardOutputFile(home.filePath(u"log"_s));
        daemon.setStandardErrorFile(home.filePath(u"log"_s), QIODevice::Append);
        // As the login does it: the keyring is made with this password.
        daemon.start(program, {u"--foreground"_s, u"--unlock"_s, u"--components=secrets"_s,
                               u"--control-directory="_s + home.filePath(u"run"_s)});
        QVERIFY(daemon.waitForStarted());
        daemon.write("right one");
        daemon.closeWriteChannel();

        QDBusConnection bus = QDBusConnection::connectToBus(m_bus.address(), u"keyring test"_s);
        const QDBusObjectPath login(u"/org/freedesktop/secrets/collection/login"_s);
        const auto locked = [&] {
            QDBusInterface collection(u"org.freedesktop.secrets"_s, login.path(), u"org.freedesktop.Secret.Collection"_s, bus);
            return collection.property("Locked");
        };
        QTRY_VERIFY_WITH_TIMEOUT(locked().isValid() && !locked().toBool(), 10000);
        QDBusInterface service(u"org.freedesktop.secrets"_s, u"/org/freedesktop/secrets"_s,
                               u"org.freedesktop.Secret.Service"_s, bus);
        const QList<QDBusObjectPath> collections{login};
        QVERIFY(service.call(u"Lock"_s, QVariant::fromValue(collections)).type() == QDBusMessage::ReplyMessage);
        QVERIFY(locked().toBool());
        const QDBusMessage unlock = service.call(u"Unlock"_s, QVariant::fromValue(collections));
        QCOMPARE(unlock.type(), QDBusMessage::ReplyMessage);
        const QString path = unlock.arguments().at(1).value<QDBusObjectPath>().path();
        QVERIFY(path.size() > 1);
        QDBusInterface prompt(u"org.freedesktop.secrets"_s, path, u"org.freedesktop.Secret.Prompt"_s, bus);
        prompt.asyncCall(u"Prompt"_s, QString());

        QTRY_VERIFY(agent.asking());
        QCOMPARE(agent.kind(), KeyringAgent::Password);
        QCOMPARE(agent.title(), u"Unlock Saved Passwords"_s);
        QCOMPARE(agent.message(), u"An app wants to use the passwords saved on this computer."_s);
        agent.answer(u"wrong one"_s, false);
        QTRY_COMPARE(wrong.size(), 1);
        QVERIFY(!agent.problem().isEmpty());
        QVERIFY(locked().toBool());
        agent.answer(u"right one"_s, false);
        QTRY_VERIFY(!agent.asking());
        QTRY_VERIFY(!locked().toBool());

        daemon.terminate();
        if (!daemon.waitForFinished(3000))
            daemon.kill();
        daemon.waitForFinished(1000);
    }
};

QTEST_GUILESS_MAIN(TestKeyring)
#include "tst_keyring.moc"

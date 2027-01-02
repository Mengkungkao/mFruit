// Asking for what opens the saved passwords: KeyringAgent on its own, then as
// a program asks it over D-Bus with GNOME's library, and as gnome-keyring
// does when its login keyring is locked; with a stand-in for mfruitos-system,
// which has the key for who has a passcode. All on buses and in a home of the
// test's own.
#define GCR_API_SUBJECT_TO_CHANGE
#include <gcr/gcr.h>

#include "keyringagent.h"
#include "keyringprompter.h"
#include "testbus.h"

#include <QDBusContext>
#include <QDBusInterface>
#include <QDBusObjectPath>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include <unistd.h>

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

const QString keyOfTests = u"0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"_s;
} // namespace

// mfruitos-system: the passcode is 123456, and the password "right one".
class FakeSystem : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.System1.Passcode")

public:
    QStringList asked;
    // What it says to anything, if it is not empty.
    QString says;
    bool fails = false;

public Q_SLOTS:
    QString Open(const QString &secret, QString &key)
    {
        asked << secret;
        if (fails) {
            sendErrorReply(u"org.freedesktop.DBus.Error.Failed"_s, u"no card"_s);
            return {};
        }
        const bool right = secret == u"123456"_s || secret == u"right one"_s;
        key = says.isEmpty() && right ? keyOfTests : QString();
        return !says.isEmpty() ? says : right ? u"right"_s : u"wrong"_s;
    }
};

class TestKeyring : public QObject
{
    Q_OBJECT

private:
    TestBus m_bus{TestBus::Session};
    bool m_busRuns = false;
    TestBus m_systemBus{TestBus::System};
    bool m_systemRuns = false;
    FakeSystem m_system;
    QTemporaryDir m_files;

    // What mfruitos-system has for this person: the passcode, the key, and
    // that the passcode was wrong too often.
    void keep(bool passcode, bool key, bool spent = false)
    {
        const QString file = m_files.filePath(QString::number(getuid()));
        const std::pair<QString, bool> all[] = {{file, passcode}, {file + u".keyring"_s, key}, {file + u".password"_s, spent}};
        for (const auto &[name, there] : all) {
            QFile::remove(name);
            QFile made(name);
            if (there)
                QVERIFY(made.open(QIODevice::WriteOnly));
        }
    }

private Q_SLOTS:
    void initTestCase()
    {
        TestBus::isolate();
        m_busRuns = m_bus.start();
        m_systemRuns = m_systemBus.start();
        KeyringKey::folder = m_files.path();
        if (!m_systemRuns)
            return;
        QDBusConnection bus = QDBusConnection::connectToBus(m_systemBus.address(), u"mfruitos-system"_s);
        QVERIFY(bus.registerObject(u"/org/mfruitos/System1"_s, &m_system, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(u"org.mfruitos.System1"_s));
    }

    void init()
    {
        keep(false, false);
        m_system.asked.clear();
        m_system.says.clear();
        m_system.fails = false;
    }

    // Who has a passcode: the program gets the key, for either of them, and
    // hears nothing of a wrong one.
    void withAPasscode()
    {
        if (!m_systemRuns)
            QSKIP(qPrintable(m_systemBus.why()));
        keep(true, true);
        KeyringAgent agent(nullptr);
        QSignalSpy wrong(&agent, &KeyringAgent::wrong);
        QList<QByteArray> got;
        const auto reply = [&](const KeyringAgent::Answer &answer) {
            got << (answer.given ? QByteArray(answer.secret.constData(), answer.secret.size()) : QByteArray("-"));
        };
        agent.ask({.login = true}, reply, {});
        QVERIFY(agent.takesPasscode());
        agent.answer(u"111111"_s, false, true);
        QVERIFY(agent.checking());
        QTRY_COMPARE(wrong.size(), 1);
        QCOMPARE(agent.problem(), u"Wrong passcode. Try again."_s);
        QVERIFY(!agent.checking() && agent.asking() && got.isEmpty());
        agent.answer(u"wrong one"_s, false);
        QTRY_COMPARE(wrong.size(), 2);
        QCOMPARE(agent.problem(), u"Wrong password. Try again."_s);
        for (const QString &secret : {u"123456"_s, u"right one"_s}) {
            agent.answer(secret, true, secret == u"123456"_s);
            QTRY_COMPARE(got.size(), 1);
            QCOMPARE(got.takeFirst(), keyOfTests.toLatin1());
            QVERIFY(agent.checking());
            agent.finish();
            agent.ask({.login = true}, reply, {});
        }
        QCOMPARE(m_system.asked, QStringList({u"111111"_s, u"wrong one"_s, u"123456"_s, u"right one"_s}));

        // It has to wait, which the screen sees for itself; then it was wrong
        // too often.
        m_system.says = u"wait"_s;
        agent.answer(u"123456"_s, false, true);
        QTRY_COMPARE(wrong.size(), 3);
        QCOMPARE(agent.problem(), QString());
        QVERIFY(agent.takesPasscode());
        keep(true, true, true);
        m_system.says = u"password"_s;
        agent.answer(u"123456"_s, false, true);
        QTRY_COMPARE(wrong.size(), 4);
        QCOMPARE(agent.problem(), u"Wrong too often. Enter your password."_s);
        QVERIFY(!agent.takesPasscode());

        // Put away while mfruitos-system looks: its answer comes too late.
        m_system.says.clear();
        agent.answer(u"right one"_s, false);
        agent.cancel();
        QVERIFY(!agent.asking());
        QCOMPARE(got, QList<QByteArray>{"-"});
        QTRY_COMPARE(m_system.asked.size(), 7);
        QTest::qWait(50);
        QCOMPARE(got.size(), 1);
    }

    // What was typed goes to the program as it is.
    void withoutAKey()
    {
        if (!m_systemRuns)
            QSKIP(qPrintable(m_systemBus.why()));
        KeyringAgent agent(nullptr);
        QList<QByteArray> got;
        const auto reply = [&](const KeyringAgent::Answer &answer) {
            got << QByteArray(answer.secret.constData(), answer.secret.size());
        };
        // A passcode from before it opened them; and other secrets than the
        // login's.
        keep(true, false);
        agent.ask({.login = true}, reply, {});
        QVERIFY(!agent.takesPasscode());
        agent.answer(u"abc"_s, false);
        agent.finish();
        keep(true, true);
        agent.ask({}, reply, {});
        QVERIFY(!agent.takesPasscode());
        agent.answer(u"def"_s, false);
        agent.finish();
        QCOMPARE(got, QList<QByteArray>({"abc", "def"}));
        QVERIFY(m_system.asked.isEmpty());
        // The keyring does not have the key, or nobody knows.
        m_system.says = u"none"_s;
        agent.ask({.login = true}, reply, {});
        agent.answer(u"ghi"_s, false);
        QTRY_COMPARE(got.size(), 3);
        agent.finish();
        m_system.fails = true;
        agent.ask({.login = true}, reply, {});
        agent.answer(u"jkl"_s, false);
        QTRY_COMPARE(got.size(), 4);
        QCOMPARE(got.mid(2), QList<QByteArray>({"ghi", "jkl"}));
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
    // then the right one; and with a key, the passcode.
    void gnomeKeyring_data()
    {
        QTest::addColumn<bool>("passcode");
        QTest::newRow("password") << false;
        QTest::newRow("passcode") << true;
    }
    void gnomeKeyring()
    {
        QFETCH(const bool, passcode);
        if (passcode && !m_systemRuns)
            QSKIP(qPrintable(m_systemBus.why()));
        keep(passcode, passcode);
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
        daemon.write(passcode ? keyOfTests.toLatin1() : QByteArray("right one"));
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
        QCOMPARE(agent.takesPasscode(), passcode);
        agent.answer(passcode ? u"654321"_s : u"wrong one"_s, false, passcode);
        QTRY_COMPARE(wrong.size(), 1);
        QVERIFY(!agent.problem().isEmpty());
        QVERIFY(locked().toBool());
        agent.answer(passcode ? u"123456"_s : u"right one"_s, false, passcode);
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

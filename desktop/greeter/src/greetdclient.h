// GreetdClient: talks to greetd over its socket (greetd-ipc(7)) to log a user
// in and start their session. QML sees it as a type of MFruit.Greeter:
//
//     GreetdClient {
//         id: greetd
//         onPromptChanged: ...                 // "Password:", ask the user
//         onLoginFailed: reason => ...         // wrong password: try again
//         onSessionStarted: Qt.quit()          // greetd starts the session
//     }
//     greetd.login("alice"); ... greetd.respond(passwordField.text)
//
// A login goes: login(user) sends create_session; greetd answers with
// prompts (a secret one is the password), each answered with respond(); when
// greetd reports success the client asks it to start sessionCommand, and the
// greeter quits. A wrong answer ends in loginFailed and the client cancels the
// attempt, ready for the next one. It never stores what was typed.
#pragma once

#include <QByteArray>
#include <QLocalSocket>
#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class QJsonObject;

class GreetdClient : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // The socket greetd made for this greeter: $GREETD_SOCK unless set.
    Q_PROPERTY(QString socketPath READ socketPath WRITE setSocketPath NOTIFY socketPathChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    // The question greetd asks now ("Password:") and whether to hide the answer.
    Q_PROPERTY(QString prompt READ prompt NOTIFY promptChanged)
    Q_PROPERTY(bool promptSecret READ promptSecret NOTIFY promptChanged)
    // The last note from PAM or greetd for the user, such as an expired password.
    Q_PROPERTY(QString message READ message NOTIFY messageChanged)
    // What greetd runs once the user is in, and the variables it adds.
    Q_PROPERTY(QStringList sessionCommand READ sessionCommand WRITE setSessionCommand NOTIFY sessionCommandChanged)
    Q_PROPERTY(QStringList sessionEnvironment READ sessionEnvironment WRITE setSessionEnvironment NOTIFY sessionEnvironmentChanged)

public:
    enum State {
        Idle, // nothing under way: login() starts
        Authenticating, // waiting for greetd
        Prompting, // greetd asked a question: respond() answers
        Starting, // the user is in; waiting for greetd to accept the session
        Started, // greetd starts the session once the greeter exits
        Failed, // greetd cannot be reached, or refused the session
    };
    Q_ENUM(State)

    explicit GreetdClient(QObject *parent = nullptr);

    QString socketPath() const { return m_socketPath; }
    void setSocketPath(const QString &path);
    State state() const { return m_state; }
    QString prompt() const { return m_prompt; }
    bool promptSecret() const { return m_promptSecret; }
    QString message() const { return m_message; }
    QStringList sessionCommand() const { return m_sessionCommand; }
    void setSessionCommand(const QStringList &command);
    QStringList sessionEnvironment() const { return m_sessionEnvironment; }
    void setSessionEnvironment(const QStringList &environment);

    Q_INVOKABLE void login(const QString &username);
    Q_INVOKABLE void respond(const QString &answer);
    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void socketPathChanged();
    void stateChanged();
    void promptChanged();
    void messageChanged();
    void sessionCommandChanged();
    void sessionEnvironmentChanged();
    // The answers were wrong, or the user is unknown. reason is greetd's.
    void loginFailed(const QString &reason);
    // greetd accepted the session: the greeter should quit now.
    void sessionStarted();

private:
    void setState(State state);
    void setPrompt(const QString &prompt, bool secret);
    void setMessage(const QString &message);
    void send(const QJsonObject &request);
    void readReplies();
    void handleReply(const QJsonObject &reply);
    void fail(const QString &why);

    QLocalSocket m_socket;
    QByteArray m_buffer;
    QString m_socketPath;
    State m_state = Idle;
    QString m_prompt;
    bool m_promptSecret = false;
    QString m_message;
    QStringList m_sessionCommand;
    QStringList m_sessionEnvironment;
    bool m_cancelling = false;
    int m_outstanding = 0; // requests sent that greetd has not answered yet
    QString m_pendingUser;
};

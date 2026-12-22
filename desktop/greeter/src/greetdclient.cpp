#include "greetdclient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <cstring>

GreetdClient::GreetdClient(QObject *parent)
    : QObject(parent)
    , m_socketPath(qEnvironmentVariable("GREETD_SOCK"))
    , m_sessionCommand{QStringLiteral("mfruitos-session")}
    , m_sessionEnvironment{QStringLiteral("XDG_SESSION_TYPE=wayland"),
                           QStringLiteral("XDG_SESSION_DESKTOP=mfruitos"),
                           QStringLiteral("XDG_CURRENT_DESKTOP=mFruit:wlroots")}
{
    connect(&m_socket, &QLocalSocket::readyRead, this, &GreetdClient::readReplies);
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        if (!m_pendingUser.isEmpty()) {
            send({{QStringLiteral("type"), QStringLiteral("create_session")},
                  {QStringLiteral("username"), m_pendingUser}});
            m_pendingUser.clear();
        }
    });
    connect(&m_socket, &QLocalSocket::errorOccurred, this, [this](QLocalSocket::LocalSocketError) {
        if (m_state != Idle && m_state != Started && m_state != Failed)
            fail(tr("Cannot reach the login service: %1").arg(m_socket.errorString()));
    });
}

void GreetdClient::setSocketPath(const QString &path)
{
    if (path == m_socketPath)
        return;
    m_socket.abort();
    m_buffer.clear();
    m_outstanding = 0;
    m_cancelling = false;
    m_socketPath = path;
    Q_EMIT socketPathChanged();
    setState(Idle);
}

void GreetdClient::setSessionCommand(const QStringList &command)
{
    if (command == m_sessionCommand)
        return;
    m_sessionCommand = command;
    Q_EMIT sessionCommandChanged();
}

void GreetdClient::setSessionEnvironment(const QStringList &environment)
{
    if (environment == m_sessionEnvironment)
        return;
    m_sessionEnvironment = environment;
    Q_EMIT sessionEnvironmentChanged();
}

void GreetdClient::login(const QString &username)
{
    if (m_state != Idle && m_state != Failed) {
        qWarning("GreetdClient: a login is already under way");
        return;
    }
    setMessage(QString());
    setPrompt(QString(), false);
    if (m_socketPath.isEmpty()) {
        fail(tr("The login service is not running (GREETD_SOCK is not set)"));
        return;
    }
    setState(Authenticating);
    if (m_socket.state() == QLocalSocket::ConnectedState) {
        send({{QStringLiteral("type"), QStringLiteral("create_session")},
              {QStringLiteral("username"), username}});
        return;
    }
    m_pendingUser = username;
    if (m_socket.state() == QLocalSocket::UnconnectedState)
        m_socket.connectToServer(m_socketPath);
}

void GreetdClient::respond(const QString &answer)
{
    if (m_state != Prompting) {
        qWarning("GreetdClient: nothing to answer");
        return;
    }
    setPrompt(QString(), false);
    setState(Authenticating);
    send({{QStringLiteral("type"), QStringLiteral("post_auth_message_response")},
          {QStringLiteral("response"), answer}});
}

void GreetdClient::cancel()
{
    if (m_cancelling || m_state == Idle || m_state == Failed || m_state == Started)
        return;
    if (m_socket.state() != QLocalSocket::ConnectedState) {
        m_pendingUser.clear();
        m_socket.abort();
        setPrompt(QString(), false);
        setState(Idle);
        return;
    }
    m_cancelling = true;
    send({{QStringLiteral("type"), QStringLiteral("cancel_session")}});
}

void GreetdClient::setState(State state)
{
    if (state == m_state)
        return;
    m_state = state;
    Q_EMIT stateChanged();
}

void GreetdClient::setPrompt(const QString &prompt, bool secret)
{
    if (prompt == m_prompt && secret == m_promptSecret)
        return;
    m_prompt = prompt;
    m_promptSecret = secret;
    Q_EMIT promptChanged();
}

void GreetdClient::setMessage(const QString &message)
{
    if (message == m_message)
        return;
    m_message = message;
    Q_EMIT messageChanged();
}

// <payload length, 32 bits in this machine's byte order><payload, JSON>
void GreetdClient::send(const QJsonObject &request)
{
    QByteArray payload = QJsonDocument(request).toJson(QJsonDocument::Compact);
    const quint32 length = quint32(payload.size());
    char header[sizeof length];
    std::memcpy(header, &length, sizeof length);
    m_socket.write(header, sizeof header);
    m_socket.write(payload);
    m_socket.flush();
    // The payload may hold the password: do not leave it in freed memory.
    payload.fill('\0');
    ++m_outstanding;
}

void GreetdClient::readReplies()
{
    m_buffer.append(m_socket.readAll());
    quint32 length = 0;
    while (m_buffer.size() >= qsizetype(sizeof length)) {
        std::memcpy(&length, m_buffer.constData(), sizeof length);
        if (length > 1024 * 1024) {
            fail(tr("The login service sent a message that is too long"));
            return;
        }
        if (m_buffer.size() < qsizetype(sizeof length + length))
            return;
        const QByteArray payload = m_buffer.mid(sizeof length, length);
        m_buffer.remove(0, sizeof length + length);
        QJsonParseError error;
        const QJsonDocument reply = QJsonDocument::fromJson(payload, &error);
        if (error.error != QJsonParseError::NoError || !reply.isObject()) {
            fail(tr("The login service sent something unreadable"));
            return;
        }
        if (m_outstanding > 0)
            --m_outstanding;
        if (m_cancelling) {
            // Replies to what was sent before cancel_session, then its own.
            if (m_outstanding == 0) {
                m_cancelling = false;
                setPrompt(QString(), false);
                setState(Idle);
            }
            continue;
        }
        handleReply(reply.object());
        if (m_state == Failed)
            return;
    }
}

void GreetdClient::handleReply(const QJsonObject &reply)
{
    const QString type = reply.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("auth_message")) {
        const QString kind = reply.value(QStringLiteral("auth_message_type")).toString();
        const QString text = reply.value(QStringLiteral("auth_message")).toString();
        if (kind == QLatin1String("secret") || kind == QLatin1String("visible")) {
            setPrompt(text, kind == QLatin1String("secret"));
            setState(Prompting);
        } else {
            // info or error: show it; greetd wants an answer with no response.
            setMessage(text.trimmed());
            send({{QStringLiteral("type"), QStringLiteral("post_auth_message_response")}});
        }
    } else if (type == QLatin1String("success")) {
        if (m_state == Starting) {
            setState(Started);
            Q_EMIT sessionStarted();
        } else {
            setState(Starting);
            send({{QStringLiteral("type"), QStringLiteral("start_session")},
                  {QStringLiteral("cmd"), QJsonArray::fromStringList(m_sessionCommand)},
                  {QStringLiteral("env"), QJsonArray::fromStringList(m_sessionEnvironment)}});
        }
    } else if (type == QLatin1String("error")) {
        const QString description = reply.value(QStringLiteral("description")).toString();
        if (reply.value(QStringLiteral("error_type")).toString() == QLatin1String("auth_error"))
            Q_EMIT loginFailed(description);
        else
            setMessage(description);
        // The attempt is over; cancel it so the next login starts afresh.
        m_cancelling = true;
        send({{QStringLiteral("type"), QStringLiteral("cancel_session")}});
    } else {
        fail(tr("The login service sent an unknown reply: %1").arg(type));
    }
}

void GreetdClient::fail(const QString &why)
{
    m_socket.abort();
    m_buffer.clear();
    m_outstanding = 0;
    m_cancelling = false;
    m_pendingUser.clear();
    setPrompt(QString(), false);
    setMessage(why);
    setState(Failed);
}

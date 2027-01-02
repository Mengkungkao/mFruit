#include "keyringagent.h"
#include "logging.h"

#include <cstring>
#include <strings.h>

using namespace Qt::StringLiterals;

KeyringAgent::KeyringAgent(QObject *parent)
    : QObject(parent)
{
}

void KeyringAgent::ask(const KeyringQuestion &question, const Reply &reply, const std::function<void()> &gone)
{
    const bool again = m_checking;
    if (!asking()) {
        m_request = ++m_lastRequest;
        qCInfo(lcKeyring) << "keyring: asked for" << Kind(question.kind);
    }
    m_question = question;
    m_reply = reply;
    m_gone = gone;
    m_checking = false;
    Q_EMIT changed();
    // Without a warning it is the next step, such as a new password after
    // the old one.
    if (again && !question.warning.isEmpty())
        Q_EMIT wrong();
}

void KeyringAgent::send(const Answer &answer)
{
    const Reply reply = std::exchange(m_reply, {});
    if (reply)
        reply(answer);
}

void KeyringAgent::answer(const QString &text, bool choiceChosen)
{
    if (!m_reply || m_checking)
        return;
    m_checking = true;
    m_question.warning.clear();
    m_question.choiceChosen = choiceChosen;
    Answer answer{true, m_question.kind == KeyringQuestion::Confirmation ? QByteArray() : text.toUtf8(), choiceChosen};
    Q_EMIT changed();
    send(answer);
    explicit_bzero(answer.secret.data(), size_t(answer.secret.size()));
}

void KeyringAgent::cancel()
{
    if (!asking())
        return;
    if (m_checking) {
        // No answer is waited for: whoever asked is told to stop.
        const auto gone = std::exchange(m_gone, {});
        finish();
        if (gone)
            gone();
        return;
    }
    qCInfo(lcKeyring) << "keyring: put away";
    // It goes at once, though the program may take a moment to say so.
    const Reply reply = std::exchange(m_reply, {});
    finish();
    if (reply)
        reply({});
}

void KeyringAgent::withdraw()
{
    m_reply = {};
    finish();
}

void KeyringAgent::finish()
{
    if (!asking())
        return;
    if (m_checking)
        qCInfo(lcKeyring) << "keyring: answered";
    m_reply = {};
    m_gone = {};
    m_question = {};
    m_checking = false;
    m_request = 0;
    Q_EMIT changed();
}

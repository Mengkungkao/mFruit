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
    lookForPasscode();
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

void KeyringAgent::lookForPasscode()
{
    m_takesPasscode = m_question.login && m_key.withPasscode();
}

void KeyringAgent::give(QByteArray secret)
{
    // The only one of it, to be overwritten.
    Answer answer{true, std::move(secret), m_question.choiceChosen};
    send(answer);
    explicit_bzero(answer.secret.data(), size_t(answer.secret.size()));
}

void KeyringAgent::refuse(const QString &why)
{
    m_checking = false;
    m_question.warning = why;
    lookForPasscode();
    Q_EMIT changed();
    Q_EMIT wrong();
}

void KeyringAgent::answer(const QString &text, bool choiceChosen, bool passcode)
{
    if (!m_reply || m_checking)
        return;
    m_checking = true;
    m_question.warning.clear();
    m_question.choiceChosen = choiceChosen;
    Q_EMIT changed();
    if (!m_question.login || !m_key.kept()) {
        give(m_question.kind == KeyringQuestion::Confirmation ? QByteArray() : text.toUtf8());
        return;
    }
    // The program goes on waiting until it is right.
    m_key.open(text, this, [this, attempt = ++m_attempt, text, passcode](KeyringKey::Said said, const QByteArray &key) {
        // Put away meanwhile.
        if (attempt != m_attempt)
            return;
        qCInfo(lcKeyring) << "keyring: mfruitos-system says" << said;
        if (said == KeyringKey::Right)
            give(QByteArray(key.constData(), key.size()));
        else if (said == KeyringKey::AsTyped)
            give(text.toUtf8());
        else if (!passcode)
            refuse(tr("Wrong password. Try again."));
        else if (said == KeyringKey::NeedsPassword)
            refuse(tr("Wrong too often. Enter your password."));
        else
            refuse(said == KeyringKey::Waits ? QString() : tr("Wrong passcode. Try again."));
    });
}

void KeyringAgent::cancel()
{
    if (!asking())
        return;
    if (m_checking && !m_reply) {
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
    m_takesPasscode = false;
    m_request = 0;
    ++m_attempt;
    Q_EMIT changed();
}

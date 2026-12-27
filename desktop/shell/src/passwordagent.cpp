#include "passwordagent.h"
#include "logging.h"

#include <QRegularExpression>
#include <QVariantMap>

#include <cstring>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {
// What PAM asks, as the prompt shows it: "" for a password, else the
// question without its colon.
QString shown(const QString &question)
{
    QString text = question.trimmed();
    while (text.endsWith(u':'))
        text = text.chopped(1).trimmed();
    return text.compare(u"password"_s, Qt::CaseInsensitive) == 0 ? QString() : text;
}
} // namespace

PasswordAgent::PasswordAgent(QObject *parent)
    : QObject(parent)
{
}

PasswordAgent::~PasswordAgent()
{
    delete m_check;
}

QString PasswordAgent::message() const
{
    return asking() ? m_waiting.constFirst().request.message : QString();
}

QVariantList PasswordAgent::people() const
{
    QVariantList out;
    if (!asking())
        return out;
    for (const PasswordRequest::Person &person : m_waiting.constFirst().request.people) {
        const QString realName = person.realName.isEmpty() ? person.name : person.realName;
        out.append(QVariantMap{{u"name"_s, person.name}, {u"realName"_s, realName}, {u"initials"_s, initials(realName)}});
    }
    return out;
}

QString PasswordAgent::initials(const QString &realName)
{
    static const QRegularExpression spaces(u"\\s+"_s);
    QString letters;
    for (const QString &word : realName.split(spaces, Qt::SkipEmptyParts)) {
        if (letters.size() == 2)
            break;
        letters.append(word.at(0).toUpper());
    }
    return letters.isEmpty() ? u"?"_s : letters;
}

int PasswordAgent::begin(const PasswordRequest &request)
{
    m_waiting.append({++m_lastId, request});
    qCInfo(lcPassword).noquote() << "password: asked for" << request.action;
    if (m_waiting.size() == 1)
        show();
    return m_lastId;
}

// Asks about the first request that waits, from the start.
void PasswordAgent::show()
{
    m_person = 0;
    m_problem.clear();
    if (asking()) {
        // The person at the screen, if their own password will do.
        const QList<PasswordRequest::Person> &people = m_waiting.constFirst().request.people;
        for (int i = 0; i < people.size(); ++i) {
            if (people.at(i).uid == getuid())
                m_person = i;
        }
        startCheck();
    }
    Q_EMIT changed();
}

void PasswordAgent::startCheck()
{
    dropCheck();
    const PasswordRequest &request = m_waiting.constFirst().request;
    m_check = request.check(request.people.value(m_person));
    if (!m_check)
        return;
    connect(m_check, &PasswordCheck::asked, this, &PasswordAgent::onAsked);
    connect(m_check, &PasswordCheck::said, this, &PasswordAgent::onSaid);
    connect(m_check, &PasswordCheck::finished, this, &PasswordAgent::onFinished);
    m_check->start();
}

// Forgets the check, which may be the one that is calling.
void PasswordAgent::dropCheck()
{
    if (m_check) {
        m_check->disconnect(this);
        m_check->deleteLater();
        m_check = nullptr;
    }
    m_asked = false;
    m_answered = false;
    m_question.clear();
    m_answerVisible = false;
    m_said.clear();
}

void PasswordAgent::answer(const QString &text)
{
    if (!asking() || m_checking)
        return;
    m_problem.clear();
    m_checking = true;
    QString typed = text;
    if (m_asked) {
        send(typed);
    } else {
        // Sent as soon as the check asks.
        m_early = true;
        m_earlyText = typed;
        // The last one ended without asking: once more.
        if (!m_check)
            startCheck();
    }
    Q_EMIT changed();
}

void PasswordAgent::send(QString &text)
{
    m_asked = false;
    m_answered = true;
    QByteArray bytes = text.toUtf8();
    m_check->answer(bytes);
    explicit_bzero(bytes.data(), size_t(bytes.size()));
    text.clear();
}

void PasswordAgent::onAsked(const QString &question, bool visible)
{
    m_asked = true;
    m_question = shown(question);
    m_answerVisible = visible;
    if (m_early) {
        m_early = false;
        send(m_earlyText);
    } else {
        // Another question after an answer: the person's turn again.
        m_checking = false;
    }
    Q_EMIT changed();
}

void PasswordAgent::onSaid(const QString &text, bool problem)
{
    if (problem)
        m_said = text.trimmed();
}

void PasswordAgent::onFinished(bool right)
{
    if (right) {
        conclude(true);
        return;
    }
    const bool answered = m_answered;
    const QString said = m_said;
    m_checking = false;
    m_early = false;
    m_earlyText.clear();
    if (answered) {
        m_problem = said.isEmpty() ? tr("That password did not work. Try again.") : said;
        startCheck();
        Q_EMIT changed();
        Q_EMIT wrong();
        return;
    }
    // It ended without asking: starting it again by itself could go on for
    // ever.
    qCWarning(lcPassword).noquote() << "password: cannot be checked" << said;
    dropCheck();
    m_problem = said.isEmpty() ? tr("The password cannot be checked now.") : said;
    Q_EMIT changed();
}

void PasswordAgent::choose(int person)
{
    if (!asking() || m_checking || person == m_person || person < 0
        || person >= m_waiting.constFirst().request.people.size())
        return;
    m_person = person;
    m_problem.clear();
    startCheck();
    Q_EMIT changed();
}

void PasswordAgent::cancel()
{
    if (asking())
        conclude(false);
}

void PasswordAgent::withdraw(int id)
{
    for (qsizetype i = 0; i < m_waiting.size(); ++i) {
        if (m_waiting.at(i).id != id)
            continue;
        if (i == 0) {
            conclude(false);
        } else {
            const auto done = m_waiting.takeAt(i).request.done;
            done(false);
        }
        return;
    }
}

// The first request is over; the next one, if any, is asked about.
void PasswordAgent::conclude(bool allowed)
{
    dropCheck();
    m_checking = false;
    m_early = false;
    m_earlyText.clear();
    const PasswordRequest request = m_waiting.takeFirst().request;
    qCInfo(lcPassword).noquote() << "password:" << (allowed ? "given for" : "not given for") << request.action;
    request.done(allowed);
    show();
}

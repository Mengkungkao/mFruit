#include "passwordchange.h"

#include "logging.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

QString PasswordChange::program = u"/usr/bin/passwd"_s;

PasswordChange::PasswordChange(QObject *parent)
    : QObject(parent)
{
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert(u"LC_ALL"_s, u"C"_s);
    m_passwd.setProcessEnvironment(environment);
    m_passwd.setProcessChannelMode(QProcess::MergedChannels);
    connect(&m_passwd, &QProcess::readyRead, this, &PasswordChange::read);
    connect(&m_passwd, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            end(u"The password could not be changed: passwd does not start."_s);
    });
    connect(&m_passwd, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        read();
        if (status == QProcess::NormalExit && code == 0 && m_answered == 3)
            end({});
        else
            end(m_answered <= 1 ? u"That was not your password."_s : inWords(m_said));
    });
}

PasswordChange::~PasswordChange()
{
    m_passwd.disconnect(this);
    if (m_passwd.state() != QProcess::NotRunning) {
        m_passwd.kill();
        m_passwd.waitForFinished(1000);
    }
}

void PasswordChange::start(const QString &old, const QString &fresh)
{
    m_old = old.toUtf8();
    m_fresh = fresh.toUtf8();
    m_said.clear();
    m_answered = 0;
    m_over = false;
    m_passwd.start(program, QStringList());
}

// Each question ends with "password: ": the old one, the new one and the new
// one again. Another after that is the new one refused.
void PasswordChange::read()
{
    m_said += QString::fromUtf8(m_passwd.readAll());
    static const QRegularExpression question(u"password:\\s*$"_s, QRegularExpression::CaseInsensitiveOption);
    if (m_over || !m_said.contains(question))
        return;
    const bool again = m_said.contains(u"Retype"_s, Qt::CaseInsensitive);
    if (m_answered == 3 || (m_answered == 2 && !again)) {
        const QString problem = inWords(m_said);
        end(problem);
        m_passwd.kill();
        return;
    }
    m_passwd.write((m_answered == 0 ? m_old : m_fresh) + '\n');
    ++m_answered;
    m_said.clear();
}

void PasswordChange::end(const QString &problem)
{
    if (m_over)
        return;
    m_over = true;
    m_old.fill('\0');
    m_fresh.fill('\0');
    if (problem.isEmpty())
        qCDebug(lcSettings) << "password: changed";
    else
        qCWarning(lcSettings).noquote() << "password: not changed after" << m_answered << "answers -" << problem;
    Q_EMIT finished(problem);
}

QString PasswordChange::inWords(const QString &everything)
{
    // passwd ends so whatever was wrong; PAM's "Password unchanged" is another.
    QString said = everything;
    said.remove(u"passwd: password unchanged"_s);
    const auto says = [&said](QLatin1StringView words) { return said.contains(words, Qt::CaseInsensitive); };
    if (says("unchanged"_L1) || says("same as the old"_L1))
        return u"That is the password you have."_s;
    if (says("similar"_L1) || says("rotated"_L1) || says("case changes"_L1))
        return u"The new password is too much like the old one."_s;
    if (says("longer"_L1) || says("shorter"_L1) || says("too short"_L1))
        return u"The new password is too short."_s;
    if (says("simple"_L1) || says("palindrome"_L1) || says("dictionary"_L1))
        return u"The new password is too easy to guess."_s;
    if (says("already used"_L1))
        return u"You had that password before. Choose another one."_s;
    return u"The password was not changed."_s;
}

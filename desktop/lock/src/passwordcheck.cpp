#include "passwordcheck.h"

#include "logging.h"

#include <QThread>
#include <QVariant>

PasswordCheck::PasswordCheck(Ask ask, QObject *parent)
    : QObject(parent)
    , m_ask(std::move(ask))
{
}

PasswordCheck::~PasswordCheck()
{
    if (m_thread) {
        m_thread->wait();
        delete m_thread;
    }
}

void PasswordCheck::setPasscode(Ask ask, Usable usable)
{
    m_askPasscode = std::move(ask);
    m_usable = std::move(usable);
    m_passcode = m_usable();
    Q_EMIT changed();
}

void PasswordCheck::check(QObject *field)
{
    start(field, m_ask, "password");
}

void PasswordCheck::checkPasscode(QObject *pane)
{
    if (m_passcode)
        start(pane, m_askPasscode, "passcode");
}

void PasswordCheck::start(QObject *field, const Ask &ask, const char *what)
{
    if (!field || checking() || m_done)
        return;
    QString text = field->property("text").toString();
    if (text.isEmpty())
        return;
    QMetaObject::invokeMethod(field, "clear");
    m_thread = QThread::create([this, ask, what, secret = Secret::from(text)]() mutable {
        const Answer answer = ask(secret);
        // Before the answer is told.
        secret = Secret();
        QMetaObject::invokeMethod(this, [this, answer, what] { answered(answer, what); }, Qt::QueuedConnection);
    });
    m_thread->start();
    Q_EMIT changed();
}

void PasswordCheck::answered(Answer answer, const char *what)
{
    m_thread->wait();
    delete m_thread;
    m_thread = nullptr;
    m_done = answer == Right;
    m_passcode = m_usable && m_usable();
    qCInfo(lcLock) << "lock: the" << what << "is" << (answer == Right ? "right" : answer == Wrong ? "wrong" : "not checked");
    Q_EMIT changed();
    if (answer == Right)
        Q_EMIT accepted();
    else
        Q_EMIT rejected(answer == Wrong);
}

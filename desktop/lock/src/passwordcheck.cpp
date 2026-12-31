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

void PasswordCheck::check(QObject *field)
{
    if (!field || checking() || m_done)
        return;
    QString text = field->property("text").toString();
    if (text.isEmpty())
        return;
    QMetaObject::invokeMethod(field, "clear");
    m_thread = QThread::create([this, secret = Secret::from(text)]() mutable {
        const Answer answer = m_ask(secret);
        // Before the answer is told.
        secret = Secret();
        QMetaObject::invokeMethod(this, [this, answer] { answered(answer); }, Qt::QueuedConnection);
    });
    m_thread->start();
    Q_EMIT changed();
}

void PasswordCheck::answered(Answer answer)
{
    m_thread->wait();
    delete m_thread;
    m_thread = nullptr;
    m_done = answer == Right;
    qCInfo(lcLock) << "lock: the password is" << (answer == Right ? "right" : answer == Wrong ? "wrong" : "not checked");
    Q_EMIT changed();
    if (answer == Right)
        Q_EMIT accepted();
    else
        Q_EMIT rejected(answer == Wrong);
}

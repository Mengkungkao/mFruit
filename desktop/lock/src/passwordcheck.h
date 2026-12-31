// Checks what was typed on the lock screen, one password at a time and on a
// thread of its own: PAM takes two seconds over a wrong one.
//
//     check.check(field)      takes the text out of the field
//     onAccepted              the password is right
//     onRejected(wrong)       it is not; or, with wrong false, it could not
//                             be checked
//
// What asks PAM (pam.h) is given to it; the tests give it something else.
#pragma once

#include "secret.h"

#include <QObject>
#include <QtQml/qqmlregistration.h>

#include <functional>

class QThread;

class PasswordCheck : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("mfruit-lock makes it")
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    // The password was right: the lock is going.
    Q_PROPERTY(bool done READ done NOTIFY changed)

public:
    enum Answer { Right, Wrong, Failed };
    using Ask = std::function<Answer(const Secret &)>;

    explicit PasswordCheck(Ask ask, QObject *parent = nullptr);
    ~PasswordCheck() override;

    bool checking() const { return m_thread != nullptr; }
    bool done() const { return m_done; }

    // The field has a text and clear(). An empty one asks nothing: a person
    // without a password is never locked out.
    Q_INVOKABLE void check(QObject *field);

Q_SIGNALS:
    void changed();
    void accepted();
    void rejected(bool wrong);

private:
    void answered(Answer answer);

    Ask m_ask;
    QThread *m_thread = nullptr;
    bool m_done = false;
};

// Checks what was typed on the lock screen, one password at a time and on a
// thread of its own: PAM takes two seconds over a wrong one.
//
//     check.check(field)      takes the text out of the field
//     onAccepted              the password is right
//     onRejected(wrong)       it is not; or, with wrong false, it could not
//                             be checked
//
//     check.checkPasscode(pane)  the same for a passcode (passcode.h), which the
//                             person may have beside their password
//     passcode                they have one that can be used now: not after too
//                             many wrong ones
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
    Q_PROPERTY(bool passcode READ passcode NOTIFY changed)

public:
    enum Answer { Right, Wrong, Failed };
    using Ask = std::function<Answer(const Secret &)>;

    using Usable = std::function<bool()>;

    explicit PasswordCheck(Ask ask, QObject *parent = nullptr);
    ~PasswordCheck() override;

    bool checking() const { return m_thread != nullptr; }
    bool done() const { return m_done; }
    bool passcode() const { return m_passcode; }

    // There may be a passcode: usable says whether there is now.
    void setPasscode(Ask ask, Usable usable);

    // The field has a text and clear(). An empty one asks nothing: a person
    // without a password is never locked out.
    Q_INVOKABLE void check(QObject *field);
    Q_INVOKABLE void checkPasscode(QObject *pane);

Q_SIGNALS:
    void changed();
    void accepted();
    void rejected(bool wrong);

private:
    void start(QObject *field, const Ask &ask, const char *what);
    void answered(Answer answer, const char *what);

    Ask m_ask;
    Ask m_askPasscode;
    Usable m_usable;
    bool m_passcode = false;
    QThread *m_thread = nullptr;
    bool m_done = false;
};

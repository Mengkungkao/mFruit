// Asking for what opens the saved passwords (gnome-keyring), or for another
// secret that a program asks for through GNOME's prompter: what is asked, in
// whose words, what is being checked, and what went wrong. KeyringScreen.qml
// shows it and answers. Who asks comes over D-Bus, as org.gnome.keyring.
// SystemPrompter: libgcr speaks that protocol, in which the secret is
// encrypted on its way, and KeyringPrompter hands each question on to here.
//
// Who has a passcode answers for the login's keyring with it or with their
// password: what opens that is a key, which mfruitos-system gives for either
// (KeyringKey). It is the key that the program gets then.
//
// One question is asked at a time; the others wait in libgcr. A secret is
// never logged, and is kept in memory that is not swapped to disk until the
// program has had it.
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include <functional>

#include "keyringkey.h"

class QJSEngine;
class QQmlEngine;

struct KeyringQuestion {
    enum Kind { Password, NewPassword, Confirmation };

    Kind kind = Password;
    // It is the keyring that opens with the login.
    bool login = false;
    // The program's words; the desktop's own for the login keyring.
    QString title;
    QString message;
    QString warning;
    // A box to tick, if there is a text for it.
    QString choice;
    bool choiceChosen = false;
    QString continueText;
    QString cancelText;
};

class KeyringAgent : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Someone is to be asked, or an answer is being checked.
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    // Another number for each thing that is asked for, 0 for none. A second
    // try has the same one.
    Q_PROPERTY(int request READ request NOTIFY changed)
    Q_PROPERTY(Kind kind READ kind NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QString choice READ choice NOTIFY changed)
    Q_PROPERTY(bool choiceChosen READ choiceChosen NOTIFY changed)
    Q_PROPERTY(QString continueText READ continueText NOTIFY changed)
    Q_PROPERTY(QString cancelText READ cancelText NOTIFY changed)
    // The passcode would do, in place of the password.
    Q_PROPERTY(bool takesPasscode READ takesPasscode NOTIFY changed)
    // An answer is being checked.
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    // What went wrong, or "".
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    enum Kind {
        Password = KeyringQuestion::Password,
        NewPassword = KeyringQuestion::NewPassword,
        Confirmation = KeyringQuestion::Confirmation
    };
    Q_ENUM(Kind)
    // What whoever asks is told: the secret (empty for a confirmation) and
    // the box, or that it was put away. The text is overwritten afterwards.
    struct Answer {
        bool given = false;
        QByteArray secret;
        bool choiceChosen = false;
    };
    using Reply = std::function<void(const Answer &)>;

    // No default for the parent: Qt would make QML's with this, not create().
    explicit KeyringAgent(QObject *parent);
    // For QML: the one that programs reach on the session bus
    // (keyringprompter.cpp).
    static KeyringAgent *create(QQmlEngine *, QJSEngine *);

    bool asking() const { return m_request != 0; }
    int request() const { return m_request; }
    Kind kind() const { return Kind(m_question.kind); }
    QString title() const { return m_question.title; }
    QString message() const { return m_question.message; }
    QString choice() const { return m_question.choice; }
    bool choiceChosen() const { return m_question.choiceChosen; }
    QString continueText() const { return m_question.continueText; }
    QString cancelText() const { return m_question.cancelText; }
    bool takesPasscode() const { return m_takesPasscode; }
    bool checking() const { return m_checking; }
    QString problem() const { return m_question.warning; }

    // Asks; a question while one is being checked is another try at it.
    // reply is called once, unless withdraw() comes first; gone is called if
    // the person puts it away while an answer is being checked.
    void ask(const KeyringQuestion &question, const Reply &reply, const std::function<void()> &gone);
    // The question is not needed any more, though there is no answer to it.
    void withdraw();
    // Whoever asked is done: with the answer, as a rule.
    void finish();

    // text is not used for a confirmation. passcode says how it was typed,
    // for what a wrong one is called.
    Q_INVOKABLE void answer(const QString &text, bool choiceChosen, bool passcode = false);
    Q_INVOKABLE void cancel();

Q_SIGNALS:
    void changed();
    // The secret was wrong: it is to be typed again.
    void wrong();

private:
    void send(const Answer &answer);
    void give(QByteArray secret);
    // mfruitos-system was asked, and it was not right.
    void refuse(const QString &why);
    void lookForPasscode();

    KeyringQuestion m_question;
    Reply m_reply;
    std::function<void()> m_gone;
    int m_request = 0;
    int m_lastRequest = 0;
    // Another number for each thing that mfruitos-system is asked.
    int m_attempt = 0;
    KeyringKey m_key;
    bool m_takesPasscode = false;
    bool m_checking = false;
};

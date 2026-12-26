// Asking for an administrator's password: which requests wait, whose
// password will do, what is being checked, and what went wrong. The prompt
// (PasswordPrompt.qml) shows it and answers. Who asks, and what checks the
// password, come with each request: PolkitAgent makes them for polkit, and
// tests make their own.
//
// One request is asked about at a time; others wait for it. A password is
// never logged, and the bytes sent to the check are overwritten afterwards.
#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <functional>

class QJSEngine;
class QQmlEngine;

// Checks one person's password, once: start() it, it asks, answer() it, and
// it says whether that was right. Destroying it stops it. It may end without
// having asked, when it cannot check at all.
class PasswordCheck : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    virtual void start() = 0;
    // The text is overwritten once this returns.
    virtual void answer(const QByteArray &text) = 0;

Q_SIGNALS:
    // A question, "Password: " as a rule; visible when the answer is no
    // secret.
    void asked(const QString &question, bool visible);
    // Something to tell the person, a problem or not.
    void said(const QString &text, bool problem);
    void finished(bool right);
};

struct PasswordRequest {
    struct Person {
        uint uid = 0;
        QString name;
        // The name to show; the login name if there is none.
        QString realName;
    };

    // What is asked for, by its ID (for the log), and in words.
    QString action;
    QString message;
    // Whose password will do.
    QList<Person> people;
    std::function<PasswordCheck *(const Person &)> check;
    // Called once: true for a right password, false when it was put away.
    std::function<void(bool allowed)> done;
};

class PasswordAgent : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // Someone is to be asked, about:
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    // Another number for each request, 0 for none: what is typed is for one.
    Q_PROPERTY(int request READ request NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // Whose password will do: maps of name (the login name), realName and
    // initials; and the one chosen.
    Q_PROPERTY(QVariantList people READ people NOTIFY changed)
    Q_PROPERTY(int person READ person NOTIFY changed)
    // What is asked for, when it is not simply the password, and whether
    // the answer may be seen.
    Q_PROPERTY(QString question READ question NOTIFY changed)
    Q_PROPERTY(bool answerVisible READ answerVisible NOTIFY changed)
    // An answer is being checked.
    Q_PROPERTY(bool checking READ checking NOTIFY changed)
    // What went wrong, or "".
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    // No default for the parent: Qt would make QML's with this, not create().
    explicit PasswordAgent(QObject *parent);
    ~PasswordAgent() override;
    // For QML: the one that polkit asks (polkitagent.cpp).
    static PasswordAgent *create(QQmlEngine *, QJSEngine *);

    bool asking() const { return !m_waiting.isEmpty(); }
    int request() const { return m_waiting.isEmpty() ? 0 : m_waiting.constFirst().id; }
    QString message() const;
    QVariantList people() const;
    int person() const { return m_person; }
    QString question() const { return m_question; }
    bool answerVisible() const { return m_answerVisible; }
    bool checking() const { return m_checking; }
    QString problem() const { return m_problem; }

    // Asks, after what is asked already. Returns a number for withdraw().
    int begin(const PasswordRequest &request);
    // It is not needed any more: whoever asked has gone.
    void withdraw(int id);

    Q_INVOKABLE void answer(const QString &text);
    // Another person's password, by their place in people.
    Q_INVOKABLE void choose(int person);
    Q_INVOKABLE void cancel();

    // One or two letters for a picture, as the login screen shows them.
    static QString initials(const QString &realName);

Q_SIGNALS:
    void changed();
    // The password was wrong: it is to be typed again.
    void wrong();

private:
    struct Waiting {
        int id;
        PasswordRequest request;
    };
    void show();
    void startCheck();
    void dropCheck();
    void send(QString &text);
    void onAsked(const QString &question, bool visible);
    void onSaid(const QString &text, bool problem);
    void onFinished(bool right);
    void conclude(bool allowed);

    QList<Waiting> m_waiting;
    QPointer<PasswordCheck> m_check;
    int m_lastId = 0;
    int m_person = 0;
    // The check waits for an answer; it has had one; one was typed before it
    // asked.
    bool m_asked = false;
    bool m_answered = false;
    bool m_early = false;
    QString m_earlyText;
    QString m_question;
    bool m_answerVisible = false;
    bool m_checking = false;
    QString m_problem;
    // What the check said went wrong.
    QString m_said;
};

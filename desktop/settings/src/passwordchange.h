// A person's own new password, with passwd(1), which asks for the old one. It
// goes through PAM, so that the keyring with their saved passwords gets the
// new one too.
#pragma once

#include <QObject>
#include <QProcess>

class PasswordChange : public QObject
{
    Q_OBJECT

public:
    explicit PasswordChange(QObject *parent = nullptr);
    ~PasswordChange() override;

    void start(const QString &old, const QString &fresh);

    // /usr/bin/passwd; the tests have their own.
    static QString program;

    // What passwd said, in words for the person.
    static QString inWords(const QString &said);

Q_SIGNALS:
    // problem is empty when the password was changed.
    void finished(const QString &problem);

private:
    void read();
    void end(const QString &problem);

    QProcess m_passwd;
    QByteArray m_old;
    QByteArray m_fresh;
    // What came since the last answer.
    QString m_said;
    int m_answered = 0;
    bool m_over = true;
};

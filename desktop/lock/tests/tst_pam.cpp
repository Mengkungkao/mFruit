// The question to PAM, with files of the test's own: pam_exec gives a script
// what was typed. The computer's own files and passwords are not used.
#include "pam.h"

#include <QTemporaryDir>
#include <QtTest>

class TestPam : public QObject
{
    Q_OBJECT

    QTemporaryDir m_folder;

    void write(const QString &name, const QByteArray &text)
    {
        QFile file(m_folder.filePath(name));
        QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        file.write(text);
        file.close();
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    PasswordCheck::Answer ask(const char *service, const QString &typed)
    {
        QString text = typed;
        return askPam(service, "nobody", Secret::from(text), QFile::encodeName(m_folder.path()).constData());
    }

private Q_SLOTS:
    void initTestCase()
    {
        write(QStringLiteral("look"), "#!/bin/sh\n[ \"$(tr -d '\\000')\" = secret ]\n");
        write(QStringLiteral("typed"), "auth requisite pam_exec.so quiet expose_authtok "
                                           + QFile::encodeName(m_folder.filePath(QStringLiteral("look")))
                                           + "\nauth required pam_permit.so\n");
        write(QStringLiteral("never"), "auth required pam_deny.so\n");
        write(QStringLiteral("broken"), "auth required /nonexistent/pam_mfruit.so\n");
        write(QStringLiteral("other"), "auth required pam_deny.so\n");
    }

    void theRightOne() { QCOMPARE(ask("typed", QStringLiteral("secret")), PasswordCheck::Right); }
    void aWrongOne() { QVERIFY(ask("typed", QStringLiteral("nope")) != PasswordCheck::Right); }
    void whenPamSaysNo() { QCOMPARE(ask("never", QStringLiteral("secret")), PasswordCheck::Wrong); }
    // A module that is missing must not let anyone in.
    void aBrokenFile() { QVERIFY(ask("broken", QStringLiteral("secret")) != PasswordCheck::Right); }
    void noFile() { QVERIFY(ask("missing", QStringLiteral("secret")) != PasswordCheck::Right); }
};

QTEST_GUILESS_MAIN(TestPam)

#include "tst_pam.moc"

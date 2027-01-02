// How long the next passcode, and the next password, have to wait after wrong
// ones, for the lock screen and the login screen to show:
//
//     TryWait { id: waits }
//     waits.passcode, waits.password    the seconds still to wait, or 0
//     waits.passcodeTakes, ...Takes     how long the whole wait is
//     waits.look()                      after a wrong one
//
// mfruitos-system keeps the waits and sees to them (platform/system/src/tries.h);
// this only reads its files, which anyone may. It counts down by itself.
#pragma once

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class TryWait : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Whose, by number: whoever runs the program, unless it is said.
    Q_PROPERTY(uint person READ person WRITE setPerson NOTIFY personChanged)
    Q_PROPERTY(QString folder READ folder WRITE setFolder NOTIFY folderChanged)
    Q_PROPERTY(int passcode READ passcode NOTIFY changed)
    Q_PROPERTY(int passcodeTakes READ passcodeTakes NOTIFY changed)
    Q_PROPERTY(int password READ password NOTIFY changed)
    Q_PROPERTY(int passwordTakes READ passwordTakes NOTIFY changed)

public:
    struct Wait {
        int left = 0;
        int takes = 0;
        bool operator==(const Wait &other) const { return left == other.left && takes == other.takes; }
    };

    explicit TryWait(QObject *parent = nullptr);

    uint person() const { return m_person; }
    void setPerson(uint person);
    QString folder() const { return m_folder; }
    void setFolder(const QString &folder);
    int passcode() const { return m_passcode.left; }
    int passcodeTakes() const { return m_passcode.takes; }
    int password() const { return m_password.left; }
    int passwordTakes() const { return m_password.takes; }

    Q_INVOKABLE void look();

    // What a file says, in the start of the computer with this boot_id, so
    // many seconds after it.
    static Wait read(const QByteArray &text, const QByteArray &start, qint64 now);

Q_SIGNALS:
    void changed();
    void personChanged();
    void folderChanged();

private:
    Wait wait(const char *ending) const;

    uint m_person;
    QString m_folder;
    QByteArray m_start;
    Wait m_passcode;
    Wait m_password;
    QTimer m_second;
};

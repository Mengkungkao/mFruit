// The lock screen driven with the keyboard and the mouse, off screen:
// tests/qml/tst_*.qml (Qt Quick Test). The password is "secret", the passcode
// 123456, and nothing asks PAM or the system service.
#include "passwordcheck.h"

#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExtensionPlugin>
#include <QtQuickTest>

#include <atomic>
#include <ctime>
#include <memory>

#include <unistd.h>

Q_IMPORT_QML_PLUGIN(MFruit_LockPlugin)

class Checks : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // The next answer is a fault, not yes or no.
    Q_INVOKABLE PasswordCheck *make(bool broken)
    {
        delete m_check;
        m_check = new PasswordCheck([broken](const Secret &secret) {
            QThread::msleep(60);
            return broken ? PasswordCheck::Failed
                          : secret.bytes() == "secret" ? PasswordCheck::Right : PasswordCheck::Wrong;
        }, this);
        return m_check;
    }

    // The person has a passcode, for so many wrong tries.
    Q_INVOKABLE PasswordCheck *makeWithPasscode(int tries)
    {
        make(false);
        auto left = std::make_shared<std::atomic_int>(tries);
        m_check->setPasscode(
            [left](const Secret &secret) {
                QThread::msleep(60);
                if (secret.bytes() == "123456")
                    return PasswordCheck::Right;
                --*left;
                return PasswordCheck::Wrong;
            },
            [left] { return *left > 0; });
        return m_check;
    }

private:
    QPointer<PasswordCheck> m_check;
};

class Setup : public QObject
{
    Q_OBJECT

public:
    Setup()
    {
        qputenv("GSETTINGS_BACKEND", "memory");
        qputenv("GSETTINGS_SCHEMA_DIR", TEST_SCHEMAS);
        // No keyboard is connected; a test may put one in.
        m_keyboards.isValid();
        qputenv("MFRUIT_KEYBOARDS", m_keyboards.path().toLocal8Bit());
    }

    Q_INVOKABLE void connectKeyboard(bool connected) { put(QStringLiteral("0"), connected); }
    Q_INVOKABLE void connectTouchScreen(bool connected) { put(QStringLiteral("touchscreen"), connected); }

    // What mfruitos-system leaves after wrong ones, "wait" or "password-wait":
    // so many seconds more, of so many. None with 0.
    Q_INVOKABLE void keepWait(const QString &name, int left, int takes)
    {
        QFile file(m_waits.filePath(QString::number(getuid()) + QLatin1Char('.') + name));
        if (left <= 0) {
            file.remove();
            return;
        }
        QFile start(QStringLiteral("/proc/sys/kernel/random/boot_id"));
        start.open(QIODevice::ReadOnly);
        timespec now = {};
        clock_gettime(CLOCK_BOOTTIME, &now);
        file.open(QIODevice::WriteOnly);
        file.write(start.readAll().trimmed() + ' ' + QByteArray::number(qint64(now.tv_sec) + left) + ' '
                   + QByteArray::number(takes) + '\n');
    }
    Q_INVOKABLE QString waitFolder() const { return m_waits.path(); }

private:
    void put(const QString &name, bool connected)
    {
        QFile file(m_keyboards.filePath(name));
        if (connected)
            file.open(QIODevice::WriteOnly);
        else
            file.remove();
    }

public Q_SLOTS:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        engine->rootContext()->setContextProperty(QStringLiteral("checks"), &m_checks);
        engine->rootContext()->setContextProperty(QStringLiteral("setup"), this);
    }

private:
    QTemporaryDir m_keyboards;
    QTemporaryDir m_waits;
    Checks m_checks;
};

QUICK_TEST_MAIN_WITH_SETUP(lock, Setup)

#include "tst_qml.moc"

// For the tests: a computer in a temporary folder, with the files of /proc and
// /sys that Processing reads. Nothing of the real computer's is read.
#pragma once

#include <QString>
#include <QTemporaryDir>

struct TestProcess
{
    int pid = 0;
    QString name;
    QString group;
    // Clock ticks: in programs, and in the kernel for them.
    quint64 user = 0;
    quint64 system = 0;
    quint64 start = 100;
    int parent = 1;
    // Pages of 4096 bytes that it has, and that it could share.
    quint64 resident = 0;
    quint64 shared = 0;
    // In kB, for smaps_rollup; -1 for a file that cannot be read.
    qint64 fair = -1;
    QString commandLine;
};

class TestComputer
{
public:
    TestComputer();

    QString root() const { return m_dir.path(); }

    void setProcess(const TestProcess &process);
    void endProcess(int pid);
    // The first line of /proc/stat, in clock ticks.
    void setTicks(quint64 user, quint64 system, quint64 idle, quint64 waiting = 0);
    // In kB.
    void setMemory(quint64 total, quint64 available);
    void setNetwork(const QString &name, quint64 received, quint64 sent, bool real);
    void setTemperature(int zone, const QString &type, int thousandths);
    void setUptime(double seconds);
    void write(const QString &path, const QByteArray &text);
    void remove(const QString &path);

private:
    void writeNetwork();

    QTemporaryDir m_dir;
    QStringList m_network;
};

// The groups that a Raspberry Pi with mFruit OS has.
namespace Groups {
inline QString personal(const QString &unit, const QString &slice = QStringLiteral("app.slice"), int user = 1000)
{
    return QStringLiteral("/user.slice/user-%1.slice/user@%1.service/%2/%3").arg(user).arg(slice, unit);
}
inline QString login(int session, int user = 1000)
{
    return QStringLiteral("/user.slice/user-%1.slice/session-%2.scope").arg(user).arg(session);
}
inline QString service(const QString &unit)
{
    return QStringLiteral("/system.slice/") + unit;
}
} // namespace Groups

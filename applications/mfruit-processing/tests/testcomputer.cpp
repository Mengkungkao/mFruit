#include "testcomputer.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

using namespace Qt::StringLiterals;

TestComputer::TestComputer()
{
    setTicks(0, 0, 0);
    setMemory(3981312, 3000000);
    setUptime(1000);
    setNetwork(u"lo"_s, 5000, 5000, false);
}

void TestComputer::write(const QString &path, const QByteArray &text)
{
    const QString file = m_dir.filePath(path);
    QDir().mkpath(QFileInfo(file).path());
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(text) != text.size())
        qFatal("cannot write %s", qPrintable(file));
}

void TestComputer::remove(const QString &path)
{
    const QString there = m_dir.filePath(path);
    if (QFileInfo(there).isDir())
        QDir(there).removeRecursively();
    else
        QFile::remove(there);
}

void TestComputer::setProcess(const TestProcess &p)
{
    const QString folder = u"proc/%1/"_s.arg(p.pid);
    // pid (name) state ppid pgrp session tty tpgid flags minflt cminflt majflt
    // cmajflt utime stime cutime cstime priority nice threads itrealvalue
    // starttime vsize rss, and more
    write(folder + u"stat"_s,
          u"%1 (%2) S %3 1 1 0 -1 4194560 10 20 30 40 %4 %5 70000 80000 20 0 1 0 %6 1000000 %7 99 1 1 0 0\n"_s
              .arg(p.pid).arg(p.name.left(15)).arg(p.parent).arg(p.user).arg(p.system).arg(p.start).arg(p.resident)
              .toUtf8());
    write(folder + u"statm"_s, u"5000 %1 %2 10 0 20 0\n"_s.arg(p.resident).arg(p.shared).toUtf8());
    write(folder + u"cgroup"_s, u"0::%1\n"_s.arg(p.group).toUtf8());
    write(folder + u"cmdline"_s, p.commandLine.isEmpty() ? QByteArray() : p.commandLine.toUtf8().replace(' ', '\0'));
    if (p.fair >= 0)
        write(folder + u"smaps_rollup"_s,
              "5588000000-7fe2000000 ---p 00000000 00:00 0      [rollup]\nRss:         9999 kB\nPss:         "
                  + QByteArray::number(p.fair) + " kB\nPss_Dirty:     1 kB\n");
    else
        remove(folder + u"smaps_rollup"_s);
}

void TestComputer::endProcess(int pid)
{
    remove(u"proc/%1"_s.arg(pid));
}

void TestComputer::setTicks(quint64 user, quint64 system, quint64 idle, quint64 waiting)
{
    write(u"proc/stat"_s,
          u"cpu  %1 0 %2 %3 %4 0 0 0 0 0\ncpu0 1 0 1 1 1 0 0 0 0 0\ncpu1 1 0 1 1 1 0 0 0 0 0\n"
          "cpu2 1 0 1 1 1 0 0 0 0 0\ncpu3 1 0 1 1 1 0 0 0 0 0\nintr 12345\n"_s
              .arg(user).arg(system).arg(idle).arg(waiting).toUtf8());
}

void TestComputer::setMemory(quint64 total, quint64 available)
{
    write(u"proc/meminfo"_s, u"MemTotal:       %1 kB\nMemFree:          200000 kB\nMemAvailable:   %2 kB\n"_s
                                 .arg(total).arg(available).toUtf8());
}

void TestComputer::setNetwork(const QString &name, quint64 received, quint64 sent, bool real)
{
    m_network.removeIf([&name](const QString &line) { return line.startsWith(name + u':'); });
    m_network << u"%1: %2 10 0 0 0 0 0 0 %3 10 0 0 0 0 0 0"_s.arg(name).arg(received).arg(sent);
    write(u"proc/net/dev"_s,
          ("Inter-|   Receive                |  Transmit\n face |bytes    packets\n   " + m_network.join(u"\n   "_s)
           + u'\n').toUtf8());
    write(u"sys/class/net/%1/address"_s.arg(name), "00:00:00:00:00:00\n");
    if (real)
        write(u"sys/class/net/%1/device/uevent"_s.arg(name), "");
}

void TestComputer::setTemperature(int zone, const QString &type, int thousandths)
{
    const QString folder = u"sys/class/thermal/thermal_zone%1/"_s.arg(zone);
    write(folder + u"type"_s, type.toUtf8() + '\n');
    write(folder + u"temp"_s, QByteArray::number(thousandths) + '\n');
}

void TestComputer::setUptime(double seconds)
{
    write(u"proc/uptime"_s, QByteArray::number(seconds, 'f', 2) + " 5000.00\n");
}

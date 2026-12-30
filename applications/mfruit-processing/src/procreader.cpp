#include "procreader.h"

#include <QByteArrayView>
#include <QDir>
#include <QFile>
#include <QList>

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace {

// The name that the kernel keeps has at most this many letters.
constexpr int keptLetters = 15;

// The whole file, or nothing. Files in /proc have no size to ask for.
QByteArray contents(const QByteArray &path)
{
    const int file = ::open(path.constData(), O_RDONLY | O_CLOEXEC);
    if (file < 0)
        return {};
    QByteArray text;
    char part[4096];
    ssize_t size = 0;
    while ((size = ::read(file, part, sizeof part)) > 0)
        text.append(part, size);
    ::close(file);
    // The process ended meanwhile: what there is of it may be half a line.
    return size < 0 ? QByteArray() : text;
}

// The number after a name such as "Pss:" at the start of a line, in kB; false
// without it.
bool kilobytes(const QByteArray &text, QByteArrayView name, quint64 *value)
{
    const QList<QByteArray> lines = text.split('\n');
    for (const QByteArray &line : lines) {
        if (!line.startsWith(name))
            continue;
        bool isNumber = false;
        *value = line.sliced(name.size()).trimmed().split(' ').first().toULongLong(&isNumber);
        return isNumber;
    }
    return false;
}

quint64 pageSize()
{
    static const quint64 size = quint64(sysconf(_SC_PAGESIZE));
    return size;
}

} // namespace

double ProcReader::ticksPerSecond()
{
    static const double ticks = double(sysconf(_SC_CLK_TCK));
    return ticks;
}

ProcReader::ProcReader(const QString &root)
    : m_root(QFile::encodeName(root))
{
    if (!m_root.endsWith('/'))
        m_root += '/';
    m_sensor = findSensor();
}

// The thermal zone of the processor, by its type ("cpu-thermal" on a
// Raspberry Pi); the first, when none says so.
QByteArray ProcReader::findSensor() const
{
    const QByteArray folder = m_root + "sys/class/thermal/";
    const QStringList zones = QDir(QFile::decodeName(folder)).entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs);
    for (const QString &zone : zones) {
        const QByteArray path = folder + QFile::encodeName(zone);
        if (contents(path + "/type").toLower().startsWith("cpu"))
            return path + "/temp";
    }
    return zones.isEmpty() ? QByteArray() : folder + QFile::encodeName(zones.first()) + "/temp";
}

Snapshot ProcReader::read(bool fairMemory)
{
    Snapshot snapshot;
    snapshot.processes.reserve(m_fair.size() + 64);
    QHash<int, Fair> fair;
    if (DIR *folder = ::opendir((m_root + "proc").constData())) {
        while (const dirent *entry = ::readdir(folder)) {
            bool isNumber = false;
            const int pid = QByteArrayView(entry->d_name).toInt(&isNumber);
            if (isNumber && pid > 0)
                readProcess(pid, fairMemory, &snapshot, &fair);
        }
        ::closedir(folder);
    }
    // Those that ended are forgotten.
    m_fair = std::move(fair);
    readComputer(&snapshot);
    return snapshot;
}

void ProcReader::readProcess(int pid, bool fairMemory, Snapshot *snapshot, QHash<int, Fair> *fair)
{
    const QByteArray folder = m_root + "proc/" + QByteArray::number(pid) + '/';
    // "412 (name) S 1 ...": the name can have spaces and brackets of its own.
    const QByteArray stat = contents(folder + "stat");
    const qsizetype open = stat.indexOf('(');
    const qsizetype close = stat.lastIndexOf(')');
    if (open < 0 || close < open)
        return;
    const QList<QByteArray> fields = stat.sliced(close + 1).simplified().split(' ');
    // state ppid pgrp session tty tpgid flags minflt cminflt majflt cmajflt
    // utime stime cutime cstime priority nice threads itrealvalue starttime
    if (fields.size() < 20)
        return;

    ProcessSample p;
    p.pid = pid;
    const QByteArray name = stat.sliced(open + 1, close - open - 1);
    p.name = QString::fromUtf8(name);
    p.kernel = pid == 2 || fields.at(1) == "2";
    p.ticks = fields.at(11).toULongLong() + fields.at(12).toULongLong();
    p.start = fields.at(19).toULongLong();
    if (p.kernel) {
        snapshot->processes.append(p);
        return;
    }

    // One line for each hierarchy; systemd's is the one without a number.
    const QList<QByteArray> groups = contents(folder + "cgroup").split('\n');
    for (const QByteArray &line : groups) {
        if (line.startsWith("0::"))
            p.group = QString::fromUtf8(line.sliced(3));
    }

    if (name.size() == keptLetters) {
        const QByteArray program = contents(folder + "cmdline").split('\0').first();
        const QByteArray file = program.sliced(program.lastIndexOf('/') + 1);
        if (file.startsWith(name))
            p.name = QString::fromUtf8(file);
    }

    Fair known = m_fair.value(pid);
    if (fairMemory || known.start != p.start) {
        known = {p.start, 0, false};
        quint64 value = 0;
        if (p.group.startsWith(u"/user.slice/") && kilobytes(contents(folder + "smaps_rollup"), "Pss:", &value)) {
            known.bytes = value * 1024;
            known.readable = true;
        }
    }
    fair->insert(pid, known);
    if (known.readable) {
        p.memory = known.bytes;
    } else {
        // size resident shared ..., in pages.
        const QList<QByteArray> pages = contents(folder + "statm").split(' ');
        const quint64 resident = pages.value(1).toULongLong();
        const quint64 shared = pages.value(2).toULongLong();
        p.memory = resident > shared ? (resident - shared) * pageSize() : 0;
    }
    snapshot->processes.append(p);
}

void ProcReader::readComputer(Snapshot *snapshot)
{
    // "cpu  user nice system idle iowait irq softirq steal guest guest_nice"
    // for all cores, and a line for each. The guests' time is in user too.
    const QList<QByteArray> lines = contents(m_root + "proc/stat").split('\n');
    for (const QByteArray &line : lines) {
        if (!line.startsWith("cpu"))
            break;
        if (!line.startsWith("cpu ")) {
            ++snapshot->cores;
            continue;
        }
        const QList<QByteArray> fields = line.simplified().split(' ');
        for (int i = 1; i <= 8 && i < fields.size(); ++i) {
            const quint64 ticks = fields.at(i).toULongLong();
            snapshot->allTicks += ticks;
            // Idle, and idle while it waits for a disk.
            if (i != 4 && i != 5)
                snapshot->busyTicks += ticks;
        }
    }

    const QByteArray memory = contents(m_root + "proc/meminfo");
    quint64 total = 0;
    quint64 available = 0;
    if (kilobytes(memory, "MemTotal:", &total) && kilobytes(memory, "MemAvailable:", &available)) {
        snapshot->memoryTotal = total * 1024;
        snapshot->memoryUsed = total > available ? (total - available) * 1024 : 0;
    }

    // "wlan0: bytes packets errs drop fifo frame compressed multicast bytes".
    // Only what has a device behind it: what goes through a bridge or a VPN
    // goes through one of those too.
    const QList<QByteArray> networks = contents(m_root + "proc/net/dev").split('\n');
    for (const QByteArray &line : networks) {
        const qsizetype colon = line.indexOf(':');
        if (colon < 0)
            continue;
        const QByteArray name = line.first(colon).trimmed();
        struct stat there;
        if (::stat((m_root + "sys/class/net/" + name + "/device").constData(), &there) != 0)
            continue;
        const QList<QByteArray> fields = line.sliced(colon + 1).simplified().split(' ');
        snapshot->received += fields.value(0).toULongLong();
        snapshot->sent += fields.value(8).toULongLong();
    }

    if (!m_sensor.isEmpty()) {
        bool isNumber = false;
        const int thousandths = contents(m_sensor).trimmed().toInt(&isNumber);
        if (isNumber)
            snapshot->temperature = thousandths / 1000.0;
    }
    snapshot->uptime = contents(m_root + "proc/uptime").split(' ').first().toDouble();
}

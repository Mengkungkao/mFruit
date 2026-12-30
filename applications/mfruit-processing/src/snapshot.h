// One look at the computer: what /proc says at one moment. The counters only
// go up; two looks give what happened in between (tally.h, meters.h).
#pragma once

#include <QList>
#include <QMetaType>
#include <QString>

#include <optional>

struct ProcessSample
{
    int pid = 0;
    // In clock ticks after the computer started: with the number it names one
    // process, as numbers are used again.
    quint64 start = 0;
    QString name;
    // Its control group, such as "/system.slice/ssh.service".
    QString group;
    // A thread of the kernel.
    bool kernel = false;
    // Processor time, in clock ticks.
    quint64 ticks = 0;
    // In bytes; see ProcReader.
    quint64 memory = 0;
};

struct Snapshot
{
    QList<ProcessSample> processes;
    // Of all processor cores together, in clock ticks.
    quint64 busyTicks = 0;
    quint64 allTicks = 0;
    int cores = 0;
    // In bytes.
    quint64 memoryTotal = 0;
    quint64 memoryUsed = 0;
    quint64 received = 0;
    quint64 sent = 0;
    // The processor's, in degrees Celsius; none without a sensor.
    std::optional<double> temperature;
    // Seconds since the computer started.
    double uptime = 0;
};
Q_DECLARE_METATYPE(Snapshot)

// What happened from one look to the next.
struct Change
{
    double seconds = 0;
    // In percent of the whole computer.
    double processor = 0;
    // In bytes a second.
    double received = 0;
    double sent = 0;
};

inline Change changeBetween(const Snapshot &before, const Snapshot &now)
{
    // A counter that went back is another one: a network adapter that was
    // plugged in again.
    const auto more = [](quint64 a, quint64 b) { return b > a ? double(b - a) : 0.0; };
    Change change;
    change.seconds = now.uptime > before.uptime ? now.uptime - before.uptime : 0;
    if (now.allTicks > before.allTicks)
        change.processor = qBound(0.0, 100.0 * more(before.busyTicks, now.busyTicks) / more(before.allTicks, now.allTicks), 100.0);
    if (change.seconds > 0) {
        change.received = more(before.received, now.received) / change.seconds;
        change.sent = more(before.sent, now.sent) / change.seconds;
    }
    return change;
}

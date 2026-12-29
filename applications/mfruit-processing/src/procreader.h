// Reads /proc and /sys into a Snapshot. That is a few files for each process,
// so the program does it on a thread of its own.
//
// Memory is the fair share (PSS) of the processes of people, whose own
// /proc/<pid>/smaps_rollup can be read: memory that three processes share
// counts a third for each. That is slow for the kernel to add up, so it is
// read for new processes, and for all of them only when read() is told to.
// For the other processes it is what they have less what they could share, an
// estimate.
#pragma once

#include "snapshot.h"

#include <QHash>

class ProcReader
{
public:
    // The tests have a computer of their own in a folder.
    explicit ProcReader(const QString &root = QStringLiteral("/"));

    Snapshot read(bool fairMemory);

    // How many clock ticks /proc has in a second.
    static double ticksPerSecond();

private:
    struct Fair
    {
        quint64 start = 0;
        quint64 bytes = 0;
        // The kernel lets us read it.
        bool readable = false;
    };

    void readProcess(int pid, bool fairMemory, Snapshot *snapshot, QHash<int, Fair> *fair);
    void readComputer(Snapshot *snapshot);
    QByteArray findSensor() const;

    QByteArray m_root;
    QByteArray m_sensor;
    QHash<int, Fair> m_fair;
};

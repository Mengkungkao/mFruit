// Adds the processes of a Snapshot up to what people know: one entry for each
// app, however many processes it has, and one for each service, for the
// desktop and for the kernel.
//
// How much of the processor each uses is a share of the whole computer, from
// the time it had since the last snapshot, smoothed a little so that a list
// in that order does not jump about.
#pragma once

#include "directory.h"
#include "snapshot.h"

#include <QHash>
#include <QList>
#include <QSet>

struct ProcessEntry
{
    // The process' number and start.
    QString key;
    int pid = 0;
    QString name;
    // In percent of the whole computer.
    double cpu = 0;
    // In bytes.
    quint64 memory = 0;
};

struct Entry
{
    enum Kind {
        App,
        Background,
    };

    // The same for as long as it runs.
    QString key;
    Kind kind = Background;
    QString name;
    // The app's icon, or a glyph of the theme.
    QString icon;
    QString glyph;
    QString who;
    // systemd's description of a service, when it says more than the name.
    QString about;
    // The desktop file, for an app.
    QString appId;
    bool terminal = false;
    // The person's own app: its units, which can be ended.
    bool canQuit = false;
    QStringList units;
    double cpu = 0;
    quint64 memory = 0;
    // Seconds that its first process has run.
    double running = 0;
    QList<ProcessEntry> processes;
};

class Tally
{
public:
    // The entries, in no order. After the first snapshot the use of the
    // processor is not known yet: all have 0.
    QList<Entry> add(const Snapshot &snapshot, const Directory &directory);
    // There has been more than one.
    bool primed() const { return m_looks > 1; }
    // Forgets the last snapshot: there was a pause.
    void reset();

    // The units and the desktop files that the last snapshot had and the
    // directory did not know.
    const QSet<QString> &unknownSystemUnits() const { return m_unknownSystem; }
    const QSet<QString> &unknownPersonalUnits() const { return m_unknownPersonal; }
    const QSet<QString> &unknownApps() const { return m_unknownApps; }

private:
    struct Use
    {
        quint64 ticks = 0;
        double cpu = 0;
    };

    int m_looks = 0;
    quint64 m_allTicks = 0;
    // By the process' key.
    QHash<QString, Use> m_uses;
    QSet<QString> m_unknownSystem;
    QSet<QString> m_unknownPersonal;
    QSet<QString> m_unknownApps;
};

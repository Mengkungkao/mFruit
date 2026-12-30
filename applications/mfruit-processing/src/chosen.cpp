#include "chosen.h"

#include "wording.h"

using namespace Qt::StringLiterals;

Chosen::Chosen(QObject *parent)
    : QObject(parent)
    , m_processes(new ActivityList(this))
{
    m_processes->setEverything(true);
}

QString Chosen::cpuText() const
{
    return Wording::percent(m_entry.cpu);
}

QString Chosen::memoryText() const
{
    return Wording::memory(m_entry.memory);
}

QString Chosen::runningText() const
{
    return Wording::duration(m_entry.running);
}

QString Chosen::whyNot() const
{
    if (!m_there || m_entry.canQuit)
        return {};
    if (m_entry.who == "System"_L1)
        return u"This belongs to the system and cannot be quit here."_s;
    if (m_entry.who == "You"_L1)
        return u"This belongs to the desktop and cannot be quit here."_s;
    return u"%1 opened this, so it cannot be quit here."_s.arg(m_entry.who);
}

void Chosen::set(const Entry &entry, bool hasWindow)
{
    if (!m_there || entry.key != m_entry.key)
        m_asked = false;
    m_there = true;
    m_entry = entry;
    m_hasWindow = hasWindow;
    QList<Entry> processes;
    processes.reserve(entry.processes.size());
    for (const ProcessEntry &p : entry.processes) {
        Entry row;
        row.key = p.key;
        row.name = p.name;
        row.cpu = p.cpu;
        row.memory = p.memory;
        row.processes = {p};
        processes << row;
    }
    m_processes->update(processes);
    Q_EMIT changed();
}

void Chosen::setHasWindow(bool hasWindow)
{
    if (hasWindow == m_hasWindow)
        return;
    m_hasWindow = hasWindow;
    Q_EMIT changed();
}

void Chosen::setAsked()
{
    m_asked = true;
    Q_EMIT changed();
}

void Chosen::clear()
{
    if (!m_there)
        return;
    m_there = false;
    m_asked = false;
    Q_EMIT changed();
}

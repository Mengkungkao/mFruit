#include "tally.h"

#include "plainnames.h"
#include "procreader.h"
#include "units.h"

using namespace Qt::StringLiterals;

namespace {

// How much of the new value the smoothed one takes.
constexpr double newPart = 0.5;

QString firstName(const Entry &entry)
{
    return entry.processes.isEmpty() ? QString() : entry.processes.first().name;
}

// systemd's description of what was started with systemd-run is its command,
// and that of a unit without one its name.
bool saysSomething(const QString &description, const QString &unit)
{
    return !description.isEmpty() && description != unit && !description.startsWith(u'[')
           && !description.startsWith(u'/');
}

void nameApp(Entry *entry, const AppInfo *app, const QString &id)
{
    entry->kind = Entry::App;
    entry->appId = app != nullptr ? app->id : id;
    if (app != nullptr) {
        entry->name = app->name;
        entry->icon = app->icon;
        entry->terminal = app->terminal;
    } else {
        // org.example.Foo.desktop is Foo.
        entry->name = id.chopped(8).section(u'.', -1);
    }
}

// Once its processes are known: the names that depend on them.
void nameLogin(Entry *entry)
{
    const auto runs = [entry](QLatin1StringView name) {
        for (const ProcessEntry &p : std::as_const(entry->processes)) {
            if (p.name.startsWith(name))
                return true;
        }
        return false;
    };
    if (runs("labwc"_L1)) {
        entry->name = u"Window Manager"_s;
        entry->glyph = u"display"_s;
    } else if (runs("sshd"_L1)) {
        entry->name = u"Remote Login"_s;
        entry->glyph = u"lock"_s;
    } else if (runs("cron"_L1)) {
        entry->name = u"Timed Tasks"_s;
        entry->glyph = u"clock"_s;
    } else {
        entry->name = u"Text Login"_s;
        entry->glyph = u"keyboard"_s;
    }
}

} // namespace

void Tally::reset()
{
    m_looks = 0;
    m_uses.clear();
}

QList<Entry> Tally::add(const Snapshot &snapshot, const Directory &directory)
{
    ++m_looks;
    m_unknownSystem.clear();
    m_unknownPersonal.clear();
    m_unknownApps.clear();
    const double passed = snapshot.allTicks > m_allTicks ? double(snapshot.allTicks - m_allTicks) : 0;
    m_allTicks = snapshot.allTicks;

    QList<Entry> entries;
    QHash<QString, qsizetype> places;
    QList<qsizetype> logins;
    // Those without a name: a program's name is better than the unit's.
    QHash<qsizetype, QString> unnamed;
    QHash<QString, Use> uses;
    uses.reserve(snapshot.processes.size());

    for (const ProcessSample &process : snapshot.processes) {
        const Units::Unit unit = process.kernel ? Units::Unit() : Units::unitOf(process.group);
        const QStringList ids = unit.personal ? Units::appIds(unit.name) : QStringList();
        const AppInfo *app = !ids.isEmpty() ? directory.app(ids)
                                            : unit.personal ? nullptr : directory.appOfService(unit.name);

        QString key;
        if (process.kernel)
            key = u"kernel"_s;
        else if (app != nullptr || !ids.isEmpty())
            key = u"app/%1/%2"_s.arg(QString::number(unit.user), app != nullptr ? app->id : ids.first());
        else if (!unit.name.isEmpty())
            key = u"unit"_s + unit.group;
        else
            key = u"other/%1"_s.arg(unit.user);

        qsizetype place = places.value(key, -1);
        if (place < 0) {
            place = entries.size();
            places.insert(key, place);
            Entry entry;
            entry.key = key;
            entry.who = directory.who(unit.user);
            const QHash<QString, QString> &descriptions = unit.personal ? directory.personalUnits : directory.systemUnits;
            if (process.kernel) {
                entry.name = u"Linux Kernel"_s;
                entry.glyph = u"chip"_s;
            } else if (app != nullptr || !ids.isEmpty()) {
                nameApp(&entry, app, ids.value(0));
                if (app == nullptr)
                    m_unknownApps.insert(ids.first());
            } else if (unit.name.isEmpty()) {
                entry.name = u"Other Processes"_s;
            } else if (unit.name == "init.scope"_L1) {
                entry.name = unit.personal ? u"Session Manager"_s : u"System Manager"_s;
            } else if (!unit.personal && unit.name.startsWith("session-"_L1) && unit.name.endsWith(".scope"_L1)) {
                logins << place;
            } else {
                const QString description = descriptions.value(unit.name);
                const PlainName plain = plainName(unit.name, unit.personal);
                entry.name = plain.name;
                entry.glyph = plain.glyph;
                if (saysSomething(description, unit.name)) {
                    if (entry.name.isEmpty())
                        entry.name = description;
                    else
                        entry.about = description;
                }
                if (entry.name.isEmpty())
                    unnamed.insert(place, unit.name);
                if (!descriptions.contains(unit.name))
                    (unit.personal ? m_unknownPersonal : m_unknownSystem).insert(unit.name);
            }
            entry.canQuit = !ids.isEmpty() && unit.user == directory.me;
            entries.append(entry);
        }
        Entry &entry = entries[place];
        if (entry.canQuit && !entry.units.contains(unit.name))
            entry.units.append(unit.name);

        ProcessEntry p;
        p.key = u"%1:%2"_s.arg(process.pid).arg(process.start);
        p.pid = process.pid;
        p.name = process.name;
        p.memory = process.memory;
        const auto before = m_uses.constFind(p.key);
        if (m_looks > 1 && passed > 0) {
            // All that a new one used was since the last look.
            const quint64 then = before != m_uses.constEnd() ? before->ticks : 0;
            const double now = process.ticks > then ? 100.0 * double(process.ticks - then) / passed : 0;
            // Nothing to smooth with at the second look, or for a new one.
            p.cpu = before != m_uses.constEnd() && m_looks > 2 ? before->cpu + newPart * (now - before->cpu) : now;
        }
        uses.insert(p.key, {process.ticks, p.cpu});
        entry.cpu += p.cpu;
        entry.memory += p.memory;
        entry.running = qMax(entry.running, snapshot.uptime - double(process.start) / ProcReader::ticksPerSecond());
        entry.processes.append(p);
    }
    m_uses = std::move(uses);

    for (const qsizetype place : std::as_const(logins))
        nameLogin(&entries[place]);
    for (auto it = unnamed.cbegin(); it != unnamed.cend(); ++it) {
        Entry &entry = entries[it.key()];
        const bool known = !m_unknownSystem.contains(it.value()) && !m_unknownPersonal.contains(it.value());
        // Until systemd has answered: the unit's name.
        entry.name = known ? firstName(entry) : it.value().section(u'.', 0, -2);
    }
    // A letter in a colour is for apps.
    for (Entry &entry : entries) {
        if (entry.kind == Entry::Background && entry.icon.isEmpty() && entry.glyph.isEmpty())
            entry.glyph = u"chip"_s;
    }
    return entries;
}

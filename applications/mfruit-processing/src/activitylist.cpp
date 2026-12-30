#include "activitylist.h"

#include "searchtext.h"
#include "wording.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace {

// As it is shown.
int shownCpu(const Entry &entry)
{
    return qRound(entry.cpu);
}

// Whether a figure is so different from the one that an entry has its place by
// that it may move: by a whole percent, or because it rests now; and by a tenth
// of the memory.
bool clearlyDifferent(double cpu, int weight)
{
    constexpr double resting = 0.25;
    return std::abs(cpu - weight) >= 1 || (cpu < resting && weight != 0);
}

bool clearlyDifferent(quint64 memory, quint64 weight)
{
    return (memory > weight ? memory - weight : weight - memory) > weight / 10;
}

// What shows of a row is the same.
bool looksTheSame(const Entry &a, const Entry &b)
{
    return a.name == b.name && a.icon == b.icon && a.glyph == b.glyph && a.who == b.who
           && Wording::percent(a.cpu) == Wording::percent(b.cpu) && Wording::memory(a.memory) == Wording::memory(b.memory);
}

} // namespace

ActivityList::ActivityList(QObject *parent)
    : QAbstractListModel(parent)
{
}

int ActivityList::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QHash<int, QByteArray> ActivityList::roleNames() const
{
    return {
        {KeyRole, "key"},         {NameRole, "name"},       {IconRole, "picture"},
        {GlyphRole, "glyphName"},     {WhoRole, "who"},         {CpuTextRole, "cpuText"},
        {MemoryTextRole, "memoryText"}, {BusyRole, "busy"}, {PidRole, "pid"},
    };
}

QVariant ActivityList::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Entry &entry = m_rows.at(index.row());
    switch (role) {
    case KeyRole: return entry.key;
    case Qt::DisplayRole:
    case NameRole: return entry.name;
    case IconRole: return entry.icon;
    case GlyphRole: return entry.glyph;
    case WhoRole: return entry.who;
    case CpuTextRole: return Wording::percent(entry.cpu);
    case MemoryTextRole: return Wording::memory(entry.memory);
    case BusyRole: return shownCpu(entry) > 0;
    case PidRole: return entry.processes.isEmpty() ? 0 : entry.processes.first().pid;
    default: return {};
    }
}

void ActivityList::weigh(bool afresh)
{
    QHash<QString, Weight> weights;
    weights.reserve(m_all.size());
    for (const Entry &entry : std::as_const(m_all)) {
        const Weight now = {shownCpu(entry), entry.memory};
        const auto last = m_weights.constFind(entry.key);
        Weight weight = afresh || last == m_weights.constEnd() ? now : *last;
        if (clearlyDifferent(entry.cpu, weight.cpu))
            weight.cpu = now.cpu;
        if (clearlyDifferent(entry.memory, weight.memory))
            weight.memory = now.memory;
        weights.insert(entry.key, weight);
    }
    m_weights = std::move(weights);
}

bool ActivityList::before(const Entry &a, const Entry &b) const
{
    const auto compare = [this](const auto &x, const auto &y) { return m_descending ? y < x : x < y; };
    switch (m_column) {
    case Name:
        break;
    case Who:
        if (a.who != b.who)
            return compare(QString::localeAwareCompare(a.who, b.who), 0);
        break;
    case Processor: {
        const Weight first = m_weights.value(a.key);
        const Weight second = m_weights.value(b.key);
        if (first.cpu != second.cpu)
            return compare(first.cpu, second.cpu);
        // Most use nothing at the moment: those with the most memory first.
        if (first.memory != second.memory)
            return compare(first.memory, second.memory);
        break;
    }
    case Memory:
        if (a.memory != b.memory)
            return compare(a.memory, b.memory);
        break;
    }
    const int names = QString::localeAwareCompare(a.name, b.name);
    if (names != 0)
        return m_column == Name && m_descending ? names > 0 : names < 0;
    return a.key < b.key;
}

bool ActivityList::found(const Entry &entry) const
{
    return std::all_of(m_words.begin(), m_words.end(), [&entry](const QString &word) {
        const auto has = [&word](const QString &text) { return SearchText::compact(text).contains(word); };
        return has(entry.name) || has(entry.who) || has(entry.about)
               || std::any_of(entry.processes.begin(), entry.processes.end(),
                              [&has](const ProcessEntry &p) { return has(p.name); });
    });
}

void ActivityList::arrange(bool keep)
{
    QList<Entry> wanted;
    int others = 0;
    for (const Entry &entry : std::as_const(m_all)) {
        if (!found(entry))
            continue;
        if (m_everything || entry.kind == Entry::App)
            wanted.append(entry);
        else
            ++others;
    }
    // With no search the others are simply not asked for.
    if (m_words.isEmpty())
        others = 0;
    std::sort(wanted.begin(), wanted.end(), [this](const Entry &a, const Entry &b) { return before(a, b); });

    if (keep) {
        // Those that are here in the order they are in, then the new ones.
        QHash<QString, qsizetype> places;
        for (qsizetype row = 0; row < m_rows.size(); ++row)
            places.insert(m_rows.at(row).key, row);
        std::stable_sort(wanted.begin(), wanted.end(), [&places](const Entry &a, const Entry &b) {
            const qsizetype last = places.size();
            return places.value(a.key, last) < places.value(b.key, last);
        });
    }

    const qsizetype before = m_rows.size();
    QSet<QString> keys;
    for (const Entry &entry : std::as_const(wanted))
        keys.insert(entry.key);
    for (qsizetype row = m_rows.size() - 1; row >= 0; --row) {
        if (keys.contains(m_rows.at(row).key))
            continue;
        beginRemoveRows({}, int(row), int(row));
        m_rows.removeAt(row);
        endRemoveRows();
    }
    for (qsizetype row = 0; row < wanted.size(); ++row) {
        const Entry &entry = wanted.at(row);
        qsizetype from = row;
        while (from < m_rows.size() && m_rows.at(from).key != entry.key)
            ++from;
        if (from == m_rows.size()) {
            beginInsertRows({}, int(row), int(row));
            m_rows.insert(row, entry);
            endInsertRows();
            continue;
        }
        if (from != row) {
            beginMoveRows({}, int(from), int(from), {}, int(row));
            m_rows.move(from, row);
            endMoveRows();
        }
        const bool same = looksTheSame(m_rows.at(row), entry);
        m_rows[row] = entry;
        if (!same)
            Q_EMIT dataChanged(index(int(row)), index(int(row)));
    }
    if (m_rows.size() != before)
        Q_EMIT countChanged();
    if (others != m_others) {
        m_others = others;
        Q_EMIT othersChanged();
    }
}

void ActivityList::update(const QList<Entry> &entries)
{
    m_all = entries;
    weigh(false);
    arrange(m_steady);
}

void ActivityList::setEverything(bool everything)
{
    if (everything == m_everything)
        return;
    m_everything = everything;
    arrange(false);
    Q_EMIT everythingChanged();
}

void ActivityList::setSearch(const QString &search)
{
    if (search == m_search)
        return;
    m_search = search;
    m_words = SearchText::words(search);
    arrange(false);
    Q_EMIT searchChanged();
}

void ActivityList::setSteady(bool steady)
{
    if (steady == m_steady)
        return;
    m_steady = steady;
    if (!steady)
        arrange(false);
    Q_EMIT steadyChanged();
}

void ActivityList::orderBy(ActivityList::Column column)
{
    if (column == m_column) {
        m_descending = !m_descending;
    } else {
        m_column = column;
        m_descending = column == Processor || column == Memory;
    }
    weigh(true);
    arrange(false);
    Q_EMIT orderChanged();
}

int ActivityList::rowOf(const QString &key) const
{
    for (qsizetype row = 0; row < m_rows.size(); ++row) {
        if (m_rows.at(row).key == key)
            return int(row);
    }
    return -1;
}

QString ActivityList::keyAt(int row) const
{
    return row >= 0 && row < m_rows.size() ? m_rows.at(row).key : QString();
}

const Entry *ActivityList::entry(const QString &key) const
{
    for (const Entry &entry : m_all) {
        if (entry.key == key)
            return &entry;
    }
    return nullptr;
}

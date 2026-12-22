#include "appsearch.h"
#include "apps.h"
#include "logging.h"

#include <QElapsedTimer>
#include <QFileInfo>

using namespace Qt::StringLiterals;

AppSearch::AppSearch(QObject *parent)
    : QAbstractListModel(parent)
{
    connect(Apps::instance(), &Apps::changed, this, [this] {
        // The indices into the list change: start the results again.
        const bool had = !m_results.isEmpty();
        beginResetModel();
        m_results.clear();
        readApps();
        endResetModel();
        if (had)
            Q_EMIT countChanged();
        update();
    });
    readApps();
}

QString AppSearch::fold(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_KD);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        out += c;
    }
    return out.toCaseFolded();
}

QStringList AppSearch::words(const QString &text)
{
    QStringList list;
    QString word;
    QChar previous;
    auto flush = [&] {
        if (!word.isEmpty())
            list << fold(word);
        word.clear();
    };
    for (const QChar c : text) {
        if (!c.isLetterOrNumber()) {
            flush();
        } else {
            // A capital after a small letter starts a word: TextEditor.
            if (c.isUpper() && previous.isLower())
                flush();
            word += c;
        }
        previous = c;
    }
    flush();
    return list;
}

AppSearch::Candidate AppSearch::candidate(const DesktopEntry &entry)
{
    Candidate c;
    c.id = entry.id;
    c.name = entry.name;
    c.subtitle = !entry.genericName.isEmpty() && entry.genericName != entry.name ? entry.genericName : entry.comment;
    c.icon = entry.icon;
    c.foldedName = fold(entry.name);
    c.nameWords = words(entry.name);
    c.genericWords = words(entry.genericName);
    for (const QString &keyword : entry.keywords)
        c.keywordWords << words(keyword);
    const QStringList args = Apps::execArguments(entry);
    if (!args.isEmpty())
        c.programWords = words(QFileInfo(args.first()).fileName()) << fold(QFileInfo(args.first()).fileName());
    for (const QString &category : entry.categories)
        c.categoryWords << words(category);
    c.commentWords = words(entry.comment);
    return c;
}

int AppSearch::score(const Candidate &c, const QStringList &queryWords)
{
    auto begins = [](const QStringList &list, const QString &word) {
        for (const QString &w : list)
            if (w.startsWith(word))
                return true;
        return false;
    };
    int total = 0;
    for (const QString &word : queryWords) {
        int best = 0;
        if (c.foldedName.startsWith(word))
            best = 1000;
        else if (begins(c.nameWords, word))
            best = 800;
        else if (c.foldedName.contains(word))
            best = 600;
        else if (begins(c.genericWords, word))
            best = 400;
        else if (begins(c.keywordWords, word))
            best = 350;
        else if (begins(c.programWords, word))
            best = 300;
        else if (begins(c.categoryWords, word))
            best = 200;
        else if (begins(c.commentWords, word))
            best = 100;
        if (best == 0)
            return 0;
        total += best;
    }
    return total;
}

void AppSearch::readApps()
{
    m_candidates.clear();
    for (const DesktopEntry *e : Apps::instance()->shown())
        m_candidates << candidate(*e);
}

void AppSearch::setQuery(const QString &query)
{
    if (query == m_query)
        return;
    m_query = query;
    Q_EMIT queryChanged();
    update();
}

void AppSearch::setLimit(int limit)
{
    limit = std::max(1, limit);
    if (limit == m_limit)
        return;
    m_limit = limit;
    Q_EMIT limitChanged();
    update();
}

void AppSearch::update()
{
    QElapsedTimer clock;
    clock.start();
    QList<qsizetype> next;
    const QStringList queryWords = words(m_query);
    if (!queryWords.isEmpty()) {
        QList<std::pair<int, qsizetype>> scored;
        for (qsizetype i = 0; i < m_candidates.size(); ++i)
            if (const int s = score(m_candidates.at(i), queryWords); s > 0)
                scored.append({s, i});
        // Best first; then the shorter name (the closer match), then by name
        // (the order Apps keeps them in).
        std::stable_sort(scored.begin(), scored.end(), [this](const auto &a, const auto &b) {
            if (a.first != b.first)
                return a.first > b.first;
            return m_candidates.at(a.second).name.size() < m_candidates.at(b.second).name.size();
        });
        for (qsizetype i = 0; i < scored.size() && i < m_limit; ++i)
            next << scored.at(i).second;
    }
    const double matched = clock.nsecsElapsed() / 1e6;
    apply(next);
    if (!m_query.isEmpty())
        qCDebug(lcSearch).noquote().nospace()
            << "search: \"" << m_query << "\" -> " << m_results.size() << " apps in "
            << QString::number(clock.nsecsElapsed() / 1e6, 'f', 2) << " ms (matching "
            << QString::number(matched, 'f', 2) << " ms)";
}

void AppSearch::apply(const QList<qsizetype> &next)
{
    // Row by row, so the rows that stay keep their delegates (and icons):
    // typing more mostly takes rows away.
    const qsizetype before = m_results.size();
    for (qsizetype row = m_results.size() - 1; row >= 0; --row) {
        if (next.contains(m_results.at(row)))
            continue;
        beginRemoveRows({}, int(row), int(row));
        m_results.removeAt(row);
        endRemoveRows();
    }
    for (qsizetype i = 0; i < next.size(); ++i) {
        if (i < m_results.size() && m_results.at(i) == next.at(i))
            continue;
        if (const qsizetype from = m_results.indexOf(next.at(i), i); from > i) {
            beginMoveRows({}, int(from), int(from), {}, int(i));
            m_results.move(from, i);
            endMoveRows();
        } else {
            beginInsertRows({}, int(i), int(i));
            m_results.insert(i, next.at(i));
            endInsertRows();
        }
    }
    if (m_results.size() != before)
        Q_EMIT countChanged();
}

int AppSearch::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_results.size());
}

QVariant AppSearch::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Candidate &c = m_candidates.at(m_results.at(index.row()));
    switch (role) {
    case DesktopIdRole: return c.id;
    case Qt::DisplayRole:
    case NameRole: return c.name;
    case SubtitleRole: return c.subtitle;
    case IconRole: return c.icon;
    default: return {};
    }
}

QHash<int, QByteArray> AppSearch::roleNames() const
{
    return {
        {DesktopIdRole, "desktopId"},
        {NameRole, "name"},
        {SubtitleRole, "subtitle"},
        {IconRole, "iconName"},
    };
}

QString AppSearch::desktopIdAt(int row) const
{
    return row >= 0 && row < m_results.size() ? m_candidates.at(m_results.at(row)).id : QString();
}

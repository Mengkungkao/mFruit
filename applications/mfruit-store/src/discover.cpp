#include "discover.h"

#include "logging.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>

#include <algorithm>
#include <utility>

using namespace Qt::StringLiterals;

namespace {
QString file = QStringLiteral(MFRUIT_STORE_DATA_DIR "/discover.json");
} // namespace

AppPicks::AppPicks(AppList *apps, QObject *parent)
    : QAbstractListModel(parent)
    , m_apps(apps)
{
    connect(m_apps, &AppList::appsChanged, this, [this](const QString &package, const QList<int> &roles) {
        for (int row = 0; row < m_ids.size(); ++row) {
            if (package.isEmpty()) {
                Q_EMIT dataChanged(index(0), index(int(m_ids.size()) - 1), roles);
                return;
            }
            if (m_apps->packageOf(m_ids.at(row)) == package)
                Q_EMIT dataChanged(index(row), index(row), roles);
        }
    });
}

void AppPicks::setIds(const QStringList &ids)
{
    if (ids == m_ids)
        return;
    const bool counts = ids.size() != m_ids.size();
    beginResetModel();
    m_ids = ids;
    endResetModel();
    if (counts)
        Q_EMIT countChanged();
}

int AppPicks::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_ids.size());
}

QVariant AppPicks::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    return m_apps->value(m_ids.at(index.row()), role);
}

Discover::Discover(AppList *apps, QObject *parent)
    : QObject(parent)
    , m_apps(apps)
    , m_cardApps(new AppPicks(apps, this))
{
    read();
    connect(m_apps, &AppList::totalChanged, this, &Discover::take);
}

void Discover::setFile(const QString &path)
{
    file = path;
}

void Discover::read()
{
    QFile json(file);
    if (!json.open(QIODevice::ReadOnly)) {
        qCDebug(lcStore).noquote() << "discover:" << file << json.errorString();
        return;
    }
    QJsonParseError error;
    const QJsonObject all = QJsonDocument::fromJson(json.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError) {
        qCWarning(lcStore).noquote() << "discover:" << file << "at" << error.offset << error.errorString();
        return;
    }
    const QJsonArray cards = all.value("cards"_L1).toArray();
    for (const QJsonValue &one : cards) {
        const QString app = one["app"_L1].toString();
        if (app.isEmpty())
            continue;
        QVariantMap words;
        for (const QString &key : {u"heading"_s, u"text"_s, u"color"_s})
            words.insert(key, one[key].toString());
        m_cardsWanted << Card{app, words};
    }
    const QJsonArray rows = all.value("rows"_L1).toArray();
    for (const QJsonValue &one : rows) {
        Row row{one["title"_L1].toString(), one["category"_L1].toString(), {}};
        const QJsonArray apps = one["apps"_L1].toArray();
        for (const QJsonValue &app : apps)
            row.apps << app.toString();
        if (!row.apps.isEmpty())
            m_rowsWanted << row;
    }
}

void Discover::take()
{
    QStringList missing;
    const auto find = [this, &missing](const QString &word) {
        const QString id = m_apps->find(word);
        if (id.isEmpty())
            missing << word;
        return id;
    };
    QStringList cardIds;
    QVariantList cards;
    for (const Card &card : std::as_const(m_cardsWanted)) {
        if (const QString id = find(card.app); !id.isEmpty()) {
            cardIds << id;
            cards << card.words;
        }
    }
    QSet<QString> categories;
    for (const QVariant &category : m_apps->categories())
        categories << category.toMap().value(u"id"_s).toString();
    QList<Row> shown;
    for (const Row &wanted : std::as_const(m_rowsWanted)) {
        Row row{wanted.title, categories.contains(wanted.category) ? wanted.category : QString(), {}};
        for (const QString &word : wanted.apps) {
            if (const QString id = find(word); !id.isEmpty() && !row.apps.contains(id))
                row.apps << id;
        }
        if (!row.apps.isEmpty())
            shown << row;
    }
    // The catalogue was read again, and this is as it was: the page stays.
    if (cardIds == m_cardIds && shown == m_shown)
        return;
    if (m_apps->total() > 0)
        qCDebug(lcStore).noquote() << "discover:" << cards.size() << "cards," << shown.size() << "rows, not there:"
                                   << (missing.isEmpty() ? u"none"_s : missing.join(u' '));
    m_cardIds = cardIds;
    m_shown = shown;
    m_cards = cards;
    m_cardApps->setIds(cardIds);
    const QVariantList before = std::exchange(m_rows, {});
    for (const Row &row : std::as_const(m_shown)) {
        auto *apps = new AppPicks(m_apps, this);
        apps->setIds(row.apps);
        m_rows << QVariantMap{{u"title"_s, row.title}, {u"category"_s, row.category},
                              {u"apps"_s, QVariant::fromValue(apps)}};
    }
    Q_EMIT changed();
    // Nothing shows them now.
    for (const QVariant &row : before)
        row.toMap().value(u"apps"_s).value<AppPicks *>()->deleteLater();
}

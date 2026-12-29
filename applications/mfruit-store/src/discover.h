// What mFruit Store shows first: a few apps that somebody chose, not a
// program, from discover.json, which comes with it. "cards" are large, one app
// each; "rows" have a title, some apps and, for See All, a category:
//
//     { "cards": [{ "app": "org.gimp.GIMP", "heading": "...", "text": "...", "color": "indigo" }],
//       "rows": [{ "title": "...", "category": "graphics", "apps": ["org.gimp.GIMP", "inkscape"] }] }
//
// An app is named as on the command line: by its AppStream ID, its package or
// its desktop file. One that is in no archive is left out.
#pragma once

#include "applist.h"

#include <QAbstractListModel>
#include <QStringList>
#include <QVariantList>
#include <QtQmlIntegration>

// Some apps of AppList, in an order of their own, with its roles.
class AppPicks : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Discover makes them")

    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    explicit AppPicks(AppList *apps, QObject *parent = nullptr);

    // Of apps that are in the list.
    void setIds(const QStringList &ids);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override { return m_apps->roleNames(); }

    // The app of a row; "" when there is no such row.
    Q_INVOKABLE QString idAt(int row) const { return m_ids.value(row); }

Q_SIGNALS:
    void countChanged();

private:
    AppList *m_apps;
    QStringList m_ids;
};

class Discover : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Store.discover is the one there is")

    // The file has no apps to show, or there is none.
    Q_PROPERTY(bool empty READ empty CONSTANT)
    // The cards' apps, and of each {heading, text, color}.
    Q_PROPERTY(AppPicks *cardApps READ cardApps CONSTANT)
    Q_PROPERTY(QVariantList cards READ cards NOTIFY changed)
    // {title, category, apps}: apps is an AppPicks, and category "" when there
    // is none, or no app in it.
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)

public:
    explicit Discover(AppList *apps, QObject *parent = nullptr);

    bool empty() const { return m_cardsWanted.isEmpty() && m_rowsWanted.isEmpty(); }
    AppPicks *cardApps() const { return m_cardApps; }
    QVariantList cards() const { return m_cards; }
    QVariantList rows() const { return m_rows; }

    // For tests: reads this file.
    static void setFile(const QString &path);

Q_SIGNALS:
    void changed();

private:
    struct Card
    {
        QString app;
        QVariantMap words;
    };
    struct Row
    {
        QString title;
        QString category;
        QStringList apps;
        bool operator==(const Row &other) const = default;
    };
    void read();
    // Finds the apps in the list, which is there or was read again.
    void take();

    AppList *m_apps;
    // As they are in the file, and those that are shown.
    QList<Card> m_cardsWanted;
    QList<Row> m_rowsWanted;
    QList<Row> m_shown;
    QStringList m_cardIds;
    AppPicks *m_cardApps;
    QVariantList m_cards;
    QVariantList m_rows;
};

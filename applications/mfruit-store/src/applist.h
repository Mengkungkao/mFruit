// mFruit Store's list of apps, for QML: all of them by name, or those that
// filter lets through; or, while something is typed, what search finds among
// all of them, best first.
//
// Search ignores case, accents and signs. Every word typed has to begin a
// word of the app's name, or be inside its name (from three letters), or
// begin one of its keywords or a word of its summary. An app whose name
// begins with what was typed comes first, then the others in that order;
// apps that are as good stay in the order of their names.
#pragma once

#include "appcatalogue.h"

#include <QAbstractListModel>
#include <QSet>
#include <QUrl>
#include <QVariantMap>
#include <QtQmlIntegration>

class AppList : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Store.apps is the one there is")

    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    // Whether something was typed: spaces alone are nothing.
    Q_PROPERTY(bool searching READ searching NOTIFY queryChanged)
    // "" for all, "installed", "updates" for those with a newer version, or a
    // category's ID. Search looks everywhere.
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    // The categories with an app in them: id, name, count.
    Q_PROPERTY(QVariantList categories READ categories NOTIFY totalChanged)
    // The rows, and the apps there are in all.
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(int total READ total NOTIFY totalChanged)

public:
    enum Role {
        AppIdRole = Qt::UserRole + 1,
        NameRole,
        SummaryRole,
        IconRole,
        InstalledRole,
        UpdateRole,      // there is a newer version
        OpensRole,       // it can be opened, once it is installed
        ActivityRole,    // Software::Activity: what is being done to it
        ProgressRole,    // of that, from 0 to 1, or -1
        CancellableRole, // whether that can be
        OriginRole, // "pi-apps", "mfruit", or "" for Debian's
    };
    Q_ENUM(Role)

    explicit AppList(QObject *parent = nullptr);

    // By name, as AppCatalogue::read() gives them.
    void setApps(const QList<StoreApp> &apps);
    // The names of the packages that are installed. The rows of apps that
    // came or went move.
    void setInstalled(const QSet<QString> &packages);

    // The packages with a newer version.
    void setUpdates(const QSet<QString> &packages);
    // What is being done to a package.
    struct Doing
    {
        int activity = 0;
        double progress = -1;
        bool cancellable = false;
        bool operator==(const Doing &other) const = default;
    };
    void setDoing(const QString &package, const Doing &doing);

    QString query() const { return m_query; }
    void setQuery(const QString &query);
    bool searching() const { return !m_query.trimmed().isEmpty(); }
    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);
    QVariantList categories() const;
    int total() const { return int(m_apps.size()); }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // The app of a row; "" past the end.
    Q_INVOKABLE QString idAt(int row) const;
    // One of its roles, of an app that need not be in a row; and its package.
    QVariant value(const QString &id, int role) const;
    QString packageOf(const QString &id) const;
    // Whether a package has an app in the list.
    bool has(const QString &package) const { return m_packages.contains(package); }
    // An app by its ID, its package or its desktop file, with or without
    // ".desktop"; "" when there is none.
    Q_INVOKABLE QString find(const QString &word) const;
    // Everything about one: id, package, name, summary, description (as
    // text), developer, desktopId, icon, origin; and media, section and
    // captions, for AppPictures. Empty when there is none.
    Q_INVOKABLE QVariantMap app(const QString &id) const;

Q_SIGNALS:
    void queryChanged();
    void filterChanged();
    void countChanged();
    void totalChanged();
    // Something about the apps of a package, or for "" of any, whether they
    // are in a row or not.
    void appsChanged(const QString &package, const QList<int> &roles);

private:
    // Of an app: 0 is best, -1 is not found.
    int rank(const StoreApp &app, const QStringList &words, const QString &whole) const;
    QList<int> found() const;
    void rebuild();
    // The rows that come or go now that these apps, by their places in m_apps,
    // are installed or not, or have an update or not.
    void move(const QList<int> &apps);
    // Whether the rows depend on that.
    bool listsChanges() const
    {
        return !searching() && (m_filter == QLatin1StringView("installed") || m_filter == QLatin1StringView("updates"));
    }
    // Of an app by its place in m_apps.
    QVariant valueAt(int place, int role) const;
    // The rows of a package's apps changed.
    void tell(const QString &package, const QList<int> &roles);
    bool passes(const StoreApp &app) const;
    QUrl icon(const StoreApp &app) const;
    int indexOf(const QString &id) const;

    QList<StoreApp> m_apps;
    QHash<QString, int> m_byId;
    QSet<QString> m_packages;
    QSet<QString> m_installed;
    QSet<QString> m_updates;
    QHash<QString, Doing> m_doing;
    QString m_query;
    QString m_filter;
    // Whether the icon theme has an app's icon: looking takes a while.
    mutable QHash<QString, bool> m_themed;
    // The apps shown, as places in m_apps.
    QList<int> m_rows;
};

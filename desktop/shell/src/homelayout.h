// The home screen's layout: pages of apps and folders, in the order the
// person put them, saved in ~/.config/mfruitos/home.json.
//
// Until the person moves something there is no such file, and the layout is
// made from the installed apps each time: the pages of the first home.json in
// $XDG_CONFIG_DIRS (/etc/xdg/mfruitos/home.json), then the other apps by
// name, then the folders its rules make (the apps of some categories gathered
// in one). Once the person's layout is saved, apps installed later go at the
// end. An app that is removed leaves the pages but keeps its place in the
// file, so it comes back there if it is installed again. The apps pinned to
// the dock are not on the pages, as on a phone.
//
// For QML it is a list model of the items that show, each with the page and
// the slot it is in. Rows stay where they are when items move (only their
// page and slot change), so the icon being dragged is never made again.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

class HomeLayout : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // How many items a page holds: the grid's columns times its rows.
    Q_PROPERTY(int capacity READ capacity WRITE setCapacity NOTIFY capacityChanged)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY pageCountChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // Whether the layout is the person's own (saved, or being changed)
    // rather than the default.
    Q_PROPERTY(bool customised READ customised NOTIFY customisedChanged)

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        FolderRole,
        DesktopIdRole,
        NameRole,
        IconRole,
        PageRole,
        SlotRole,
        // A folder's apps that show: a list of {desktopId, name, iconName}.
        AppsRole,
    };
    Q_ENUM(Role)

    static HomeLayout *instance();
    static HomeLayout *create(QQmlEngine *, QJSEngine *);

    // A home screen that shows the pages has room for this many items on
    // each: with several, a page holds what fits all of them. 0 while it has
    // no size, and one that is gone does not count.
    Q_INVOKABLE void fit(QObject *home, int capacity);

    int capacity() const { return m_capacity; }
    void setCapacity(int capacity);
    int pageCount() const { return std::max<int>(1, m_pages.size()); }
    bool customised() const { return m_customised; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // How many items show on a page, and the key of the one in a slot.
    Q_INVOKABLE int itemCount(int page) const;
    Q_INVOKABLE QString keyAt(int page, int slot) const;
    Q_INVOKABLE bool isFolder(const QString &key) const;
    // The page an item is on, or -1.
    Q_INVOKABLE int pageOf(const QString &key) const;

    // Puts an item in a slot of a page, the items after it moving along;
    // the last one of a page that is then too full goes to the next page.
    // page == pageCount makes a new page; slot -1 is the end of the page.
    Q_INVOKABLE void move(const QString &key, int page, int slot);
    // An app dropped on another: a folder takes the other's place, with
    // both in it, named after what they have in common. Returns its key.
    Q_INVOKABLE QString makeFolder(const QString &key, const QString &ontoKey);
    // An app dropped on a folder goes in at the end.
    Q_INVOKABLE bool addToFolder(const QString &key, const QString &folderKey);
    // Moves the app at one place in a folder to another (places among the
    // apps that show).
    Q_INVOKABLE void moveInFolder(const QString &folderKey, int from, int to);
    // Takes an app out of a folder and puts it on a page, as move() does.
    // A folder with no app left goes. Returns the app's key.
    Q_INVOKABLE QString takeOutOfFolder(const QString &folderKey, const QString &desktopId, int page, int slot);
    // An app from the dock, which it leaves: into a slot of a page, as move()
    // does, out of the folder it was in before. Returns its key, or nothing
    // for an app the home screen does not show.
    Q_INVOKABLE QString takeFromDock(const QString &desktopId, int page, int slot);
    Q_INVOKABLE void renameFolder(const QString &folderKey, const QString &name);
    // Ends a change: drops the pages left empty and saves the layout.
    Q_INVOKABLE void commit();
    // Back to the default layout: the person's file goes.
    Q_INVOKABLE void reset();

    // The file the person's layout is saved in.
    static QString savedPath();
    // A folder's name for an app with these categories (the freedesktop.org
    // main categories) put with an app with the others.
    static QString folderName(const QStringList &categories, const QStringList &others);
    // Reads the saved layout, or makes the default one, again.
    void reload();
    // The layout as it is saved, apps that do not show included.
    QJsonObject toJson() const;
    // The pages as they show, for the log and the tests:
    // "[Chromium, VLC, Settings{Appearance, Keyboard}] [Scratch]".
    Q_INVOKABLE QString describe() const;

Q_SIGNALS:
    void capacityChanged();
    void pageCountChanged();
    void countChanged();
    void customisedChanged();

private:
    void fitAll();
    explicit HomeLayout(QObject *parent = nullptr);

    struct Item
    {
        QString key;       // "app:" and the desktop file ID, or "folder:" and a number
        QString desktopId; // an app's
        bool folder = false;
        QString name;      // a folder's
        QStringList apps;  // a folder's desktop file IDs, in order
    };
    // What QML has of a row.
    struct Shown
    {
        int page = -1;
        int slot = -1;
        QString name;
        QString icon;
        QVariantList apps;
        bool operator==(const Shown &) const = default;
    };

    void refresh();
    void buildDefault();
    void readPages(const QJsonArray &pages);
    void placeNewApps();
    void append(const QString &key);
    void dropEmptyPages();
    void overflow(int from);
    void publish();
    void beginChange();
    void setCustomised(bool customised);
    void save();
    QString newFolderKey();
    bool appShows(const QString &desktopId) const;
    bool shows(const QString &key) const;
    int shownCount(const QStringList &page) const;
    // Where a key is: its page and its index in m_pages (not its slot).
    std::pair<int, int> locate(const QString &key) const;
    void insert(int page, const QString &key, int slot);
    QStringList shownApps(const Item &folder) const;

    QHash<QString, Item> m_items;
    QList<QStringList> m_pages;
    QStringList m_rows;
    QHash<QString, Shown> m_shown;
    QStringList m_pinned;
    QJsonArray m_rules;
    QJsonArray m_defaultPages;
    QHash<QObject *, int> m_homes;
    int m_capacity = 24;
    int m_nextFolder = 1;
    int m_publishedPages = 1;
    bool m_customised = false;
    // A drag is under way: pages it empties stay until it ends.
    bool m_changing = false;
};

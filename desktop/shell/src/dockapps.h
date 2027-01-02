// What the dock shows: the pinned apps that are installed, in the order
// given, then the apps that have windows open and are not pinned. Each row
// says whether the app runs (has a window), how many windows it has and
// whether one of them has focus.
//
// The pinned apps come from the settings (pinned.h). The dock's menu asks
// for an app's state and for changes by its key: rows move while it is open.
#pragma once

#include "deskchoices.h"

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class AppUnits;
class QQmlEngine;
class QJSEngine;
class QTimer;

class DockApps : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(QStringList pinned READ pinned NOTIFY pinnedChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // Goes up with every change: what asks describe() in QML reads it, to
    // be asked again.
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)

public:
    enum Role {
        KeyRole = Qt::UserRole + 1,
        DesktopIdRole,
        NameRole,
        IconRole,
        PinnedRole,
        RunningRole,
        WindowCountRole,
        ActiveRole,
        LaunchingRole,
        // The first app after the pinned ones: the dock puts a divider
        // before it.
        FirstUnpinnedRole,
    };
    Q_ENUM(Role)

    static DockApps *create(QQmlEngine *, QJSEngine *);

    QStringList pinned() const { return m_pinned; }
    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // A tap on the app: starts it if it has no window, brings its window
    // forward if it has, and goes to its next window if one already has
    // focus.
    Q_INVOKABLE void activate(int row);

    int revision() const { return m_revision; }
    // What the menu shows of an app, by its key here or, on the home
    // screen, its desktop file ID: key, name, desktopId (empty when it has
    // no desktop file), pinned, and windows (id, title, active, minimized,
    // maximized). Empty once it has gone.
    Q_INVOKABLE QVariantMap describe(const QString &key) const;
    Q_INVOKABLE void open(const QString &key);
    Q_INVOKABLE void pin(const QString &desktopId);
    Q_INVOKABLE void unpin(const QString &desktopId);
    // Pins an app at a place among the pinned apps that show, itself left
    // out; one that is pinned already moves there. Not one without a
    // desktop file: it could not be started again.
    Q_INVOKABLE bool place(const QString &desktopId, int position);
    // All its windows; the one used last; all its windows, which may ask
    // about what is not saved.
    Q_INVOKABLE void minimize(const QString &key);
    Q_INVOKABLE void setFullScreen(const QString &key, bool full);
    Q_INVOKABLE void quit(const QString &key);
    // Ends the app at once (appunits.h). Whether that can be: terminable()
    // says, a moment after askTerminable().
    Q_INVOKABLE void askTerminable(const QString &desktopId);
    Q_INVOKABLE void terminate(const QString &desktopId);

Q_SIGNALS:
    void pinnedChanged();
    void countChanged();
    void revisionChanged();
    void terminable(const QString &desktopId, bool can);
    void terminateFailed(const QString &name, const QString &why);

private:
    explicit DockApps(QObject *parent = nullptr);
    void rebuild();
    int rowOf(const QString &key) const;
    QList<int> windowIds(const QString &key) const;

    struct Item
    {
        QString key;       // the desktop file ID, or "appid:" and the app ID
        QString desktopId;
        QString name;
        QString icon;
        bool pinned = false;
        bool active = false;
        bool firstUnpinned = false;
        bool launching = false;
        QList<int> windows; // rows in Windows, oldest first
        bool operator==(const Item &) const = default;
    };
    AppUnits *m_units;
    DeskChoices m_choices;
    bool m_showRunning = true;
    int m_revision = 0;
    QStringList m_pinned;
    QList<Item> m_items;
    // Apps started from the dock that have no window yet, until a window
    // comes or ten seconds pass.
    QSet<QString> m_launching;
};

// What the dock shows: the pinned apps that are installed, in the order
// given, then the apps that have windows open and are not pinned. Each row
// says whether the app runs (has a window), how many windows it has and
// whether one of them has focus.
//
// The pinned apps are desktop file IDs in the setting Dock/pinned of
// ~/.config/mfruitos/shell.conf, or of /etc/xdg/mfruitos/shell.conf when the
// person has not set them.
#pragma once

#include <QAbstractListModel>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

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

    // The pinned apps when no setting gives them.
    static QStringList defaultPinned();

Q_SIGNALS:
    void pinnedChanged();
    void countChanged();

private:
    explicit DockApps(QObject *parent = nullptr);
    void readSettings();
    void rebuild();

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
    QStringList m_pinned;
    QList<Item> m_items;
    // Apps started from the dock that have no window yet, until a window
    // comes or ten seconds pass.
    QSet<QString> m_launching;
};

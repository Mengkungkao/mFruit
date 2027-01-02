// The notification server: org.freedesktop.Notifications on the session bus
// (the Desktop Notifications Specification, version 1.2), so notify-send
// and any app's notifications reach the shell. Each one shows as a banner
// for a while, then stays in the list Notification Centre shows until the
// person clears it ("persistence").
//
// How long a banner shows: the app's expire_timeout in milliseconds (at most
// a minute); 5 seconds when it leaves that to the server (-1), or as long as
// the person chose, who may have all of them wait; until the person dismisses
// it when it asks for 0 or is critical. With Do Not Disturb on, only critical
// notifications show a banner; the rest go straight to the list. A
// "transient" notification leaves no trace: when its banner goes, it is
// closed.
//
// The person chooses for each app too (NotificationChoices): no banners, or
// nothing at all. An app is the one its desktop-entry names, or the one
// installed under the name it gives, or that name. What the shell itself has
// to say, the security warnings among it, does not come over D-Bus and goes
// by no app's choice. QuietHours turns Do Not Disturb on and off by the
// clock.
//
// The list is a model, newest first; banners is the part of it showing as
// banners. Bodies are plain text: the server does not say it takes markup.
// Pictures: image-data is kept in memory and drawn through
// image://mfruitnotification/; image-path and app_icon are a file or an
// icon name; desktop-entry gives the app's icon and name.
#pragma once

#include <QAbstractListModel>
#include <QDBusAbstractAdaptor>
#include <QDateTime>
#include <QHash>
#include <QImage>
#include <QSortFilterProxyModel>
#include <QStringList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;
class QTimer;
class NotificationChoices;

class Notifications : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // The shell has org.freedesktop.Notifications on the session bus.
    Q_PROPERTY(bool registered READ registered NOTIFY registeredChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    // Notifications not yet seen in Notification Centre.
    Q_PROPERTY(int unread READ unread NOTIFY unreadChanged)
    // Kept in GNOME's settings (NotificationChoices), or without them in
    // ~/.local/state/mfruitos/shell.ini.
    Q_PROPERTY(bool doNotDisturb READ doNotDisturb WRITE setDoNotDisturb NOTIFY doNotDisturbChanged)
    // The notifications showing as banners, newest first.
    Q_PROPERTY(QAbstractItemModel *banners READ banners CONSTANT)

public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        AppNameRole,
        SummaryRole,
        BodyRole,
        // A picture to draw (image:// or file:), or empty.
        ImageRole,
        // An icon theme name, when there is no picture, or empty.
        IconNameRole,
        // The actions but "default": a list of {key, label}.
        ActionsRole,
        HasDefaultRole,
        UrgencyRole,
        TimeRole,
        BannerRole,
        UnreadRole,
    };
    Q_ENUM(Role)

    // How the spec numbers the reasons for NotificationClosed.
    enum Reason : uint { Expired = 1, Dismissed = 2, Closed = 3, Undefined = 4 };

    static Notifications *instance();
    static Notifications *create(QQmlEngine *, QJSEngine *);
    // onBus false: no D-Bus, for the tests.
    explicit Notifications(bool onBus, QObject *parent = nullptr);
    ~Notifications() override;

    bool registered() const { return m_registered; }
    int unread() const;
    bool doNotDisturb() const { return m_doNotDisturb; }
    void setDoNotDisturb(bool on);
    QAbstractItemModel *banners() const { return m_banners; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    // A notification of the shell's own. Open to QML, for that and the tests.
    Q_INVOKABLE uint notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                            const QString &body, const QStringList &actions, const QVariantMap &hints,
                            int expireTimeout);
    // The work of the D-Bus methods: an app's, as the person chose for it.
    uint notifyFromApp(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                       const QString &body, const QStringList &actions, const QVariantMap &hints,
                       int expireTimeout);
    void closeNotification(uint id);
    static QStringList capabilities();

    // What the person does.
    // Closes it: it leaves the list.
    Q_INVOKABLE void dismiss(uint id);
    // Puts its banner away; it stays in the list.
    Q_INVOKABLE void hideBanner(uint id);
    // Tells the app the action was chosen ("default" for a tap on the
    // notification itself), then closes it unless it is "resident".
    Q_INVOKABLE void invoke(uint id, const QString &key);
    // Closes every one.
    Q_INVOKABLE void clear();
    // Notification Centre was opened: every one has been seen.
    Q_INVOKABLE void markRead();

    // The picture image-data holds, null for none.
    QImage image(uint id) const;
    // A picture from image-data's fields, checked: null if they do not
    // describe one. Big ones are scaled down. Public for the tests.
    static QImage imageFromData(int width, int height, int rowStride, bool hasAlpha, int bitsPerSample, int channels,
                                const QByteArray &data);
    // The banner's time in milliseconds for an expire_timeout and urgency,
    // and the seconds the person chose (0: until closed); 0 shows it until
    // dismissed. Public for the tests.
    static int bannerTime(int expireTimeout, int urgency, int chosen = 5);

Q_SIGNALS:
    void registeredChanged();
    void countChanged();
    void unreadChanged();
    void doNotDisturbChanged();
    // For the D-Bus signals.
    void notificationClosed(uint id, uint reason);
    void actionInvoked(uint id, const QString &key);

private:
    struct Item
    {
        uint id = 0;
        QString appName;
        QString summary;
        QString body;
        QString imageUrl;
        QString iconName;
        QImage image;
        QStringList actions; // key, label, key, label ...
        int urgency = 1;
        bool resident = false;
        bool transient = false;
        QDateTime time;
        bool banner = false;
        bool unread = true;
    };

    uint put(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
             const QString &body, const QStringList &actions, const QVariantMap &hints, int expireTimeout,
             bool banner);
    uint newId();
    // The app's desktop file ID, or its name; empty when it says neither.
    static QString sender(const QString &appName, const QVariantMap &hints);
    void readDoNotDisturb();
    qsizetype rowOf(uint id) const;
    void remove(uint id, uint reason);
    void showBanner(Item &item, int milliseconds);
    void stopTimer(uint id);
    void bannerTimedOut(uint id);
    void changedRow(qsizetype row);
    static QString settingsPath();

    QList<Item> m_items; // newest first
    QHash<uint, QTimer *> m_timers;
    uint m_lastId = 0;
    uint m_imageSerial = 0;
    bool m_registered = false;
    bool m_doNotDisturb = false;
    NotificationChoices *m_choices;
    QAbstractItemModel *m_banners;
};

// The banners: the rows of Notifications showing as one.
class NotificationBanners : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit NotificationBanners(Notifications *source);
    int count() const { return rowCount(); }

Q_SIGNALS:
    void countChanged();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;
};

// The D-Bus face of Notifications.
class NotificationsAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")

public:
    explicit NotificationsAdaptor(Notifications *parent);

public Q_SLOTS:
    QStringList GetCapabilities();
    uint Notify(const QString &app_name, uint replaces_id, const QString &app_icon, const QString &summary,
                const QString &body, const QStringList &actions, const QVariantMap &hints, int expire_timeout);
    void CloseNotification(uint id);
    QString GetServerInformation(QString &vendor, QString &version, QString &spec_version);

Q_SIGNALS:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &action_key);

private:
    Notifications *m_notifications;
};

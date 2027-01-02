#include "notifications.h"
#include "apps.h"
#include "logging.h"
#include "notificationchoices.h"
#include "quiethours.h"

#include <QCoreApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDir>
#include <QFileInfo>
#include <QJSEngine>
#include <QSettings>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
const QString serviceName = u"org.freedesktop.Notifications"_s;
const QString objectPath = u"/org/freedesktop/Notifications"_s;
constexpr int defaultBannerTime = 5000;
const QString doNotDisturbKey = u"Notifications/doNotDisturb"_s;
// Settings shows one for the person to try.
const QString settingsApp = u"org.mfruitos.Settings.desktop"_s;
constexpr int longestBannerTime = 60000;
constexpr int mostKept = 100;
constexpr int largestPicture = 256;

// image-data's (iiibiiay) from a hint.
QImage imageFromHint(const QVariant &value)
{
    if (!value.canConvert<QDBusArgument>())
        return {};
    const QDBusArgument argument = value.value<QDBusArgument>();
    if (argument.currentSignature() != u"(iiibiiay)"_s)
        return {};
    int width = 0, height = 0, rowStride = 0, bitsPerSample = 0, channels = 0;
    bool hasAlpha = false;
    QByteArray data;
    argument.beginStructure();
    argument >> width >> height >> rowStride >> hasAlpha >> bitsPerSample >> channels >> data;
    argument.endStructure();
    return Notifications::imageFromData(width, height, rowStride, hasAlpha, bitsPerSample, channels, data);
}

// A file (a path or a file: URL) that exists, as a URL; empty otherwise.
QString fileUrl(const QString &pathOrUrl)
{
    QString path = pathOrUrl;
    if (path.startsWith(u"file:"_s))
        path = QUrl(path).toLocalFile();
    if (!QDir::isAbsolutePath(path) || !QFileInfo(path).isFile())
        return {};
    return QUrl::fromLocalFile(path).toString();
}
} // namespace

// Notifications -------------------------------------------------------------

Notifications::Notifications(bool onBus, QObject *parent)
    : QAbstractListModel(parent)
    , m_choices(new NotificationChoices(this))
    , m_banners(new NotificationBanners(this))
{
    if (m_choices->available()) {
        // Where the shell kept it before: taken over, once.
        QSettings before(settingsPath(), QSettings::IniFormat);
        if (before.contains(doNotDisturbKey)) {
            if (!m_choices->doNotDisturbChosen() && before.value(doNotDisturbKey).toBool())
                m_choices->setDoNotDisturb(true);
            before.remove(doNotDisturbKey);
        }
        m_doNotDisturb = m_choices->doNotDisturb();
        connect(m_choices, &NotificationChoices::changed, this, &Notifications::readDoNotDisturb);
        new QuietHours(m_choices, settingsPath(), this);
    } else {
        m_doNotDisturb = QSettings(settingsPath(), QSettings::IniFormat).value(doNotDisturbKey).toBool();
    }
    if (!onBus)
        return;

    new NotificationsAdaptor(this);
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        qCWarning(lcNotifications) << "no session bus: apps cannot send notifications -" << bus.lastError().message();
        return;
    }
    if (!bus.registerObject(objectPath, this, QDBusConnection::ExportAdaptors)) {
        qCWarning(lcNotifications) << "cannot put the notification server on the session bus at" << objectPath;
        return;
    }
    // A shell that starts again takes the name from one that has not quite
    // gone.
    const auto reply = bus.interface()->registerService(serviceName,
                                                        QDBusConnectionInterface::ReplaceExistingService,
                                                        QDBusConnectionInterface::AllowReplacement);
    if (!reply.isValid() || reply.value() != QDBusConnectionInterface::ServiceRegistered) {
        qCWarning(lcNotifications) << "cannot take the name" << serviceName
                                   << "on the session bus (another notification server?) -" << reply.error().message();
        return;
    }
    connect(bus.interface(), &QDBusConnectionInterface::serviceUnregistered, this, [this](const QString &name) {
        if (name == serviceName && m_registered) {
            m_registered = false;
            qCWarning(lcNotifications) << "another notification server took" << serviceName;
            Q_EMIT registeredChanged();
        }
    });
    m_registered = true;
    qCDebug(lcNotifications) << "notifications: on the session bus as" << serviceName;
}

Notifications::~Notifications() = default;

Notifications *Notifications::instance()
{
    static Notifications *notifications = new Notifications(true, QCoreApplication::instance());
    return notifications;
}

Notifications *Notifications::create(QQmlEngine *, QJSEngine *)
{
    Notifications *notifications = instance();
    QJSEngine::setObjectOwnership(notifications, QJSEngine::CppOwnership);
    return notifications;
}

QString Notifications::settingsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/mfruitos/shell.ini"_s;
}

int Notifications::unread() const
{
    return int(std::count_if(m_items.cbegin(), m_items.cend(), [](const Item &item) { return item.unread; }));
}

void Notifications::setDoNotDisturb(bool on)
{
    if (on == m_doNotDisturb)
        return;
    if (m_choices->available()) {
        m_choices->setDoNotDisturb(on);
        readDoNotDisturb();
        return;
    }
    QSettings settings(settingsPath(), QSettings::IniFormat);
    settings.setValue(doNotDisturbKey, on);
    settings.sync();
    m_doNotDisturb = on;
    qCDebug(lcNotifications) << "notifications: do not disturb" << (on ? "on" : "off");
    Q_EMIT doNotDisturbChanged();
}

void Notifications::readDoNotDisturb()
{
    const bool on = m_choices->doNotDisturb();
    if (on == m_doNotDisturb)
        return;
    m_doNotDisturb = on;
    qCDebug(lcNotifications) << "notifications: do not disturb" << (on ? "on" : "off");
    Q_EMIT doNotDisturbChanged();
}

int Notifications::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant Notifications::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid | CheckIndexOption::ParentIsInvalid))
        return {};
    const Item &item = m_items.at(index.row());
    switch (role) {
    case IdRole: return item.id;
    case AppNameRole: return item.appName;
    case Qt::DisplayRole:
    case SummaryRole: return item.summary;
    case BodyRole: return item.body;
    case ImageRole: return item.imageUrl;
    case IconNameRole: return item.iconName;
    case ActionsRole: {
        QVariantList actions;
        for (qsizetype i = 0; i + 1 < item.actions.size(); i += 2) {
            if (item.actions.at(i) != u"default"_s)
                actions.append(QVariantMap{{u"key"_s, item.actions.at(i)}, {u"label"_s, item.actions.at(i + 1)}});
        }
        return actions;
    }
    case HasDefaultRole: {
        for (qsizetype i = 0; i + 1 < item.actions.size(); i += 2) {
            if (item.actions.at(i) == u"default"_s)
                return true;
        }
        return false;
    }
    case UrgencyRole: return item.urgency;
    case TimeRole: return item.time;
    case BannerRole: return item.banner;
    case UnreadRole: return item.unread;
    default: return {};
    }
}

QHash<int, QByteArray> Notifications::roleNames() const
{
    return {
        {IdRole, "notificationId"},
        {AppNameRole, "appName"},
        {SummaryRole, "summary"},
        {BodyRole, "body"},
        {ImageRole, "image"},
        {IconNameRole, "iconName"},
        {ActionsRole, "actions"},
        {HasDefaultRole, "hasDefault"},
        {UrgencyRole, "urgency"},
        {TimeRole, "time"},
        {BannerRole, "banner"},
        {UnreadRole, "unread"},
    };
}

QStringList Notifications::capabilities()
{
    return {u"actions"_s, u"body"_s, u"icon-static"_s, u"persistence"_s};
}

int Notifications::bannerTime(int expireTimeout, int urgency, int chosen)
{
    if (urgency >= 2 || expireTimeout == 0 || chosen <= 0)
        return 0;
    const int time = qMin(chosen * 1000, longestBannerTime);
    if (expireTimeout < 0)
        return time;
    // An app may have a reason for a short one, but who chose more time to
    // read has it for every app.
    return qMin(time > defaultBannerTime ? qMax(expireTimeout, time) : expireTimeout, longestBannerTime);
}

QImage Notifications::imageFromData(int width, int height, int rowStride, bool hasAlpha, int bitsPerSample,
                                    int channels, const QByteArray &data)
{
    if (width <= 0 || height <= 0 || width > 4096 || height > 4096 || bitsPerSample != 8
        || (channels != 3 && channels != 4) || rowStride < width * channels)
        return {};
    if (qint64(data.size()) < qint64(rowStride) * (height - 1) + qint64(width) * channels)
        return {};
    const QImage::Format format = channels == 3 ? QImage::Format_RGB888
                                  : hasAlpha    ? QImage::Format_RGBA8888
                                                : QImage::Format_RGBX8888;
    QImage image = QImage(reinterpret_cast<const uchar *>(data.constData()), width, height, rowStride, format).copy();
    if (width > largestPicture || height > largestPicture)
        image = image.scaled(largestPicture, largestPicture, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return image;
}

QImage Notifications::image(uint id) const
{
    const qsizetype row = rowOf(id);
    return row < 0 ? QImage() : m_items.at(row).image;
}

qsizetype Notifications::rowOf(uint id) const
{
    for (qsizetype row = 0; row < m_items.size(); ++row) {
        if (m_items.at(row).id == id)
            return row;
    }
    return -1;
}

void Notifications::changedRow(qsizetype row)
{
    Q_EMIT dataChanged(index(int(row)), index(int(row)));
}

uint Notifications::newId()
{
    if (++m_lastId == 0) // after four billion
        ++m_lastId;
    return m_lastId;
}

QString Notifications::sender(const QString &appName, const QVariantMap &hints)
{
    const QString desktopEntry = hints.value(u"desktop-entry"_s).toString();
    if (!desktopEntry.isEmpty()) {
        const QString id = desktopEntry.endsWith(u".desktop"_s) ? desktopEntry : desktopEntry + u".desktop"_s;
        if (id == settingsApp || Apps::instance()->find(id))
            return id;
    }
    const QString name = appName.simplified();
    if (name.isEmpty())
        return {};
    const QList<const DesktopEntry *> apps = Apps::instance()->shown();
    const auto named = std::find_if(apps.cbegin(), apps.cend(), [&name](const DesktopEntry *entry) {
        return entry->name.compare(name, Qt::CaseInsensitive) == 0;
    });
    return named == apps.cend() ? name : (*named)->id;
}

uint Notifications::notify(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                           const QString &body, const QStringList &actions, const QVariantMap &hints,
                           int expireTimeout)
{
    return put(appName, replacesId, appIcon, summary, body, actions, hints, expireTimeout, true);
}

uint Notifications::notifyFromApp(const QString &appName, uint replacesId, const QString &appIcon,
                                  const QString &summary, const QString &body, const QStringList &actions,
                                  const QVariantMap &hints, int expireTimeout)
{
    NotificationChoices::Show show = NotificationChoices::Banners;
    const QString app = sender(appName, hints);
    if (app != settingsApp) {
        m_choices->add(app);
        show = m_choices->show(app);
    }
    if (show != NotificationChoices::Off)
        return put(appName, replacesId, appIcon, summary, body, actions, hints, expireTimeout,
                   show == NotificationChoices::Banners);

    // Nothing of it, nor of the one it takes the place of. The app has its
    // answer before it hears that it is over.
    const uint id = replacesId && rowOf(replacesId) >= 0 ? replacesId : newId();
    qCDebug(lcNotifications).noquote() << u"notifications: #%1 from \"%2\" not shown (off)"_s.arg(id).arg(appName);
    QTimer::singleShot(0, this, [this, id] {
        if (rowOf(id) >= 0)
            remove(id, Expired);
        else
            Q_EMIT notificationClosed(id, Expired);
    });
    return id;
}

uint Notifications::put(const QString &appName, uint replacesId, const QString &appIcon, const QString &summary,
                        const QString &body, const QStringList &actions, const QVariantMap &hints,
                        int expireTimeout, bool banner)
{
    Item item;
    item.appName = appName;
    item.summary = summary;
    item.body = body;
    item.actions = actions;
    item.urgency = hints.contains(u"urgency"_s) ? qBound(0, hints.value(u"urgency"_s).toInt(), 2) : 1;
    item.resident = hints.value(u"resident"_s).toBool();
    item.transient = hints.value(u"transient"_s).toBool();
    item.time = QDateTime::currentDateTime();

    // The picture: image-data first, then image-path, then app_icon (the
    // spec's order), then the app's own icon.
    for (const QString &key : {u"image-data"_s, u"image_data"_s, u"icon_data"_s}) {
        if (hints.contains(key)) {
            item.image = imageFromHint(hints.value(key));
            if (!item.image.isNull())
                break;
        }
    }
    if (item.image.isNull()) {
        for (const QString &source : {hints.value(u"image-path"_s).toString(), hints.value(u"image_path"_s).toString(),
                                      appIcon}) {
            if (source.isEmpty())
                continue;
            item.imageUrl = fileUrl(source);
            if (item.imageUrl.isEmpty() && !source.contains(u'/'))
                item.iconName = source;
            if (!item.imageUrl.isEmpty() || !item.iconName.isEmpty())
                break;
        }
    }
    const QString desktopEntry = hints.value(u"desktop-entry"_s).toString();
    if (!desktopEntry.isEmpty()) {
        const QString id = desktopEntry.endsWith(u".desktop"_s) ? desktopEntry : desktopEntry + u".desktop"_s;
        if (const DesktopEntry *entry = Apps::instance()->find(id)) {
            if (item.image.isNull() && item.imageUrl.isEmpty() && item.iconName.isEmpty())
                item.iconName = entry->icon;
            if (item.appName.isEmpty())
                item.appName = entry->name;
        }
    }

    const qsizetype old = replacesId ? rowOf(replacesId) : -1;
    if (old >= 0) {
        // In place of the old one, at the top, under the same ID.
        item.id = replacesId;
        stopTimer(replacesId);
        beginRemoveRows({}, int(old), int(old));
        m_items.removeAt(old);
        endRemoveRows();
    } else {
        item.id = newId();
    }
    if (!item.image.isNull())
        item.imageUrl = u"image://mfruitnotification/%1/%2"_s.arg(item.id).arg(++m_imageSerial);

    const bool quiet = !banner || (m_doNotDisturb && item.urgency < 2);
    const int time = bannerTime(expireTimeout, item.urgency, m_choices->bannerSeconds());
    beginInsertRows({}, 0, 0);
    m_items.prepend(item);
    endInsertRows();
    if (!quiet)
        showBanner(m_items.first(), time);
    else if (item.transient)
        // Nowhere to show it: it is over at once.
        QTimer::singleShot(0, this, [this, id = item.id] { remove(id, Expired); });

    qCDebug(lcNotifications).noquote()
        << u"notifications: #%1 from \"%2\": \"%3\""_s.arg(item.id).arg(item.appName, item.summary)
               + (old >= 0 ? u" (replaced)"_s : QString())
        << (!banner ? u"no banner (the person's choice for it)"_s
                  : quiet ? u"no banner (do not disturb)"_s
                  : time ? u"banner for %1 ms"_s.arg(time) : u"banner until dismissed"_s);

    while (m_items.size() > mostKept)
        remove(m_items.last().id, Expired);
    if (old < 0)
        Q_EMIT countChanged();
    Q_EMIT unreadChanged();
    return item.id;
}

void Notifications::showBanner(Item &item, int milliseconds)
{
    item.banner = true;
    changedRow(rowOf(item.id));
    if (milliseconds <= 0)
        return;
    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    timer->setInterval(milliseconds);
    connect(timer, &QTimer::timeout, this, [this, id = item.id] { bannerTimedOut(id); });
    m_timers.insert(item.id, timer);
    timer->start();
}

void Notifications::stopTimer(uint id)
{
    if (QTimer *timer = m_timers.take(id))
        timer->deleteLater();
}

void Notifications::bannerTimedOut(uint id)
{
    stopTimer(id);
    const qsizetype row = rowOf(id);
    if (row < 0)
        return;
    if (m_items.at(row).transient) {
        remove(id, Expired);
        return;
    }
    hideBanner(id);
}

void Notifications::hideBanner(uint id)
{
    stopTimer(id);
    const qsizetype row = rowOf(id);
    if (row < 0 || !m_items.at(row).banner)
        return;
    m_items[row].banner = false;
    changedRow(row);
    qCDebug(lcNotifications).noquote() << u"notifications: #%1 banner gone"_s.arg(id);
}

void Notifications::remove(uint id, uint reason)
{
    stopTimer(id);
    const qsizetype row = rowOf(id);
    if (row < 0)
        return;
    beginRemoveRows({}, int(row), int(row));
    m_items.removeAt(row);
    endRemoveRows();
    qCDebug(lcNotifications).noquote() << u"notifications: #%1 closed (reason %2)"_s.arg(id).arg(reason);
    Q_EMIT countChanged();
    Q_EMIT unreadChanged();
    Q_EMIT notificationClosed(id, reason);
}

void Notifications::closeNotification(uint id)
{
    remove(id, Closed);
}

void Notifications::dismiss(uint id)
{
    remove(id, Dismissed);
}

void Notifications::invoke(uint id, const QString &key)
{
    const qsizetype row = rowOf(id);
    if (row < 0)
        return;
    const QStringList actions = m_items.at(row).actions;
    const bool resident = m_items.at(row).resident;
    bool known = false;
    for (qsizetype i = 0; i + 1 < actions.size(); i += 2)
        known = known || actions.at(i) == key;
    if (!known) {
        hideBanner(id);
        return;
    }
    qCDebug(lcNotifications).noquote() << u"notifications: #%1 action \"%2\""_s.arg(id).arg(key);
    Q_EMIT actionInvoked(id, key);
    if (resident)
        hideBanner(id);
    else
        remove(id, Dismissed);
}

void Notifications::clear()
{
    while (!m_items.isEmpty())
        remove(m_items.first().id, Dismissed);
}

void Notifications::markRead()
{
    bool any = false;
    for (qsizetype row = 0; row < m_items.size(); ++row) {
        if (m_items.at(row).unread) {
            m_items[row].unread = false;
            changedRow(row);
            any = true;
        }
    }
    if (any)
        Q_EMIT unreadChanged();
}

// NotificationBanners -------------------------------------------------------

NotificationBanners::NotificationBanners(Notifications *source)
    : QSortFilterProxyModel(source)
{
    setSourceModel(source);
    setDynamicSortFilter(true);
    connect(this, &QAbstractItemModel::rowsInserted, this, &NotificationBanners::countChanged);
    connect(this, &QAbstractItemModel::rowsRemoved, this, &NotificationBanners::countChanged);
    connect(this, &QAbstractItemModel::modelReset, this, &NotificationBanners::countChanged);
}

bool NotificationBanners::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    return sourceModel()->index(row, 0, parent).data(Notifications::BannerRole).toBool();
}

// NotificationsAdaptor ------------------------------------------------------

NotificationsAdaptor::NotificationsAdaptor(Notifications *parent)
    : QDBusAbstractAdaptor(parent)
    , m_notifications(parent)
{
    connect(parent, &Notifications::notificationClosed, this, &NotificationsAdaptor::NotificationClosed);
    connect(parent, &Notifications::actionInvoked, this, &NotificationsAdaptor::ActionInvoked);
}

QStringList NotificationsAdaptor::GetCapabilities()
{
    return Notifications::capabilities();
}

uint NotificationsAdaptor::Notify(const QString &app_name, uint replaces_id, const QString &app_icon,
                                  const QString &summary, const QString &body, const QStringList &actions,
                                  const QVariantMap &hints, int expire_timeout)
{
    return m_notifications->notifyFromApp(app_name, replaces_id, app_icon, summary, body, actions, hints, expire_timeout);
}

void NotificationsAdaptor::CloseNotification(uint id)
{
    m_notifications->closeNotification(id);
}

QString NotificationsAdaptor::GetServerInformation(QString &vendor, QString &version, QString &spec_version)
{
    vendor = u"mFruit OS"_s;
    version = QStringLiteral(MFRUITOS_SHELL_VERSION);
    spec_version = u"1.2"_s;
    return u"mFruit OS shell"_s;
}

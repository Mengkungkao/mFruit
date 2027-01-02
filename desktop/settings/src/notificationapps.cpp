// GLib's headers come first, in gnomesettings.h.
#include "gnomesettings.h"

#include "logging.h"
#include "notificationapps.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// A desktop file's name, in the person's language, and its icon; no name for
// one that is no app's.
struct Entry
{
    QString name;
    QString icon;
};

Entry readEntry(const QString &path)
{
    Entry entry;
    GKeyFile *file = g_key_file_new();
    if (g_key_file_load_from_file(file, path.toLocal8Bit().constData(), G_KEY_FILE_NONE, nullptr)
        && !g_key_file_get_boolean(file, G_KEY_FILE_DESKTOP_GROUP, G_KEY_FILE_DESKTOP_KEY_HIDDEN, nullptr)) {
        const auto text = [file](const char *key) {
            gchar *value = g_key_file_get_locale_string(file, G_KEY_FILE_DESKTOP_GROUP, key, nullptr, nullptr);
            const QString out = QString::fromUtf8(value);
            g_free(value);
            return out;
        };
        entry.name = text(G_KEY_FILE_DESKTOP_KEY_NAME);
        entry.icon = text(G_KEY_FILE_DESKTOP_KEY_ICON);
    }
    g_key_file_free(file);
    return entry;
}

} // namespace

NotificationApps::NotificationApps(QObject *parent)
    : QObject(parent)
{
}

void NotificationApps::setChoices(NotificationChoices *choices)
{
    if (choices == m_choices)
        return;
    if (m_choices)
        disconnect(m_choices, nullptr, this, nullptr);
    m_choices = choices;
    if (m_choices)
        connect(m_choices, &NotificationChoices::changed, this, &NotificationApps::read);
    Q_EMIT choicesChanged();
    read();
}

QStringList NotificationApps::folders()
{
    QStringList folders;
    for (const QString &data : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
        folders << data + u"/applications"_s;
    // As the shell reads them (Apps): after the person's own.
    const QString os = qEnvironmentVariable("MFRUIT_OS_APPLICATIONS");
    folders.insert(qMin(1, folders.size()), os.isEmpty() ? u"/usr/share/mfruitos/applications"_s : os);
    return folders;
}

QString NotificationApps::desktopFile(const QString &id)
{
    // Any program may have named it: not a path.
    if (id.contains(u'/') || !id.endsWith(u".desktop"_s))
        return {};
    for (const QString &folder : folders()) {
        // kde-mail.desktop may be kde/mail.desktop.
        QString name = id;
        for (qsizetype dash = 0; dash >= 0; dash = name.indexOf(u'-')) {
            if (dash > 0)
                name[dash] = u'/';
            const QString path = folder + u'/' + name;
            if (QFileInfo(path).isFile())
                return path;
        }
    }
    return {};
}

void NotificationApps::read()
{
    QVariantList list;
    for (const QString &id : m_choices ? m_choices->apps() : QStringList()) {
        Entry entry{id, {}};
        if (id.endsWith(u".desktop"_s)) {
            const QString path = desktopFile(id);
            entry = path.isEmpty() ? Entry() : readEntry(path);
            if (entry.name.isEmpty())
                continue;
        }
        list.append(QVariantMap{{u"id"_s, id}, {u"name"_s, entry.name}, {u"icon"_s, entry.icon}});
    }
    std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
        const QString one = a.toMap().value(u"name"_s).toString();
        const QString two = b.toMap().value(u"name"_s).toString();
        const int order = one.compare(two, Qt::CaseInsensitive);
        return order != 0 ? order < 0 : a.toMap().value(u"id"_s).toString() < b.toMap().value(u"id"_s).toString();
    });
    if (list == m_list)
        return;
    m_list = list;
    Q_EMIT listChanged();
}

void NotificationApps::tryOne()
{
    QDBusMessage call = QDBusMessage::createMethodCall(u"org.freedesktop.Notifications"_s,
                                                       u"/org/freedesktop/Notifications"_s,
                                                       u"org.freedesktop.Notifications"_s, u"Notify"_s);
    // transient: it is no news, so it does not stay in Notification Centre.
    call.setArguments({tr("Settings"), m_tried, u"org.mfruitos.Settings"_s, tr("This Is a Banner"),
                       tr("An app\u2019s notification shows like this."), QStringList(),
                       QVariantMap{{u"desktop-entry"_s, u"org.mfruitos.Settings"_s}, {u"transient"_s, true}}, -1});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call, 5000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcSettings) << "notifications: cannot show one -" << reply.error().message();
            Q_EMIT failed(tr("Nothing on this desktop shows notifications right now."));
            return;
        }
        m_tried = reply.value();
    });
}

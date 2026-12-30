// GLib uses "signals" as a name, which Qt's headers make a keyword: it comes
// first.
#include <gio/gdesktopappinfo.h>

#include "names.h"

#include "logging.h"
#include "systemdunits.h"

#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>

#include <pwd.h>

using namespace Qt::StringLiterals;

namespace {

const QString coreService = u"org.mfruitos.Core1"_s;
const QString corePath = u"/org/mfruitos/Core1"_s;
const QString coreApps = u"org.mfruitos.Core1.Apps"_s;

// What an app's windows call themselves: mfruitos-core does not say.
QString windowClass(const QString &id)
{
    GDesktopAppInfo *info = g_desktop_app_info_new(id.toUtf8().constData());
    if (info == nullptr)
        return {};
    const QString name = QString::fromUtf8(g_desktop_app_info_get_startup_wm_class(info));
    g_object_unref(info);
    return name;
}

} // namespace

Names::Names(int me, QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<SystemdUnit>();
    qDBusRegisterMetaType<QList<SystemdUnit>>();
    qDBusRegisterMetaType<QList<QVariantMap>>();
    m_directory.me = me;
    QList<int> users;
    setpwent();
    while (const passwd *entry = getpwent())
        users << int(entry->pw_uid);
    endpwent();
    for (const int user : std::as_const(users)) {
        const QString name = Directory::nameOf(user);
        if (!name.isEmpty())
            m_directory.people.insert(user, name);
    }
}

void Names::start()
{
    QDBusConnection::sessionBus().connect(coreService, corePath, coreApps, u"AppsChanged"_s, this, SLOT(askForApps()));
    askForApps();
    askForUnits(false);
    askForUnits(true);
}

void Names::askForApps()
{
    // Those that are asked for one by one may be there now.
    m_askedApps.clear();
    const auto call = QDBusMessage::createMethodCall(coreService, corePath, coreApps, u"List"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QList<QVariantMap>> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcProcessing).noquote() << "the apps' names are not known:" << reply.error().message();
            return;
        }
        m_directory.apps.clear();
        const QList<QVariantMap> apps = reply.value();
        for (const QVariantMap &app : apps)
            setApp(app);
        qCDebug(lcProcessing) << "names:" << m_directory.apps.size() << "apps";
    });
}

// One that is installed but not shown among the apps is not in the list.
void Names::askForApp(const QString &id)
{
    auto call = QDBusMessage::createMethodCall(coreService, corePath, coreApps, u"Get"_s);
    call << id;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        if (!reply.isError())
            setApp(reply.value());
    });
}

void Names::setApp(const QVariantMap &app)
{
    const QString id = app.value(u"id"_s).toString();
    if (id.isEmpty())
        return;
    m_directory.apps.insert(id, {id, app.value(u"name"_s).toString(), app.value(u"icon"_s).toString(),
                                 app.value(u"terminal"_s).toBool(), windowClass(id)});
}

void Names::askForUnits(bool personal)
{
    auto call = QDBusMessage::createMethodCall(u"org.freedesktop.systemd1"_s, u"/org/freedesktop/systemd1"_s,
                                               u"org.freedesktop.systemd1.Manager"_s, u"ListUnitsByPatterns"_s);
    call << QStringList() << QStringList{u"*.service"_s, u"*.scope"_s};
    const QDBusConnection bus = personal ? QDBusConnection::sessionBus() : QDBusConnection::systemBus();
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, personal] {
        watcher->deleteLater();
        QHash<QString, QString> &units = personal ? m_directory.personalUnits : m_directory.systemUnits;
        const QDBusPendingReply<QList<SystemdUnit>> reply = *watcher;
        if (reply.isError()) {
            qCWarning(lcProcessing).noquote() << "the services' names are not known:" << reply.error().message();
        } else {
            const QList<SystemdUnit> list = reply.value();
            for (const SystemdUnit &unit : list)
                units.insert(unit.name, unit.description);
        }
        // What systemd does not know either has no description.
        const QSet<QString> &asked = personal ? m_askedPersonal : m_askedSystem;
        for (const QString &unit : asked) {
            if (!units.contains(unit))
                units.insert(unit, QString());
        }
    });
}

void Names::lookUp(const QSet<QString> &systemUnits, const QSet<QString> &personalUnits, const QSet<QString> &apps)
{
    const auto isNew = [](const QSet<QString> &units, QSet<QString> *asked) {
        const qsizetype before = asked->size();
        asked->unite(units);
        return asked->size() > before;
    };
    if (isNew(systemUnits, &m_askedSystem))
        askForUnits(false);
    if (isNew(personalUnits, &m_askedPersonal))
        askForUnits(true);
    for (const QString &id : apps) {
        if (!m_askedApps.contains(id)) {
            m_askedApps.insert(id);
            askForApp(id);
        }
    }
}

#include "startupapps.h"

#include "logging.h"
#include "notifications.h"

#include <QDir>
#include <QFile>
#include <QSettings>
#include <QStandardPaths>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {

// An app's name for itself, short and on one line.
QString shortened(const QString &name)
{
    QString text = name.simplified();
    text.removeIf([](QChar c) { return !c.isPrint(); });
    return text.size() > 40 ? text.left(39) + u'…' : text;
}

} // namespace

StartupApps *StartupApps::create(QQmlEngine *, QJSEngine *)
{
    // Of several folders systemd gives, the first.
    return new StartupApps(Apps::instance(), Notifications::instance(),
                           qEnvironmentVariable("RUNTIME_DIRECTORY").section(u':', 0, 0));
}

StartupApps::StartupApps(Apps *apps, Notifications *notifications, const QString &runtime, QObject *parent)
    : QObject(parent)
    , m_apps(apps)
    , m_notifications(notifications)
    , m_runtime(runtime)
    , m_folder(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + u"/autostart"_s)
{
    m_next.setSingleShot(true);
    m_next.setInterval(1500);
    connect(&m_next, &QTimer::timeout, this, &StartupApps::openNext);
    // A file there changed: wait until it is written.
    m_look.setSingleShot(true);
    m_look.setInterval(300);
    connect(&m_look, &QTimer::timeout, this, &StartupApps::look);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_look, qOverload<>(&QTimer::start));
    connect(notifications, &Notifications::actionInvoked, this, [this](uint id) {
        if (m_told.contains(id))
            openSettings();
    });
}

QList<DesktopEntry> StartupApps::read() const
{
    QList<DesktopEntry> entries;
    const QStringList locales = Apps::systemLocales();
    const QDir folder(m_folder);
    for (const QString &id : folder.entryList({u"*.desktop"_s}, QDir::Files)) {
        QFile file(folder.filePath(id));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        DesktopEntry entry = Apps::parse(file.fileName(), id, file.readAll(), locales);
        if (!entry.application || entry.hidden || !entry.opensAtLogin)
            continue;
        if (entry.added) {
            // As the app is now: an update may have changed how it starts.
            const DesktopEntry *app = m_apps->find(id);
            if (!app)
                continue;
            const QString choice = entry.choice;
            entry = *app;
            entry.choice = choice;
        }
        if (m_apps->canStart(entry))
            entries << entry;
    }
    std::sort(entries.begin(), entries.end(), [](const DesktopEntry &a, const DesktopEntry &b) {
        const int order = QString::localeAwareCompare(a.name, b.name);
        return order != 0 ? order < 0 : a.id < b.id;
    });
    return entries;
}

void StartupApps::begin()
{
    if (m_begun)
        return;
    m_begun = true;
    // So that there is a folder to watch.
    if (QDir().mkpath(m_folder))
        m_watcher.addPath(m_folder);
    else
        qCWarning(lcApps) << "startup: cannot make" << m_folder;
    look();

    if (m_runtime.isEmpty()) {
        qCInfo(lcApps) << "startup: not run by its service, so no apps open";
        return;
    }
    const QString mark = m_runtime + u"/startup-apps-opened"_s;
    if (QFile::exists(mark)) {
        qCInfo(lcApps) << "startup: the apps were opened before in this session";
        return;
    }
    // First, so that an app that brings the shell down does not do it again.
    if (QFile file(mark); !file.open(QIODevice::WriteOnly)) {
        qCWarning(lcApps) << "startup: cannot write" << mark << "-" << file.errorString() << "- so no apps open";
        return;
    }
    m_waiting = read();
    qCInfo(lcApps) << "startup:" << m_waiting.size() << "apps to open";
    m_next.start();
}

void StartupApps::openNext()
{
    if (m_waiting.isEmpty()) {
        Q_EMIT finished();
        return;
    }
    m_apps->start(m_waiting.takeFirst());
    m_next.start();
}

void StartupApps::look()
{
    // Those the person knows of.
    QSettings settings(u"mfruitos"_s, u"startup"_s);
    const QString key = u"Told/apps"_s;
    const QStringList told = settings.value(key).toStringList();
    QStringList now;
    QList<DesktopEntry> news;
    for (const DesktopEntry &entry : read()) {
        // Turned on in Settings.
        if (entry.choice == u"on")
            continue;
        now << entry.id;
        if (!told.contains(entry.id))
            news << entry;
    }
    if (now != told) {
        if (now.isEmpty())
            settings.remove(key);
        else
            settings.setValue(key, now);
        settings.sync();
        if (settings.status() != QSettings::NoError)
            qCWarning(lcApps).noquote() << "startup: cannot write" << settings.fileName();
    }
    if (news.isEmpty())
        return;

    QStringList names;
    for (const DesktopEntry &entry : std::as_const(news)) {
        qCInfo(lcApps) << "startup:" << entry.id << "added itself";
        names << shortened(entry.name);
    }
    const bool one = news.size() == 1;
    const QString summary = one ? tr("%1 Opens at Login").arg(names.first())
                                : tr("%1 Apps Open at Login").arg(news.size());
    const QString body = one ? tr("It added itself. You can turn it off in Settings.")
                             : names.join(u", "_s) + u". "_s + tr("They added themselves. You can turn them off in Settings.");
    m_told << m_notifications->notify(tr("Startup Apps"), 0, one ? news.first().icon : u"org.mfruitos.Settings"_s,
                                      summary, body, {u"default"_s, tr("Settings")}, {}, -1);
}

void StartupApps::openSettings() const
{
    const DesktopEntry *app = m_apps->find(u"org.mfruitos.Settings.desktop"_s);
    if (!app)
        return;
    DesktopEntry page = *app;
    page.exec += u" startup-apps"_s;
    m_apps->start(page);
}

#include "piapps.h"

#include "logging.h"
#include "searchtext.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSysInfo>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace {
QString pluginFolder = u"/usr/libexec/mfruitos-store-pi-apps"_s;
QString hiddenFile = u"/usr/share/mfruitos-store-pi-apps/hidden"_s;
QString ownData;
bool isOffered = true;

QString textOf(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

QStringList linesOf(const QString &path)
{
    return textOf(path).split(u'\n', Qt::SkipEmptyParts);
}

QString appsFolder()
{
    return PiApps::dataFolder() + u"/pi-apps/apps/"_s;
}

QSet<QString> hidden()
{
    QSet<QString> names;
    // <name>|<why>, the plugin's own.
    for (const QString &line : linesOf(hiddenFile)) {
        if (!line.startsWith(u'#'))
            names << line.section(u'|', 0, 0);
    }
    for (const QString &line : linesOf(PiApps::dataFolder() + u"/pi-apps/etc/categories"_s)) {
        if (line.section(u'|', 1) == "hidden"_L1)
            names << line.section(u'|', 0, 0);
    }
    return names;
}

// Pi-Apps' own categories, "<name>|<category>/<finer one>", as ours.
QHash<QString, QString> categories()
{
    static const QHash<QString, QString> ours{
        {u"Appearance"_s, u"system"_s},        {u"Creative Arts"_s, u"graphics"_s}, {u"Engineering"_s, u"science"_s},
        {u"Games"_s, u"games"_s},              {u"Internet"_s, u"internet"_s},      {u"Multimedia"_s, u"media"_s},
        {u"Office"_s, u"office"_s},            {u"Programming"_s, u"coding"_s},     {u"Terminals"_s, u"system"_s},
        {u"System Management"_s, u"system"_s}, {u"Tools"_s, u"tools"_s},
    };
    QHash<QString, QString> of;
    for (const QString &line : linesOf(PiApps::dataFolder() + u"/pi-apps/etc/categories"_s))
        of.insert(line.section(u'|', 0, 0), ours.value(line.section(u'|', 1).section(u'/', 0, 0), u"tools"_s));
    return of;
}

// Its scripts are for ARM; the ones for 32 bits are left out.
bool runsHere(const QString &folder)
{
    static const bool arm64 = QSysInfo::currentCpuArchitecture() == "arm64"_L1;
    return arm64
           && (QFile::exists(folder + u"/install"_s) || QFile::exists(folder + u"/install-64"_s)
               || QFile::exists(folder + u"/packages"_s));
}
} // namespace

namespace PiApps {

QString script()
{
    return pluginFolder + u"/pi-apps"_s;
}

bool there()
{
    return QFileInfo(script()).isExecutable();
}

QString dataFolder()
{
    if (!ownData.isEmpty())
        return ownData;
    // As the script has it.
    const QString data = qEnvironmentVariable("XDG_DATA_HOME");
    return (data.isEmpty() ? QDir::homePath() + u"/.local/share"_s : data) + u"/mfruit-store"_s;
}

QList<StoreApp> read(const QList<StoreApp> &debian)
{
    if (!there())
        return {};
    QElapsedTimer timer;
    timer.start();
    QSet<QString> names;
    QSet<QString> packages;
    for (const StoreApp &app : debian) {
        names << app.nameCompact;
        packages << app.package;
    }
    const QSet<QString> without = hidden();
    const QHash<QString, QString> in = categories();

    QList<StoreApp> apps;
    const QStringList folders = QDir(appsFolder()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QString &name : folders) {
        const QString folder = appsFolder() + name;
        if (without.contains(name) || names.contains(SearchText::compact(name)) || !runsHere(folder))
            continue;
        // "package other-package | instead-of-it"
        const QStringList needs = textOf(folder + u"/packages"_s).simplified().split(u' ', Qt::SkipEmptyParts);
        if (std::any_of(needs.cbegin(), needs.cend(), [&](const QString &need) { return packages.contains(need); }))
            continue;
        StoreApp app;
        app.id = prefix + name;
        app.package = app.id;
        app.name = name;
        app.origin = origin;
        app.categories = {in.value(name, u"tools"_s)};
        QStringList lines = textOf(folder + u"/description"_s).trimmed().split(u'\n');
        app.summary = lines.takeFirst().simplified();
        // The menu that it speaks of is Raspberry Pi OS's.
        lines.removeIf([](const QString &line) { return line.startsWith("To run from Menu"_L1, Qt::CaseInsensitive); });
        app.description = lines.join(u'\n').trimmed();
        const QString icon = folder + u"/icon-64.png"_s;
        if (QFile::exists(icon))
            app.iconFile = icon;
        app.index();
        apps << app;
    }
    qCDebug(lcStore) << "Pi-Apps:" << apps.size() << "apps in" << timer.elapsed() << "ms";
    return apps;
}

StoreApp itself()
{
    StoreApp app;
    app.id = u"org.mfruitos.Store.PiApps"_s;
    app.package = u"mfruitos-store-pi-apps"_s;
    app.name = u"Pi-Apps"_s;
    app.summary = u"Adds about 190 more apps to mFruit Store"_s;
    app.description =
        u"<p>Pi-Apps is a project of its own that installs apps for the Raspberry Pi which Debian does not have, such "
        "as Obsidian and Visual Studio Code. With it, they are in mFruit Store's list too, a minute after it is "
        "installed, and say Pi-Apps.</p>"
        "<p>Each comes with a script by the people of Pi-Apps. mFruit OS does not check these scripts, and they get "
        "full control of this computer: that is why your password is asked for each one. Pi-Apps does not officially "
        "support mFruit OS, so some of them may not work.</p>"
        "<p>Removing Pi-Apps leaves the apps that you installed from it on this computer. Remove those first.</p>"_s;
    app.categories = {u"tools"_s};
    app.keywords = {u"more"_s, u"extra"_s, u"plugin"_s};
    app.index();
    return app;
}

QSet<QString> installed()
{
    QSet<QString> packages;
    if (!there())
        return packages;
    const QStringList names = QDir(dataFolder() + u"/pi-apps/data/status"_s).entryList(QDir::Files);
    for (const QString &name : names) {
        if (status(name) == "installed"_L1)
            packages << prefix + name;
    }
    return packages;
}

QString status(const QString &name)
{
    return textOf(dataFolder() + u"/pi-apps/data/status/"_s + name).trimmed();
}

bool unfinished(const QString &name)
{
    return QFile::exists(dataFolder() + u"/unfinished/"_s + name);
}

QString desktopId(const QString &name)
{
    // Those that came with it: the one that is called like it, or the first.
    const QStringList files = linesOf(dataFolder() + u"/opens/"_s + name);
    const QString compact = SearchText::compact(name);
    for (const QString &file : files) {
        if (SearchText::compact(file).contains(compact))
            return file;
    }
    return files.value(0);
}

void setFolders(const QString &plugin, const QString &data)
{
    pluginFolder = plugin;
    hiddenFile = plugin + u"/hidden"_s;
    ownData = data;
}

void setOffered(bool offered)
{
    isOffered = offered;
}

bool offered()
{
    return isOffered;
}

} // namespace PiApps

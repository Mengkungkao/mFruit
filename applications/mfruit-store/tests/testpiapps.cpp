#include "testpiapps.h"

#include "piapps.h"
#include "testcatalogue.h"

#include <QDir>
#include <QFile>
#include <QImage>

using namespace Qt::StringLiterals;

namespace {
constexpr auto fakeScript = R"(#!/bin/bash
data=@DATA@
case $1 in
fetch)
	[ -d "$data/pi-apps" ] && exit 0
	[ -d "$data/later" ] || exit 1
	mv "$data/later" "$data/pi-apps"
	echo ::changed
	exit 0 ;;
esac
case $2 in
Waits) echo ::waiting; while [ ! -e "$data/go" ]; do sleep 0.02; done ;;
esac
echo ::running
printf '\033[96mInstalling \033[1m%s\033[0m\r\n10%%\r50%%\r100%%\r\n' "$2"
case $2 in
Broken) echo 'E: it went wrong'; exit 1 ;;
Asks) exit 3 ;;
Obsidian) while [ ! -e "$data/go" ]; do sleep 0.02; done ;;
esac
if [ "$1" = install ]; then
	echo installed >"$data/pi-apps/data/status/$2"
	mkdir -p "$data/opens"; printf 'a-helper.desktop\nobsidian.desktop\n' >"$data/opens/$2"
else
	echo uninstalled >"$data/pi-apps/data/status/$2"
	rm -f "$data/opens/$2"
fi
)";

QString root()
{
    return TestCatalogue::path();
}

QString data()
{
    return root() + u"/pi-apps-data"_s;
}

void write(const QString &path, const QByteArray &text)
{
    QDir().mkpath(path.section(u'/', 0, -2));
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(text);
}

void app(const QString &folder, const QString &name, const QByteArray &description, const QStringList &files)
{
    const QString of = folder + u"/apps/"_s + name;
    write(of + u"/description"_s, description);
    for (const QString &file : files)
        write(of + u'/' + file.section(u'=', 0, 0), file.section(u'=', 1).toUtf8());
    QImage picture(64, 64, QImage::Format_ARGB32);
    picture.fill(QColor(90, 60, 200));
    picture.save(of + u"/icon-64.png"_s);
}
} // namespace

namespace TestPiApps {

void takeAway()
{
    QDir(root() + u"/plugin"_s).removeRecursively();
    QDir(data()).removeRecursively();
    PiApps::setOffered(false);
}

void add(bool fetched)
{
    takeAway();
    const QString plugin = root() + u"/plugin"_s;
    write(plugin + u"/pi-apps"_s, QByteArray(fakeScript).replace("@DATA@", data().toUtf8()));
    QFile::setPermissions(plugin + u"/pi-apps"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    write(plugin + u"/hidden"_s, "# why\nMore RAM|changes the memory\n");
    const QString folder = data() + (fetched ? u"/pi-apps"_s : u"/later"_s);
    app(folder, u"Obsidian"_s,
        "Powerful knowledge base\n\nNotes & <links>.\n\nTo run from Menu: Menu -> Office -> Obsidian\n"
        "To run from Terminal: obsidian\n",
        {u"install-64"_s, u"install-32"_s, u"uninstall"_s});
    app(folder, u"Broken"_s, "Does not work\n", {u"install"_s});
    app(folder, u"Asks"_s, "Asks for a password\n", {u"install"_s});
    app(folder, u"Waits"_s, "Waits\n", {u"install"_s});
    app(folder, u"Zoo"_s, "One of the archives'\n", {u"packages=zoo-pkg\n"_s});
    // Not for the list: hidden by either, 32-bit only, or in Debian's too, by
    // its name or its package.
    app(folder, u"More RAM"_s, "Memory\n", {u"install"_s});
    app(folder, u"template"_s, "Short\n", {u"install"_s});
    app(folder, u"Old"_s, "32-bit\n", {u"install-32"_s});
    app(folder, u"VLC"_s, "Player\n", {u"install"_s});
    app(folder, u"Sound Editor"_s, "Audacity by another name\n", {u"packages=audacity-none | audacity\n"_s});
    write(folder + u"/etc/categories"_s, "Obsidian|Office\ntemplate|hidden\n");
    QDir().mkpath(folder + u"/data/status"_s);
    PiApps::setFolders(plugin, data());
}

void setStatus(const QString &app, const QString &status)
{
    const QString file = data() + u"/pi-apps/data/status/"_s + app;
    if (status.isEmpty())
        QFile::remove(file);
    else
        write(file, status.toUtf8() + '\n');
}

void setUnfinished(const QString &app)
{
    write(data() + u"/unfinished/"_s + app, {});
}

void release()
{
    write(data() + u"/go"_s, {});
}

} // namespace TestPiApps

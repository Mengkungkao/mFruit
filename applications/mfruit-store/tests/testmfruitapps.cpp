#include "testmfruitapps.h"

#include "mfruitapps.h"
#include "testcatalogue.h"

#include <QDir>
#include <QFile>

using namespace Qt::StringLiterals;

namespace {
constexpr auto fakeProgram = R"sh(#!/bin/bash
cd @DATA@ || exit 1
of() { cat "installed/$1" 2>/dev/null; }
app() { # id name category version unfit
	here=$(of "$1") update=false
	[ -n "$here" ] && [ "$here" != "$4" ] && update=true
	printf '{"id":"%s","name":"%s","description":"%s for you","category":"%s","version":"%s","installed":"%s",' \
		"$1" "$2" "$2" "$3" "$4" "$here"
	[ "$1" = org.mfruitos.Maker ] && [ -n "$here" ] && printf '"before":"%s",' "$(cat before 2>/dev/null)"
	printf '"update":%s,"icon":"%s","permissions":["usb-serial","files"],"ports":["8785/tcp","8786/tcp"],' \
		$update "$PWD/maker.svg"
	printf '"size":300000,"unfit":"%s"}' "$5"
}
id=${!#}
case $1 in
available)
	case "$*" in *--json*) ;; *) exit 2 ;; esac
	case "$*" in *--offline*) ;; *) while [ -e slow ]; do sleep 0.02; done; touch fetched ;; esac
	[ -e fetched ] || { echo '{"problem":"there is no catalogue here yet","apps":[]}'; exit 0; }
	printf '{"problem":"","apps":['
	app org.mfruitos.Maker Maker coding "$(cat version)" ""; printf ,
	app org.example.Guest Guest utilities 2.0 ""; printf ,
	app org.example.Elsewhere Elsewhere games 1.0 "it is not for this board"
	echo ']}' ;;
install | update)
	[ "$2" = --yes ] || exit 1
	[ "$id" = org.mfruitos.Maker ] && while [ ! -e go ]; do sleep 0.02; done
	[ -e broken ] && { echo "mfruit-app: cannot fetch it: no connection" >&2; exit 1; }
	[ "$id" = org.mfruitos.Maker ] && cp version "installed/$id" || echo 2.0 >"installed/$id" ;;
rollback)
	[ -e broken ] && { echo "mfruit-app: Maker is open: close it first" >&2; exit 1; }
	cat before >"installed/$id"; rm before ;;
uninstall)
	[ "$id" = org.example.Guest ] && { echo "mfruit-app: Guest is open: close it first" >&2; exit 1; }
	rm "installed/$id" ;;
*) exit 2 ;;
esac
)sh";

QString data()
{
    return TestCatalogue::path() + u"/mfruit-app-data"_s;
}

void write(const QString &path, const QByteArray &text)
{
    QFile file(path);
    if (file.open(QIODevice::WriteOnly))
        file.write(text);
}
} // namespace

namespace TestMFruitApps {

void takeAway()
{
    QDir(data()).removeRecursively();
    MFruitApps::setProgram(data() + u"/mfruit-app"_s);
}

void add(bool fetched)
{
    takeAway();
    QDir().mkpath(data() + u"/installed"_s);
    write(data() + u"/mfruit-app"_s, QByteArray(fakeProgram).replace("@DATA@", data().toUtf8()));
    QFile::setPermissions(data() + u"/mfruit-app"_s, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    write(data() + u"/maker.svg"_s, "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'>"
                                    "<rect width='64' height='64' fill='#e8590c'/></svg>");
    setVersion(u"1.0"_s);
    if (fetched)
        write(data() + u"/fetched"_s, {});
}

void setInstalled(const QString &id, const QString &version)
{
    const QString file = data() + u"/installed/"_s + id;
    if (version.isEmpty())
        QFile::remove(file);
    else
        write(file, version.toUtf8());
}

void setVersion(const QString &version)
{
    write(data() + u"/version"_s, version.toUtf8());
}

void setBefore(const QString &version)
{
    write(data() + u"/before"_s, version.toUtf8());
}

void setBroken()
{
    write(data() + u"/broken"_s, {});
}

void setSlow(bool slow)
{
    if (slow)
        write(data() + u"/slow"_s, {});
    else
        QFile::remove(data() + u"/slow"_s);
}

void release()
{
    write(data() + u"/go"_s, {});
}

} // namespace TestMFruitApps

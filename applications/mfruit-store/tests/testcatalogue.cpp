#include "testcatalogue.h"

#include "appcatalogue.h"
#include "discover.h"
#include "installedpackages.h"
#include "mfruitapps.h"
#include "piapps.h"
#include "softwareupdates.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QSaveFile>
#include <QTemporaryDir>

using namespace Qt::StringLiterals;

namespace {
QHash<QString, QString> packages;

const QTemporaryDir &folder()
{
    static const QTemporaryDir dir;
    return dir;
}
} // namespace

namespace TestCatalogue {

QString path()
{
    return folder().path();
}

void use(const QString &path)
{
    // libappstream keeps what it read in the person's cache.
    qputenv("XDG_CACHE_HOME", (path + u"/cache"_s).toUtf8());
    qputenv("LANG", "C.UTF-8");
    qunsetenv("LANGUAGE");
    qunsetenv("LC_ALL");
    AppCatalogue::setFolder(path + u"/catalogue"_s);
    InstalledPackages::folder = path + u"/dpkg"_s;
    InstalledPackages::quietMs = 20;
    // No plugin, whatever this computer has: see testpiapps.h.
    PiApps::setFolders(path + u"/no-plugin"_s, path + u"/pi-apps-data"_s);
    PiApps::setOffered(false);
    // Nor mfruit-app: see testmfruitapps.h.
    MFruitApps::setProgram(path + u"/mfruit-app-data/mfruit-app"_s);
    Discover::setFile(path + u"/discover.json"_s);
    // No restart is needed, and none noted.
    SoftwareUpdates::setFiles(path + u"/reboot-required"_s, path + u"/updates"_s, path + u"/note"_s);
}

void isolate()
{
    use(path());
    QDir().mkpath(InstalledPackages::folder);
    setEmpty(false);
    setIcons(true);
    setInstalled({});
}

void setEmpty(bool empty)
{
    // libappstream looks at the age of what it kept in whole seconds.
    QDir(folder().filePath(u"cache"_s)).removeRecursively();
    const QString yaml = folder().filePath(u"catalogue/yaml"_s);
    QDir().mkpath(yaml);
    const QString file = yaml + u"/test.yml"_s;
    QFile::remove(file);
    if (!empty)
        QFile::copy(QStringLiteral(SOURCE_DIR "/tests/catalogue/yaml/test.yml"), file);
}

void setIcons(bool there)
{
    QDir(folder().filePath(u"cache"_s)).removeRecursively();
    const QString icons = folder().filePath(u"catalogue/icons"_s);
    QDir(icons).removeRecursively();
    QDir().mkpath(icons);
    if (!there)
        return;
    QDir().mkpath(icons + u"/test-main/64x64"_s);
    QImage picture(64, 64, QImage::Format_ARGB32);
    picture.fill(QColor(255, 136, 0));
    picture.save(icons + u"/test-main/64x64/vlc_vlc.png"_s);
}

void setDiscover(bool there)
{
    const QString file = folder().filePath(u"discover.json"_s);
    QFile::remove(file);
    if (there)
        QFile::copy(QStringLiteral(SOURCE_DIR "/tests/discover.json"), file);
}

void setInstalled(const QHash<QString, QString> &now)
{
    packages = now;
    // As dpkg writes it: a new file in the place of the old one.
    QSaveFile file(InstalledPackages::folder + u"/status"_s);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write("Package: gone\nStatus: deinstall ok config-files\nVersion: 1\n\n");
    for (auto it = now.cbegin(); it != now.cend(); ++it) {
        file.write(u"Package: %1\nStatus: install ok installed\nPriority: optional\nInstalled-Size: 363282\nVersion: %2\n"
                   "Description: a package\n Package: not-one\n\n"_s.arg(it.key(), it.value())
                       .toUtf8());
    }
    file.commit();
}

QHash<QString, QString> installed()
{
    return packages;
}

} // namespace TestCatalogue

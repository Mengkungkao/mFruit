#include "mockplaces.h"

#include <QDir>
#include <QFile>

using namespace Qt::StringLiterals;

MockPlaces::MockPlaces(QObject *parent)
    : QObject(parent)
{
    if (!m_dir.isValid())
        qFatal("no temporary folder");
    reset();
}

void MockPlaces::isolate()
{
    const QString nowhere = u"/nonexistent/mfruit-settings-test"_s;
    StoragePlaces::use({nowhere, nowhere, nowhere, nowhere, {}, nowhere, nowhere,
                        [](const QString &) { return StorageLogic::Space(); }, [] { return QString(); }});
}

void MockPlaces::reset()
{
    QDir dir(m_dir.path());
    for (const QFileInfo &info : dir.entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System
                                                   | QDir::NoDotAndDotDot)) {
        if (!(info.isDir() && !info.isSymLink() ? QDir(info.filePath()).removeRecursively()
                                                : QFile::remove(info.filePath())))
            qFatal("cannot remove %s", qPrintable(info.filePath()));
    }
    m_spaces.clear();
    setSpace(31'268'536'320., 24'400'000'000.);
    m_fileManager = u"pcmanfm.desktop"_s;
    write(u"home/letter"_s, 400'000);
    write(u"home/.local/share/Trash/files/old"_s, 200'000);
    write(u"home/.local/share/Trash/info/old.trashinfo"_s, 60);
    write(u"archives/vlc.deb"_s, 100'000);
    QDir().mkpath(path(u"opt"_s));
    write(u"applications/vlc.desktop"_s, 0);
    // What it says of files, and of every package.
    const auto text = [&](const QString &name, const QByteArray &data) {
        write(name, 0);
        QFile file(path(name));
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            qFatal("cannot write %s", qPrintable(file.fileName()));
    };
    text(u"search"_s, "vlc: /usr/share/applications/vlc.desktop\n");
    text(u"show"_s, "vlc\tvlc\t80000\tinstalled\nvlc\tvlc-plugin-base\t505938\tinstalled\n"
                    "glibc\tlibc6\t12000\tinstalled\n");
    text(u"dpkg-query"_s, "#!/bin/sh\ncd \"$(dirname \"$0\")\" || exit 2\nwhile [ -e hold ]; do sleep 0.05; done\n"
                          "case \"$1\" in --search) cat search ;; --show) cat show ;; *) exit 2 ;; esac\n");
    QFile::setPermissions(path(u"dpkg-query"_s), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    StoragePlaces::use({m_dir.path(), path(u"home"_s), path(u"home/.local/share/Trash"_s), path(u"applications"_s),
                        {path(u"opt"_s)}, path(u"archives"_s), path(u"dpkg-query"_s),
                        [this](const QString &of) { return m_spaces.value(of == m_dir.path() ? u"/"_s : of); },
                        [this] { return m_fileManager; }});
}

void MockPlaces::setSpace(double total, double available, const QString &path)
{
    m_spaces.insert(path, {qulonglong(total), qulonglong(available)});
}

void MockPlaces::write(const QString &name, int size)
{
    const QString file = path(name);
    QDir().mkpath(QFileInfo(file).path());
    QFile out(file);
    if (!out.open(QIODevice::WriteOnly) || out.write(QByteArray(size, 'x')) != size)
        qFatal("cannot write %s", qPrintable(file));
}

bool MockPlaces::exists(const QString &name) const
{
    return QFileInfo::exists(path(name));
}

void MockPlaces::remove(const QString &name)
{
    QFile::remove(path(name));
}

void MockPlaces::holdPackages(bool hold)
{
    if (hold)
        write(u"hold"_s, 0);
    else
        remove(u"hold"_s);
}

void MockPlaces::spoilBin()
{
    // Its folder of files is a link to somewhere else.
    const QString files = path(u"home/.local/share/Trash/files"_s);
    QDir(files).removeRecursively();
    QFile::link(path(u"opt"_s), files);
}

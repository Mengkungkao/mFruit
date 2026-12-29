#include "storagelogic.h"
#include "packagelogic.h"

#include <QDir>
#include <QFile>
#include <QLocale>
#include <algorithm>
#include <cerrno>
#include <fts.h>
#include <memory>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

using namespace Qt::StringLiterals;

namespace {

using Walk = std::unique_ptr<FTS, decltype([](FTS *walk) { fts_close(walk); })>;

// Through a folder and all that is in it, on its own file system.
Walk walk(QByteArray &path)
{
    char *const paths[] = {path.data(), nullptr};
    return Walk(fts_open(paths, FTS_PHYSICAL | FTS_NOCHDIR | FTS_XDEV, nullptr));
}

// What is in a folder; the folder stays.
bool emptyFolder(const QString &folder, QString &problem)
{
    QByteArray path = QFile::encodeName(folder);
    const auto failed = [&](const char *name, int error) {
        if (problem.isEmpty())
            problem = QFile::decodeName(name) + u": "_s + qt_error_string(error);
    };
    const Walk files = walk(path);
    if (!files) {
        failed(path.constData(), errno);
        return false;
    }
    while (FTSENT *file = fts_read(files.get())) {
        switch (file->fts_info) {
        case FTS_D:
            // To look into it and remove what is there. Not the folder that
            // was asked for: that one is the file manager's.
            if (file->fts_level > 0 && (file->fts_statp->st_mode & S_IRWXU) != S_IRWXU)
                chmod(file->fts_accpath, (file->fts_statp->st_mode & 07777) | S_IRWXU);
            break;
        case FTS_DP:
            if (file->fts_level > 0 && rmdir(file->fts_accpath) != 0)
                failed(file->fts_path, errno);
            break;
        case FTS_DNR:
        case FTS_ERR:
        case FTS_NS:
            if (file->fts_errno != ENOENT)
                failed(file->fts_path, file->fts_errno);
            break;
        default:
            if (file->fts_level == 0)
                failed(file->fts_path, ENOTDIR);
            else if (unlink(file->fts_accpath) != 0 && errno != ENOENT)
                failed(file->fts_path, errno);
        }
    }
    return problem.isEmpty();
}

} // namespace

StorageLogic::Space StorageLogic::space(const QString &path)
{
    struct statvfs info = {};
    if (statvfs(QFile::encodeName(path).constData(), &info) != 0)
        return {};
    return {qulonglong(info.f_blocks) * info.f_frsize, qulonglong(info.f_bavail) * info.f_frsize};
}

StorageLogic::Counter::Counter(const QString &root, std::function<bool()> stop)
    : m_stop(std::move(stop))
{
    struct stat info = {};
    if (stat(QFile::encodeName(root).constData(), &info) == 0)
        m_device = info.st_dev;
}

qulonglong StorageLogic::Counter::count(const QString &path, const QStringList &without)
{
    return count(path, without, true);
}

qulonglong StorageLogic::Counter::countFiles(const QString &folder)
{
    return count(folder, {}, false);
}

qulonglong StorageLogic::Counter::count(const QString &path, const QStringList &without, bool folders)
{
    QByteArray start = QFile::encodeName(QDir::cleanPath(path));
    const Walk files = walk(start);
    if (!files)
        return 0;
    QList<QByteArray> skipped;
    for (const QString &folder : without)
        skipped.append(QFile::encodeName(QDir::cleanPath(folder)));
    qulonglong bytes = 0;
    while (FTSENT *file = fts_read(files.get())) {
        if (m_stop && m_stop())
            break;
        // A folder comes twice, as FTS_D and then as FTS_DP, or as FTS_DNR when
        // it cannot be read: it counts the first time.
        if (file->fts_info == FTS_DP || file->fts_info == FTS_DNR || file->fts_info == FTS_NS
            || file->fts_info == FTS_ERR || file->fts_info == FTS_DC)
            continue;
        const struct stat &info = *file->fts_statp;
        if (file->fts_info == FTS_D
            && (info.st_dev != m_device || skipped.contains(QByteArrayView(file->fts_path)))) {
            fts_set(files.get(), file, FTS_SKIP);
            continue;
        }
        if (info.st_dev != m_device)
            continue;
        if (file->fts_info == FTS_D && !folders)
            continue;
        // A folder's count of names is of the folders in it.
        if (file->fts_info != FTS_D && info.st_nlink > 1 && !m_seen.insert(info.st_ino).second)
            continue;
        // In units of 512 bytes, whatever the file system's own are.
        bytes += qulonglong(info.st_blocks) * 512;
    }
    return bytes;
}

QString StorageLogic::sizeText(qulonglong bytes)
{
    if (bytes == 0)
        return u"0 KB"_s;
    if (bytes >= 999'950'000'000ULL)
        return u"%1 TB"_s.arg(QLocale().toString(double(bytes) / 1e12, 'f', 1));
    return packagelogic::sizeText(bytes);
}

QStringList StorageLogic::shownApps(const QString &folder)
{
    QStringList shown;
    const QDir dir(folder);
    for (const QString &name : dir.entryList({u"*.desktop"_s}, QDir::Files, QDir::Name)) {
        QFile file(dir.filePath(name));
        if (!file.open(QIODevice::ReadOnly))
            continue;
        bool entry = false;
        bool hidden = false;
        while (!file.atEnd()) {
            const QByteArray line = file.readLine().trimmed();
            if (line.startsWith('[')) {
                entry = line == "[Desktop Entry]";
            } else if (entry) {
                const qsizetype equals = line.indexOf('=');
                const QByteArray key = line.left(equals).trimmed();
                if ((key == "NoDisplay" || key == "Hidden") && line.mid(equals + 1).trimmed() == "true")
                    hidden = true;
            }
        }
        if (!hidden)
            shown.append(file.fileName());
    }
    return shown;
}

QSet<QString> StorageLogic::owners(const QByteArray &output)
{
    QSet<QString> names;
    for (const QByteArray &line : output.split('\n')) {
        // "name[:architecture][, ...]: /path"; "diversion by ..." is not one.
        const qsizetype end = line.indexOf(": /");
        if (end <= 0 || line.startsWith("diversion "))
            continue;
        for (const QByteArray &package : line.left(end).split(','))
            names.insert(QString::fromLatin1(package.trimmed().split(':').first()));
    }
    return names;
}

qulonglong StorageLogic::packagesSize(const QByteArray &packages, const QSet<QString> &names)
{
    struct Package
    {
        QByteArray source;
        qulonglong kibibytes = 0;
    };
    QList<Package> installed;
    QSet<QByteArray> sources;
    for (const QByteArray &line : packages.split('\n')) {
        const QList<QByteArray> fields = line.split('\t');
        if (fields.size() != 4 || fields.at(3) != "installed")
            continue;
        installed.append({fields.at(0), fields.at(2).toULongLong()});
        if (names.contains(QString::fromLatin1(fields.at(1))))
            sources.insert(fields.at(0));
    }
    qulonglong size = 0;
    for (const Package &package : std::as_const(installed)) {
        if (sources.contains(package.source))
            size += package.kibibytes * 1024;
    }
    return size;
}

bool StorageLogic::emptyBin(const QString &bin, QString &problem)
{
    problem.clear();
    struct stat info = {};
    if (lstat(QFile::encodeName(bin).constData(), &info) != 0) {
        if (errno == ENOENT)
            return true;
        problem = bin + u": "_s + qt_error_string(errno);
        return false;
    }
    if (!S_ISDIR(info.st_mode)) {
        problem = bin + u": "_s + qt_error_string(ENOTDIR);
        return false;
    }
    // The files first: what is left of them still has its name and where it
    // was, in info, and can be put back.
    for (const QString &name : {u"files"_s, u"expunged"_s, u"info"_s}) {
        const QString folder = bin + u'/' + name;
        if (lstat(QFile::encodeName(folder).constData(), &info) != 0)
            continue;
        if (!emptyFolder(folder, problem))
            return false;
    }
    // How big the folders in it were.
    QFile::remove(bin + u"/directorysizes"_s);
    return true;
}

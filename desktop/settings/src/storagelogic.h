// The Storage page's own work, without the page: how much a folder takes up,
// which packages are apps and how big they are, and emptying a Bin.
#pragma once

#include <QByteArray>
#include <QSet>
#include <QString>
#include <QStringList>
#include <functional>
#include <set>
#include <sys/types.h>

namespace StorageLogic {

// The size of a file system and what can still be written to it, in bytes.
struct Space
{
    qulonglong total = 0;
    qulonglong available = 0;
    // The rest: the files, and what the system keeps for itself.
    qulonglong used() const { return total - available; }
};
// Of the one a path is on; nothing when it cannot be told.
Space space(const QString &path);

// Counts what folders take up on the file system that root is on. Links are
// not followed, and a file with several names counts once, whichever folder
// it is found in first. What cannot be read is left out.
class Counter
{
public:
    // stop is asked at every file: true ends the counting.
    explicit Counter(const QString &root, std::function<bool()> stop = {});

    // A folder and all that is in it, or a file; without holds folders that
    // are not to be counted.
    qulonglong count(const QString &path, const QStringList &without = {});
    // The files in a folder, without what the folders themselves take: 0
    // when there are only folders.
    qulonglong countFiles(const QString &folder);

private:
    qulonglong count(const QString &path, const QStringList &without, bool folders);

    dev_t m_device = 0;
    std::function<bool()> m_stop;
    std::set<ino_t> m_seen;
};

// "31.3 GB", in units of 1000, as cards and disks are sold.
QString sizeText(qulonglong bytes);

// The .desktop files in a folder whose programs are shown to people.
QStringList shownApps(const QString &folder);
// The packages in what `dpkg-query -S FILE...` says.
QSet<QString> owners(const QByteArray &output);
// What dpkg-query is to say of every package, for packagesSize.
inline constexpr auto packageFormat = "${source:Package}\t${Package}\t${Installed-Size}\t${db:Status-Status}\n";
// How big the packages called names are, with those made from the same
// sources, in bytes: an app's program is often in another package than its
// icon.
qulonglong packagesSize(const QByteArray &packages, const QSet<QString> &names);

// Removes what is in a Bin (a Trash folder, as in the XDG Trash
// specification) and nothing outside it: links are removed, not followed.
// False, and why, when something is left.
bool emptyBin(const QString &bin, QString &problem);

} // namespace StorageLogic

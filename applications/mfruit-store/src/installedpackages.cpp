#include "installedpackages.h"

#include "logging.h"

#include <QCoreApplication>
#include <QFile>
#include <QPointer>
#include <QThreadPool>

using namespace Qt::StringLiterals;

InstalledPackages::InstalledPackages(QObject *parent)
    : QObject(parent)
{
    m_quiet.setSingleShot(true);
    connect(&m_quiet, &QTimer::timeout, this, &InstalledPackages::refresh);
    // dpkg replaces the file, so the folder is what can be watched.
    if (!m_watcher.addPath(folder))
        qCWarning(lcStore) << "installed: cannot watch" << folder;
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_quiet.start(quietMs); });
}

void InstalledPackages::refresh()
{
    if (m_reading) {
        m_again = true;
        return;
    }
    m_reading = true;
    const QString file = folder + u"/status"_s;
    QThreadPool::globalInstance()->start([self = QPointer(this), file] {
        const Packages packages = read(file);
        QMetaObject::invokeMethod(
            qApp,
            [self, packages] {
                if (!self)
                    return;
                self->m_reading = false;
                const bool different = !self->m_ready || packages.versions != self->versions();
                self->m_ready = true;
                self->m_packages = packages;
                if (different) {
                    qCDebug(lcStore) << "installed:" << packages.versions.size() << "packages";
                    Q_EMIT self->changed();
                }
                if (std::exchange(self->m_again, false))
                    self->refresh();
            },
            Qt::QueuedConnection);
    });
}

InstalledPackages::Packages InstalledPackages::read(const QString &path)
{
    Packages packages;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcStore) << "installed: cannot read" << path << file.errorString();
        return packages;
    }
    QByteArray name;
    QByteArray version;
    uint size = 0;
    bool installed = false;
    const auto end = [&] {
        if (installed && !name.isEmpty()) {
            packages.versions.insert(QString::fromLatin1(name), QString::fromLatin1(version));
            packages.sizes.insert(QString::fromLatin1(name), size);
        }
        name.clear();
        version.clear();
        size = 0;
        installed = false;
    };
    while (!file.atEnd()) {
        const QByteArray line = file.readLine();
        if (line == "\n") {
            end();
        } else if (line.startsWith("Package: ")) {
            name = line.mid(9).trimmed();
        } else if (line.startsWith("Status: ")) {
            // "install ok installed": what is wanted, whether it is well, and
            // what it is, such as config-files for one that was removed.
            installed = line.trimmed().endsWith(" installed");
        } else if (line.startsWith("Version: ")) {
            version = line.mid(9).trimmed();
        } else if (line.startsWith("Installed-Size: ")) {
            size = line.mid(16).trimmed().toUInt();
        }
    }
    end();
    return packages;
}

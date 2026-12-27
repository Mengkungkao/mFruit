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
        const QHash<QString, QString> versions = read(file);
        QMetaObject::invokeMethod(
            qApp,
            [self, versions] {
                if (!self)
                    return;
                self->m_reading = false;
                const bool different = !self->m_ready || versions != self->m_versions;
                self->m_ready = true;
                self->m_versions = versions;
                if (different) {
                    qCDebug(lcStore) << "installed:" << versions.size() << "packages";
                    Q_EMIT self->changed();
                }
                if (std::exchange(self->m_again, false))
                    self->refresh();
            },
            Qt::QueuedConnection);
    });
}

QHash<QString, QString> InstalledPackages::read(const QString &path)
{
    QHash<QString, QString> versions;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qCWarning(lcStore) << "installed: cannot read" << path << file.errorString();
        return versions;
    }
    QByteArray name;
    QByteArray version;
    bool installed = false;
    const auto end = [&] {
        if (installed && !name.isEmpty())
            versions.insert(QString::fromLatin1(name), QString::fromLatin1(version));
        name.clear();
        version.clear();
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
        }
    }
    end();
    return versions;
}

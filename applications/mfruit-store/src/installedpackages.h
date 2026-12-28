// The packages that are installed, with their versions, from the file dpkg
// keeps them in (/var/lib/dpkg/status; deb822(5)), read again when anything
// installs or removes one, apt in a terminal too.
//
// Not from PackageKit: it answers one question at a time, and none while it
// installs something, which can take many minutes.
#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>

class InstalledPackages : public QObject
{
    Q_OBJECT

public:
    explicit InstalledPackages(QObject *parent = nullptr);

    // Reads them, off the main thread; ready() from then on.
    void refresh();
    bool ready() const { return m_ready; }
    // By name, the version in full, such as "1:3.0.24-1".
    const QHash<QString, QString> &versions() const { return m_versions; }

    static QHash<QString, QString> read(const QString &file);

    // For tests: dpkg's folder, and how long it has to be quiet there before
    // the file is read again, as an installation writes it many times.
    static inline QString folder = QStringLiteral("/var/lib/dpkg");
    static inline int quietMs = 1000;

Q_SIGNALS:
    // The first time, and when something is different.
    void changed();

private:
    QHash<QString, QString> m_versions;
    QFileSystemWatcher m_watcher;
    QTimer m_quiet;
    bool m_ready = false;
    bool m_reading = false;
    bool m_again = false;
};

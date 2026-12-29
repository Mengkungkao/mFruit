// For the tests: a computer's folders for Storage and Drives, in a temporary
// folder: a home with a Bin in it, programs, downloaded packages, a
// dpkg-query that says what the test wants, and disks of any size.
//
// isolate() comes first, before anything makes a Storage: until reset() it
// points at folders that do not exist, so that no test can count, or empty,
// what belongs to the person who runs it.
#pragma once

#include "storage.h"

#include <QHash>
#include <QObject>
#include <QTemporaryDir>

class MockPlaces : public QObject
{
    Q_OBJECT

public:
    explicit MockPlaces(QObject *parent = nullptr);

    static void isolate();

    // 6.9 of 31.3 GB in use: 600 MB of apps, 400 KB of files and 200 KB in
    // the Bin, and 100 KB of packages.
    Q_INVOKABLE void reset();
    // The size of the disk with path on it, and what is left, in bytes.
    Q_INVOKABLE void setSpace(double total, double available, const QString &path = QStringLiteral("/"));
    Q_INVOKABLE void write(const QString &name, int size);
    Q_INVOKABLE bool exists(const QString &name) const;
    Q_INVOKABLE void remove(const QString &name);
    // From now on dpkg-query takes its time, until it is let go.
    Q_INVOKABLE void holdPackages(bool hold);
    // A Bin that cannot be emptied.
    Q_INVOKABLE void spoilBin();
    Q_INVOKABLE void setFileManager(const QString &app) { m_fileManager = app; }

    QString path(const QString &name) const { return m_dir.filePath(name); }

private:
    QTemporaryDir m_dir;
    QHash<QString, StorageLogic::Space> m_spaces;
    QString m_fileManager;
};

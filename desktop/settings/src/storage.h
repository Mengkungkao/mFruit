// The space on this computer and what uses it, for the Storage page and for
// General, which says how much is in use.
//
//     Storage { id: storage; active: page.isOpen }
//     ... storage.usedText, storage.parts, storage.emptyBin()
//
// How much is in use is known at once. While active, a thread counts what
// uses it, one part after another; the numbers from the last time stay until
// there are new ones.
#pragma once

#include "storagelogic.h"

#include <QHash>
#include <QObject>
#include <QThreadPool>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>
#include <atomic>

// Where things are on this computer. The tests give folders of their own.
struct StoragePlaces
{
    // The system's file system.
    QString root;
    // The person's folder, and the Bin in it.
    QString home;
    QString bin;
    // The programs' .desktop files, and folders that hold only programs.
    QString applications;
    QStringList programs;
    // The packages apt has downloaded.
    QString packages;
    QString dpkgQuery;
    // The size of a file system: StorageLogic::space.
    std::function<StorageLogic::Space(const QString &)> space;
    // The app that opens folders, by its desktop file's name.
    std::function<QString()> fileManager;

    static StoragePlaces own();
    // Those that Storage and Drives use from now on.
    static const StoragePlaces &current();
    static void use(const StoragePlaces &places);
};

class Storage : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // The page is open: counting, or done.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool measuring READ measuring NOTIFY measuringChanged)
    Q_PROPERTY(bool emptying READ emptying NOTIFY emptyingChanged)
    // "6.9 GB of 31.3 GB", "6.9 GB of 31.3 GB used", "24.4 GB available".
    Q_PROPERTY(QString summary READ summary NOTIFY changed)
    Q_PROPERTY(QString usedText READ usedText NOTIFY changed)
    Q_PROPERTY(QString availableText READ availableText NOTIFY changed)
    // So little is left that updates and apps may not fit.
    Q_PROPERTY(bool almostFull READ almostFull NOTIFY changed)
    // Of all the space, 0 to 1.
    Q_PROPERTY(double fullness READ fullness NOTIFY changed)
    // What uses it: "apps", "files", "packages", "bin" and "system", the
    // rest, in this order, each { id, known, bytes, text, share }: share is
    // of all the space.
    Q_PROPERTY(QVariantList parts READ parts NOTIFY changed)

public:
    explicit Storage(QObject *parent = nullptr);
    ~Storage() override;

    bool active() const { return m_active; }
    void setActive(bool active);
    bool measuring() const { return m_measuring; }
    bool emptying() const { return m_emptying; }
    QString summary() const;
    QString usedText() const;
    QString availableText() const;
    bool almostFull() const;
    double fullness() const;
    QVariantList parts() const;

    // How much is in use, now.
    Q_INVOKABLE void refresh();
    // Counts again.
    Q_INVOKABLE void measure();
    // Removes for good what is in the Bin, then counts again.
    Q_INVOKABLE void emptyBin();
    // The person's folder in the file manager; mFruit Store.
    Q_INVOKABLE void openFiles();
    Q_INVOKABLE void openApps();

Q_SIGNALS:
    void activeChanged();
    void measuringChanged();
    void emptyingChanged();
    void changed();
    // "bin", "files" or "apps" did not work; message says why.
    void failed(const QString &what, const QString &message);

private:
    void stop();
    void count(const StoragePlaces &places, int run);
    static qulonglong countApps(const StoragePlaces &places, StorageLogic::Counter &counter,
                                const std::function<bool()> &stopped);

    // One at a time.
    QThreadPool m_pool;
    // The counting that goes on; one with another number is to stop.
    std::atomic<int> m_run = 0;
    bool m_active = false;
    bool m_measuring = false;
    bool m_emptying = false;
    StorageLogic::Space m_space;
    QHash<QString, qulonglong> m_sizes;
};

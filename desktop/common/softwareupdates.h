// The updates for mFruit OS, Raspberry Pi OS, Debian and the apps from their
// archives, through PackageKit, which finds and installs them with apt.
//
//     SoftwareUpdates { id: updates; active: page is open }
//     ... updates.state, updates.changes, updates.install()
//
// Looks for updates when active turns true: it gets the lists of the
// archives, asks what there is, and has the installation simulated, so what
// it shows is what install() does, removals included. An installation goes
// on when the program ends, and is picked up again when it is started. For
// Settings' Software Update and mFruit Store's Updates.
//
// It logs to the program's own category, MFRUIT_LOG_CATEGORY.
#pragma once

#include "updatelogic.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class PackageKitTransaction;

class SoftwareUpdates : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // Its page is on top.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(State state READ state NOTIFY stateChanged)
    // Looking for updates or installing them, and only installing.
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(bool installing READ installing NOTIFY stateChanged)
    // 0 to 1 of the downloading or the installing, or -1 when not known.
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool canCancel READ canCancel NOTIFY progressChanged)
    // The package being downloaded or installed.
    Q_PROPERTY(QString current READ current NOTIFY progressChanged)
    // What would be updated or added, and removed: {name, version, summary}.
    Q_PROPERTY(QVariantList changes READ changes NOTIFY changesChanged)
    Q_PROPERTY(QStringList removals READ removals NOTIFY changesChanged)
    // How many packages have an update that has to wait for another.
    Q_PROPERTY(int heldBack READ heldBack NOTIFY changesChanged)
    // How much there is to download, as "84 MB"; "" when it is all here.
    Q_PROPERTY(QString downloadSize READ downloadSize NOTIFY changesChanged)
    // How many packages install() updated or added last.
    Q_PROPERTY(int installed READ installed NOTIFY changesChanged)
    // Why the last look or installation did not work; "" when it did.
    Q_PROPERTY(QString problem READ problem NOTIFY problemChanged)
    // Updates were installed that are in use once the computer restarts.
    Q_PROPERTY(bool restartNeeded READ restartNeeded NOTIFY restartNeededChanged)
    // There is no PackageKit on this computer.
    Q_PROPERTY(bool missing READ missing NOTIFY stateChanged)
    // For the list of pages.
    Q_PROPERTY(QString summary READ summary NOTIFY summaryChanged)

public:
    enum State { Unknown, Checking, UpToDate, Available, Preparing, Waiting, Downloading, Installing };
    Q_ENUM(State)

    explicit SoftwareUpdates(QObject *parent = nullptr);

    bool active() const { return m_active; }
    void setActive(bool active);
    State state() const { return m_state; }
    bool busy() const { return m_state == Checking || installing(); }
    bool installing() const { return m_state >= Preparing; }
    double progress() const;
    bool canCancel() const;
    QString current() const { return m_current; }
    QVariantList changes() const;
    QStringList removals() const;
    int heldBack() const { return m_heldBack; }
    QString downloadSize() const { return packagelogic::sizeText(m_downloadSize); }
    int installed() const { return m_installed; }
    QString problem() const { return m_problem; }
    bool restartNeeded() const { return m_restartNeeded; }
    bool missing() const { return m_missing; }
    QString summary() const;

    // Gets the lists of the archives, then looks for updates.
    Q_INVOKABLE void check();
    // Installs everything in changes and removes what is in removals.
    Q_INVOKABLE void install();
    // Stops the download; what is being installed is finished.
    Q_INVOKABLE void cancel();

    // For a program that installs some of them by itself: what is installed
    // now, with versions. When one of the updates was made, or its package
    // went, it looks at what is left, without getting the lists; at once, or
    // once it is active again.
    void setInstalled(const QHash<QString, QString> &versions);

    // Where the system says that a restart is needed, how many updates the
    // daily check of mfruitos-update found, and where it notes that updates
    // wait for a restart. For tests.
    static void setFiles(const QString &rebootRequired, const QString &count, const QString &note);

Q_SIGNALS:
    void activeChanged();
    void stateChanged();
    void progressChanged();
    void changesChanged();
    void problemChanged();
    void restartNeededChanged();
    void summaryChanged();

private:
    void setState(State state);
    void setProblem(const QString &problem);
    void needRestart();
    PackageKitTransaction *begin();
    // An installation that is running already, or a look.
    void joinOrCheck();
    void joinFirst(QStringList paths);
    void follow(PackageKitTransaction *transaction);
    void list();
    void simulate();
    void gone();
    void compareInstalled();

    PackageKitTransaction *m_transaction = nullptr;
    State m_state = Unknown;
    bool m_active = false;
    bool m_missing = false;
    bool m_restartNeeded = false;
    QStringList m_ids;
    QList<updatelogic::Change> m_changes;
    QList<updatelogic::Change> m_next;
    int m_heldBack = 0;
    int m_installed = 0;
    int m_dailyCount = 0;
    qulonglong m_downloadSize = 0;
    QString m_current;
    QString m_problem;
    QElapsedTimer m_checked;
    QHash<QString, QString> m_versions;
    // m_versions came while it was busy; and what it shows is old.
    bool m_compare = false;
    bool m_stale = false;
};

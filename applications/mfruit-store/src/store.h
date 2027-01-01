// mFruit Store: the apps there are, which of them are installed, and the
// packages they are in.
//
// The list is read from the catalogue that came with apt's lists. When there
// is none, or the apps' icons are not there, it gets the lists once, through
// PackageKit, which anyone at the screen may do.
//
// With the plugin for Pi-Apps its apps are in the list too (PiApps), and with
// mfruit-app those in mFruit OS's own format (MFruitApps).
//
// Which updates there are it asks PackageKit after a start; SoftwareUpdates,
// which Settings has too, gets the lists first, and installs all of them. That
// is for the Updates page, and until it was opened nothing is downloaded.
//
// It is made by main(), which keeps the program alive while busy: what was
// asked for is finished when the window is closed.
#pragma once

#include "applist.h"
#include "desktoplook.h"
#include "discover.h"
#include "installedpackages.h"
#include "mfruitapps.h"
#include "softwarepackage.h"
#include "softwareupdates.h"

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QtQmlIntegration>

class Store : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("main() makes the one there is")

    Q_PROPERTY(AppList *apps READ apps CONSTANT)
    // What is shown first.
    Q_PROPERTY(Discover *discover READ discover CONSTANT)
    // There is no list yet; waiting while it waits for another installation
    // to get it.
    Q_PROPERTY(bool loading READ loading NOTIFY changed)
    Q_PROPERTY(bool waiting READ waiting NOTIFY changed)
    // The mFruit apps that are here or known are in the list too. Until then an
    // app that is not found may still come.
    Q_PROPERTY(bool complete READ complete NOTIFY changed)
    // Why there is none, or "".
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
    // Something is being installed, updated or removed.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

    // All updates, of the apps and of everything else. How many packages have
    // one; and those that are in no app of the list, and what comes along:
    // {name, version, summary, added}.
    Q_PROPERTY(SoftwareUpdates *updates READ updates CONSTANT)
    Q_PROPERTY(int updateCount READ updateCount NOTIFY updatesChanged)
    // How many of those are mFruit apps, which updates does not install, but
    // updateApps().
    Q_PROPERTY(int appUpdateCount READ appUpdateCount NOTIFY updatesChanged)
    // updates has looked, with new lists: until then the count is of the lists
    // that were here.
    Q_PROPERTY(bool updatesChecked READ updatesChecked NOTIFY updatesChanged)
    Q_PROPERTY(QVariantList otherUpdates READ otherUpdates NOTIFY updatesChanged)
    // They can be installed: they are known, and no app is being changed.
    Q_PROPERTY(bool canUpdateAll READ canUpdateAll NOTIFY updatesChanged)
    // There are apps of Pi-Apps on this computer, which has no updates here.
    Q_PROPERTY(bool hasPiApps READ hasPiApps NOTIFY changed)

    // How the desktop looks (DesktopLook), for the theme; "" when GNOME's
    // settings are not there.
    Q_PROPERTY(bool dark READ dark NOTIFY lookChanged)
    Q_PROPERTY(QString accent READ accent NOTIFY lookChanged)

public:
    explicit Store(QObject *parent = nullptr);

    AppList *apps() { return &m_apps; }
    Discover *discover() { return &m_discover; }
    bool loading() const { return m_reading || m_refreshing || !m_installed.ready() ? m_apps.total() == 0 : false; }
    bool waiting() const;
    bool complete() const { return m_mfruitLooked && !m_reading && !m_readAgain; }
    QString problem() const { return loading() || m_apps.total() > 0 ? QString() : m_problem; }
    bool busy() const { return m_busy; }
    SoftwareUpdates *updates() { return &m_all; }
    int updateCount() const { return m_updateCount; }
    int appUpdateCount() const { return m_appUpdateCount; }
    bool updatesChecked() const { return m_updatesChecked; }
    QVariantList otherUpdates() const;
    bool canUpdateAll() const { return m_all.state() == SoftwareUpdates::Available && !m_busy; }
    bool hasPiApps() const { return m_hasPiApps; }
    bool dark() const { return m_look.dark(); }
    QString accent() const { return m_look.accent(); }

    // The package of an app, looked at now; null for no such app. Two apps
    // can be in one.
    Q_INVOKABLE Software *package(const QString &appId);
    // From a list: installs an app or updates it, without its page. When that
    // would take something else away, or does not work, getFailed says so.
    Q_INVOKABLE void get(const QString &appId);
    Q_INVOKABLE void cancel(const QString &appId);
    // Updates the mFruit apps that have an update.
    Q_INVOKABLE void updateApps();
    // Starts an installed app, through mfruitos-core.
    Q_INVOKABLE void open(const QString &appId);
    // Gets the lists from the archives and reads them.
    Q_INVOKABLE void reload();
    // Restarts the computer, through mfruitos-system.
    Q_INVOKABLE void restart();

Q_SIGNALS:
    void changed();
    void busyChanged();
    void updatesChanged();
    void lookChanged();
    void restartFailed(const QString &message);
    void openFailed(const QString &message);
    void getFailed(const QString &appId, const QString &name, const QString &problem);

public:
    // How long after a change it asks which updates there are: PackageKit
    // reads all of apt's lists for that. -1 for never, in tests.
    static inline int updatesMs = 1500;

private:
    // The package of an app, made when there is none yet, and not looked at.
    Software *software(const QString &appId);
    void askForUpdates();
    void showUpdates();
    // What all updates turned out to be, and what installing them does to the
    // rows of the apps.
    void takeUpdates();
    void showUpdating();
    void read();
    void refresh();
    void updateBusy();
    // What is installed, for the list: dpkg's, Pi-Apps' and the mFruit apps.
    void showInstalled();
    // mfruit-app said what there is.
    void takeMFruitApps();
    // The plugin came or went, or it is time to look for new apps in it.
    void fetchPiApps();

    AppList m_apps;
    Discover m_discover{&m_apps};
    InstalledPackages m_installed;
    MFruitApps m_mfruit;
    // Those that the list was made with.
    QList<StoreApp> m_mfruitShown;
    // It said so once, or is not there.
    bool m_mfruitLooked = false;
    DesktopLook m_look;
    QHash<QString, Software *> m_packages;
    // The one whose page was opened last.
    Software *m_shown = nullptr;
    QPointer<PackageKitTransaction> m_transaction;
    QString m_problem;
    // Those that were asked for in a list, with their app's ID.
    QHash<Software *, QString> m_got;
    // The packages with a newer version, and the version that was installed
    // when PackageKit said so.
    QHash<QString, QString> m_updates;
    int m_updateCount = 0;
    int m_appUpdateCount = 0;
    bool m_updatesChecked = false;
    SoftwareUpdates m_all;
    // Those that are shown as being updated by it.
    QStringList m_updating;
    QTimer m_updatesTimer;
    QPointer<PackageKitTransaction> m_updatesTransaction;
    bool m_reading = false;
    // Something changed meanwhile.
    bool m_readAgain = false;
    bool m_refreshing = false;
    // The lists were got since the program started.
    bool m_refreshed = false;
    bool m_busy = false;
    // The plugin is installed, and apps of it.
    bool m_piApps = false;
    bool m_hasPiApps = false;
};

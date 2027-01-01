#include "store.h"

#include "logging.h"
#include "mfruitappsoftware.h"
#include "packagekit.h"
#include "packagelogic.h"
#include "piapps.h"
#include "piappssoftware.h"
#include "updatelogic.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QPointer>
#include <QThreadPool>

#include <algorithm>
#include <limits>
#include <memory>
#include <utility>

using namespace Qt::StringLiterals;
using namespace packagelogic;

Store::Store(QObject *parent)
    : QObject(parent)
{
    connect(&m_look, &DesktopLook::changed, this, &Store::lookChanged);
    connect(&m_installed, &InstalledPackages::changed, this, [this] {
        const QHash<QString, QString> &versions = m_installed.versions();
        showInstalled();
        m_all.setInstalled(versions);
        showUpdates();
        if (updatesMs >= 0)
            m_updatesTimer.start(updatesMs);
        if (PiApps::there() != m_piApps) {
            m_piApps = !m_piApps;
            read();
            fetchPiApps();
        }
        // The others look when their page is opened.
        for (auto it = m_packages.cbegin(); it != m_packages.cend(); ++it) {
            auto *package = qobject_cast<SoftwarePackage *>(it.value());
            if (package == nullptr)
                continue;
            package->setInstalledSize(m_installed.size(it.key()));
            if (!package->setInstalled(versions.value(it.key())) && (package == m_shown || package->busy()))
                package->systemChanged();
        }
        Q_EMIT changed();
    });
    m_updatesTimer.setSingleShot(true);
    connect(&m_updatesTimer, &QTimer::timeout, this, &Store::askForUpdates);
    connect(&m_all, &SoftwareUpdates::changesChanged, this, &Store::takeUpdates);
    connect(&m_all, &SoftwareUpdates::stateChanged, this, [this] {
        showUpdating();
        updateBusy();
        Q_EMIT updatesChanged();
    });
    connect(&m_mfruit, &MFruitApps::refreshed, this, &Store::takeMFruitApps);
    m_piApps = PiApps::there();
    m_installed.refresh();
    read();
    fetchPiApps();
    // What is here at once, and then what is new: see takeMFruitApps().
    m_mfruitLooked = !MFruitApps::there();
    m_mfruit.refresh(false);
}

void Store::takeMFruitApps()
{
    if (m_mfruit.apps() != m_mfruitShown) {
        m_mfruitShown = m_mfruit.apps();
        read();
    }
    showInstalled();
    showUpdates();
    if (!m_mfruitLooked) {
        m_mfruitLooked = true;
        Q_EMIT changed();
        m_mfruit.refresh(true);
    }
}

void Store::showInstalled()
{
    const QHash<QString, QString> &versions = m_installed.versions();
    const QSet<QString> piApps = PiApps::installed();
    m_apps.setInstalled(QSet<QString>(versions.keyBegin(), versions.keyEnd()) + piApps + m_mfruit.installed());
    if (m_hasPiApps == piApps.isEmpty()) {
        m_hasPiApps = !m_hasPiApps;
        Q_EMIT changed();
    }
}

void Store::fetchPiApps()
{
    if (!m_piApps)
        return;
    PiAppsSoftware::fetch(this, [this](bool changed) {
        if (changed)
            read();
    });
}

bool Store::waiting() const
{
    return m_transaction && m_transaction->waiting();
}

void Store::read()
{
    // The catalogue is read by one thread at a time.
    if (m_reading) {
        m_readAgain = true;
        return;
    }
    m_reading = true;
    Q_EMIT changed();
    QThreadPool::globalInstance()->start([self = QPointer(this), mfruit = m_mfruit.apps()] {
        QList<StoreApp> apps = AppCatalogue::read();
        // Without the archives' apps, the page says why there are none.
        if (!apps.isEmpty()) {
            apps << PiApps::read(apps);
            apps << mfruit;
            if (PiApps::offered())
                apps << PiApps::itself();
            AppCatalogue::sort(&apps);
        }
        const bool icons = AppCatalogue::hasIcons();
        QMetaObject::invokeMethod(
            qApp,
            [self, apps, icons] {
                if (!self)
                    return;
                self->m_reading = false;
                self->m_apps.setApps(apps);
                if ((apps.isEmpty() || !icons) && !self->m_refreshed) {
                    self->refresh();
                } else if (apps.isEmpty() && self->m_problem.isEmpty()) {
                    self->m_problem = u"The places this computer gets its software from have no list of apps."_s;
                    qCWarning(lcStore).noquote() << self->m_problem;
                }
                if (std::exchange(self->m_readAgain, false))
                    self->read();
                else
                    Q_EMIT self->changed();
            },
            Qt::QueuedConnection);
    });
}

void Store::refresh()
{
    qCDebug(lcStore) << "gets the lists";
    m_refreshed = true;
    m_refreshing = true;
    m_problem.clear();
    m_transaction = new PackageKitTransaction(this);
    m_transaction->setPatient(true);
    connect(m_transaction, &PackageKitTransaction::changed, this, &Store::changed);
    connect(m_transaction, &PackageKitTransaction::error, this, [this](uint code, const QString &details) {
        qCWarning(lcStore).noquote() << "cannot get the lists:" << code << details.trimmed();
        m_problem = problemOf(code, details) == Problem::Offline
                        ? u"This computer is not connected to the internet."_s
                        : u"The list of apps could not be downloaded. Check the internet connection, and that the "
                          "date and time are right."_s;
    });
    const auto end = [this] {
        m_transaction->deleteLater();
        m_refreshing = false;
        // Some of them may have come.
        read();
    };
    connect(m_transaction, &PackageKitTransaction::finished, this, end);
    connect(m_transaction, &PackageKitTransaction::missing, this, [this, end] {
        m_problem = u"PackageKit, which installs apps, is not on this computer."_s;
        end();
    });
    m_transaction->run(u"RefreshCache"_s, {false});
    Q_EMIT changed();
}

void Store::reload()
{
    if (!m_reading && !m_refreshing)
        refresh();
}

Software *Store::software(const QString &appId)
{
    const QVariantMap app = m_apps.app(appId);
    const QString name = app.value(u"package"_s).toString();
    if (name.isEmpty())
        return nullptr;
    Software *&package = m_packages[name];
    if (package != nullptr)
        return package;
    const QString title = app.value(u"name"_s).toString();
    if (app.value(u"origin"_s).toString() == PiApps::origin) {
        package = new PiAppsSoftware(title, this);
        // Only a script says so, not dpkg.
        connect(package, &Software::changed, this, [this, package] {
            if (!package->busy())
                showInstalled();
        });
    } else if (app.value(u"origin"_s).toString() == MFruitApps::origin) {
        package = new MFruitAppSoftware(appId, title, &m_mfruit, this);
    } else {
        auto *debian = new SoftwarePackage(name, title, m_installed.versions().value(name), this);
        debian->setInstalledSize(m_installed.size(name));
        package = debian;
    }
    connect(package, &Software::changed, this, [this, package, name, title] {
        m_apps.setDoing(name, package->busy() ? AppList::Doing{package->activity(), package->progress(),
                                                               package->canCancel()}
                                              : AppList::Doing{});
        updateBusy();
        if (package->busy())
            return;
        if (const QString id = m_got.take(package); !id.isEmpty() && !package->problem().isEmpty())
            Q_EMIT getFailed(id, title, package->problem());
    });
    return package;
}

Software *Store::package(const QString &appId)
{
    Software *package = software(appId);
    if (package == nullptr)
        return nullptr;
    qCDebug(lcStore).noquote() << "showing" << appId << "in" << m_packages.key(package);
    package->look();
    m_shown = package;
    return package;
}

void Store::get(const QString &appId)
{
    Software *package = software(appId);
    if (package == nullptr || package->busy() || m_all.installing())
        return;
    // Its page asks before anything goes.
    if (const QStringList goes = package->replaced(); !goes.isEmpty()) {
        Q_EMIT getFailed(appId, m_apps.app(appId).value(u"name"_s).toString(),
                         u"This would also remove %1."_s.arg(goes.join(u", "_s)));
        return;
    }
    // Nor is one of someone else's installed unseen: its page says what it uses.
    if (m_apps.app(appId).value(u"origin"_s).toString() == MFruitApps::origin && !appId.startsWith(MFruitApps::ours)
        && package->state() != Software::Installed) {
        Q_EMIT getFailed(appId, package->name(),
                         u"This app is not made by mFruit. Open its page to see what it uses, and install it there."_s);
        return;
    }
    qCDebug(lcStore).noquote() << "gets" << appId;
    m_got.insert(package, appId);
    if (package->state() == Software::Installed)
        package->update();
    else
        package->install();
    // There was nothing to do.
    if (!package->busy())
        m_got.remove(package);
}

void Store::updateApps()
{
    const QList<StoreApp> &apps = m_mfruit.apps();
    for (const StoreApp &app : apps) {
        if (!m_mfruit.app(app.id).update)
            continue;
        if (Software *package = software(app.id); package != nullptr && !package->busy()) {
            m_got.insert(package, app.id);
            package->update();
        }
    }
}

void Store::cancel(const QString &appId)
{
    if (Software *package = m_packages.value(m_apps.app(appId).value(u"package"_s).toString()))
        package->cancel();
}

void Store::askForUpdates()
{
    // Again once what runs has ended: that changes what is installed. The page
    // knows more than this, once it was opened.
    if (m_busy || m_updatesTransaction || m_all.state() != SoftwareUpdates::Unknown)
        return;
    auto *transaction = new PackageKitTransaction(this);
    m_updatesTransaction = transaction;
    const auto found = std::make_shared<QHash<QString, QString>>();
    connect(transaction, &PackageKitTransaction::package, this, [this, found](uint info, const QString &id) {
        // Not one that would go back to an older version, or be removed.
        const QString name = packageName(id);
        if (updatelogic::isUpdate(info))
            found->insert(name, m_installed.versions().value(name));
    });
    connect(transaction, &PackageKitTransaction::error, this, [](uint code, const QString &details) {
        qCDebug(lcStore).noquote() << "updates: not known:" << code << details.trimmed();
    });
    connect(transaction, &PackageKitTransaction::finished, this, [this, transaction, found](uint exit) {
        transaction->deleteLater();
        m_updatesTransaction = nullptr;
        if (exit != exitSuccess || m_all.state() == SoftwareUpdates::Available
            || m_all.state() == SoftwareUpdates::UpToDate)
            return;
        qCDebug(lcStore) << "updates:" << found->size();
        m_updates = *found;
        showUpdates();
    });
    connect(transaction, &PackageKitTransaction::missing, transaction, &QObject::deleteLater);
    transaction->run(u"GetUpdates"_s, {QVariant::fromValue(filterNone)});
}

void Store::showUpdates()
{
    // One that has another version by now was updated.
    QSet<QString> packages;
    for (auto it = m_updates.cbegin(); it != m_updates.cend(); ++it) {
        if (!it.value().isEmpty() && m_installed.versions().value(it.key()) == it.value())
            packages << it.key();
    }
    const QSet<QString> mfruit = m_mfruit.updates();
    packages += mfruit;
    m_appUpdateCount = int(mfruit.size());
    m_apps.setUpdates(packages);
    m_updateCount = int(packages.size());
    Q_EMIT updatesChanged();
}

void Store::takeUpdates()
{
    // It could not ask: what was known stays.
    if (m_all.state() == SoftwareUpdates::Unknown)
        return;
    m_updatesChecked = true;
    m_updates.clear();
    const QVariantList changes = m_all.changes();
    for (const QVariant &change : changes) {
        const QString name = change.toMap().value(u"name"_s).toString();
        if (const QString version = m_installed.versions().value(name); !version.isEmpty())
            m_updates.insert(name, version);
    }
    showUpdates();
}

void Store::showUpdating()
{
    // While all are installed, the button of each says so.
    if (m_all.installing() == !m_updating.isEmpty())
        return;
    const QStringList names = m_all.installing() ? m_updates.keys() : std::exchange(m_updating, {});
    for (const QString &name : names) {
        if (const Software *package = m_packages.value(name); package == nullptr || !package->busy())
            m_apps.setDoing(name, m_all.installing() ? AppList::Doing{Software::Preparing, -1, false}
                                                     : AppList::Doing{});
    }
    if (m_all.installing())
        m_updating = names;
}

QVariantList Store::otherUpdates() const
{
    QVariantList others;
    const QVariantList changes = m_all.changes();
    for (const QVariant &change : changes) {
        QVariantMap other = change.toMap();
        const QString name = other.value(u"name"_s).toString();
        const bool added = !m_installed.versions().contains(name);
        if (!added && m_apps.has(name))
            continue;
        other.insert(u"added"_s, added);
        others << other;
    }
    return others;
}

void Store::restart()
{
    QDBusMessage message = QDBusMessage::createMethodCall(u"org.mfruitos.System1"_s, u"/org/mfruitos/System1"_s,
                                                          u"org.mfruitos.System1.Power"_s, u"Reboot"_s);
    message.setInteractiveAuthorizationAllowed(true);
    qCDebug(lcStore) << "restarts the computer";
    // Polkit may ask for a password meanwhile.
    auto *watcher = new QDBusPendingCallWatcher(
        QDBusConnection::systemBus().asyncCall(message, std::numeric_limits<int>::max()), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<> reply = *watcher;
        if (!reply.isError())
            return;
        qCWarning(lcStore).noquote() << "cannot restart:" << reply.error().name() << reply.error().message();
        Q_EMIT restartFailed(u"The computer could not be restarted. Try Restart in Control Centre."_s);
    });
}

void Store::updateBusy()
{
    const bool busy = m_all.installing()
                      || std::any_of(m_packages.cbegin(), m_packages.cend(),
                                     [](const Software *package) { return package->busy(); });
    if (busy == m_busy)
        return;
    m_busy = busy;
    Q_EMIT busyChanged();
    Q_EMIT updatesChanged();
}

void Store::open(const QString &appId)
{
    const QVariantMap app = m_apps.app(appId);
    const Software *package = m_packages.value(app.value(u"package"_s).toString());
    QString desktopId = package != nullptr ? package->opens() : QString();
    if (desktopId.isEmpty())
        desktopId = app.value(u"desktopId"_s).toString();
    // From a list, before its page was ever opened.
    if (desktopId.isEmpty() && app.value(u"origin"_s).toString() == PiApps::origin)
        desktopId = PiApps::desktopId(app.value(u"name"_s).toString());
    if (desktopId.isEmpty()) {
        Q_EMIT openFailed(u"%1 has nothing to open from here."_s.arg(app.value(u"name"_s).toString()));
        return;
    }
    qCDebug(lcStore) << "opens" << desktopId;
    QDBusMessage launch = QDBusMessage::createMethodCall(u"org.mfruitos.Core1"_s, u"/org/mfruitos/Core1"_s,
                                                         u"org.mfruitos.Core1.Apps"_s, u"Launch"_s);
    launch << desktopId;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(launch), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, name = app.value(u"name"_s).toString()] {
        watcher->deleteLater();
        const QDBusPendingReply<uint> reply = *watcher;
        if (!reply.isError())
            return;
        qCWarning(lcStore).noquote() << "cannot open" << name << reply.error().name() << reply.error().message();
        Q_EMIT openFailed(u"%1 could not be opened."_s.arg(name));
    });
}

#include "store.h"

#include "logging.h"
#include "packagekit.h"
#include "packagelogic.h"
#include "piapps.h"
#include "piappssoftware.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QPointer>
#include <QThreadPool>

#include <algorithm>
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
        if (PiApps::there() != m_piApps) {
            m_piApps = !m_piApps;
            read();
            fetchPiApps();
        }
        // The others look when their page is opened.
        for (auto it = m_packages.cbegin(); it != m_packages.cend(); ++it) {
            auto *package = qobject_cast<SoftwarePackage *>(it.value());
            if (package && !package->setInstalled(versions.value(it.key())) && (package == m_shown || package->busy()))
                package->systemChanged();
        }
        Q_EMIT changed();
    });
    m_piApps = PiApps::there();
    m_installed.refresh();
    read();
    fetchPiApps();
}

void Store::showInstalled()
{
    const QHash<QString, QString> &versions = m_installed.versions();
    m_apps.setInstalled(QSet<QString>(versions.keyBegin(), versions.keyEnd()) + PiApps::installed());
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
    QThreadPool::globalInstance()->start([self = QPointer(this)] {
        QList<StoreApp> apps = AppCatalogue::read();
        // Without the archives' apps, the page says why there are none.
        if (!apps.isEmpty()) {
            apps << PiApps::read(apps);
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
                Q_EMIT self->changed();
                if (std::exchange(self->m_readAgain, false))
                    self->read();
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

Software *Store::package(const QString &appId)
{
    const QVariantMap app = m_apps.app(appId);
    const QString name = app.value(u"package"_s).toString();
    if (name.isEmpty())
        return nullptr;
    qCDebug(lcStore).noquote() << "showing" << appId << "in" << name;
    Software *&package = m_packages[name];
    if (package == nullptr) {
        const QString title = app.value(u"name"_s).toString();
        if (app.value(u"origin"_s).toString() == PiApps::origin) {
            package = new PiAppsSoftware(title, this);
            // Only a script says so, not dpkg.
            connect(package, &Software::changed, this, [this, package] {
                if (!package->busy())
                    showInstalled();
            });
        } else {
            package = new SoftwarePackage(name, title, m_installed.versions().value(name), this);
        }
        connect(package, &Software::changed, this, &Store::updateBusy);
    }
    package->look();
    m_shown = package;
    return package;
}

void Store::updateBusy()
{
    const bool busy = std::any_of(m_packages.cbegin(), m_packages.cend(),
                                  [](const Software *package) { return package->busy(); });
    if (busy == m_busy)
        return;
    m_busy = busy;
    Q_EMIT busyChanged();
}

void Store::open(const QString &appId)
{
    const QVariantMap app = m_apps.app(appId);
    const Software *package = m_packages.value(app.value(u"package"_s).toString());
    QString desktopId = package != nullptr ? package->opens() : QString();
    if (desktopId.isEmpty())
        desktopId = app.value(u"desktopId"_s).toString();
    if (desktopId.isEmpty())
        return;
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

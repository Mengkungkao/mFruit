#include "softwareupdates.h"
#include "packagekit.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;
using namespace packagelogic;
using namespace updatelogic;

// Warnings always; what it finds and does at debug level.
Q_LOGGING_CATEGORY(lcUpdates, MFRUIT_LOG_CATEGORY, QtInfoMsg)

namespace {
// Opened again within this, the page shows what it found.
constexpr qint64 freshMs = 10 * 60 * 1000;

// Made by packages that need a restart (Debian's reboot-notifier and others).
QString rebootRequiredFile = u"/run/reboot-required"_s;
// Written by the daily check of mfruitos-update, removed when apt runs.
QString countFile = u"/var/lib/mfruitos/updates"_s;

// The note that updates wait for a restart, for when Settings or mFruit Store
// is opened again. In the person's runtime directory, which a restart empties.
QString noteFile = []() -> QString {
    const QString folder = qEnvironmentVariable("XDG_RUNTIME_DIR");
    return folder.isEmpty() ? QString() : QDir(folder).filePath(u"mfruit-settings-restart-for-updates"_s);
}();
} // namespace

void SoftwareUpdates::setFiles(const QString &rebootRequired, const QString &count, const QString &note)
{
    rebootRequiredFile = rebootRequired;
    countFile = count;
    noteFile = note;
}

SoftwareUpdates::SoftwareUpdates(QObject *parent)
    : QObject(parent)
{
    m_restartNeeded = QFile::exists(rebootRequiredFile) || (!noteFile.isEmpty() && QFile::exists(noteFile));
    QFile count(countFile);
    if (count.open(QIODevice::ReadOnly))
        m_dailyCount = std::max(0, count.read(16).trimmed().toInt());
    for (const auto signal : {&SoftwareUpdates::stateChanged, &SoftwareUpdates::changesChanged,
                              &SoftwareUpdates::restartNeededChanged})
        connect(this, signal, this, &SoftwareUpdates::summaryChanged);
}

void SoftwareUpdates::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    Q_EMIT activeChanged();
    if (!active || busy())
        return;
    if (m_state == Unknown)
        joinOrCheck();
    else if (!m_checked.isValid() || m_checked.elapsed() > freshMs)
        check();
    else if (m_stale)
        list();
}

void SoftwareUpdates::setInstalled(const QHash<QString, QString> &versions)
{
    m_versions = versions;
    // It may be about to show what was there before.
    if (busy())
        m_compare = true;
    else
        compareInstalled();
}

void SoftwareUpdates::compareInstalled()
{
    m_compare = false;
    const bool made = std::any_of(m_changes.cbegin(), m_changes.cend(), [this](const Change &change) {
        if (change.kind != Kind::Update)
            return false;
        const QString there = m_versions.value(change.name);
        return there.isEmpty() || packageVersion(change.name + u';' + there) == change.version;
    });
    if (!made)
        return;
    m_stale = true;
    if (m_active)
        list();
}

double SoftwareUpdates::progress() const
{
    const uint percentage = m_transaction != nullptr ? m_transaction->percentage() : 101;
    return percentage > 100 ? -1 : percentage / 100.0;
}

bool SoftwareUpdates::canCancel() const
{
    return installing() && m_transaction != nullptr && m_transaction->cancellable();
}

QVariantList SoftwareUpdates::changes() const
{
    QVariantList list;
    for (const Change &change : m_changes) {
        if (change.kind != Kind::Remove)
            list << QVariantMap{{u"name"_s, change.name},
                                {u"version"_s, change.version},
                                {u"summary"_s, change.summary}};
    }
    return list;
}

QStringList SoftwareUpdates::removals() const
{
    QStringList list;
    for (const Change &change : m_changes) {
        if (change.kind == Kind::Remove)
            list << change.name;
    }
    return list;
}

QString SoftwareUpdates::summary() const
{
    if (installing())
        return u"Installing\u2026"_s;
    if (m_restartNeeded)
        return u"Restart Needed"_s;
    const int count = m_state == Unknown || (m_state == Checking && m_changes.isEmpty()) ? m_dailyCount
                                                                                       : int(changes().size());
    return count == 0 ? QString() : count == 1 ? u"1 Update"_s : u"%1 Updates"_s.arg(count);
}

void SoftwareUpdates::setState(State state)
{
    if (state == m_state)
        return;
    m_state = state;
    qCDebug(lcUpdates) << "updates:" << state;
    Q_EMIT stateChanged();
}

void SoftwareUpdates::setProblem(const QString &problem)
{
    if (problem == m_problem)
        return;
    m_problem = problem;
    if (!problem.isEmpty())
        qCWarning(lcUpdates).noquote() << "updates:" << problem;
    Q_EMIT problemChanged();
}

void SoftwareUpdates::needRestart()
{
    if (!noteFile.isEmpty()) {
        QFile file(noteFile);
        if (!file.open(QIODevice::WriteOnly))
            qCWarning(lcUpdates) << "updates: cannot write" << noteFile << file.errorString();
    }
    if (m_restartNeeded)
        return;
    m_restartNeeded = true;
    Q_EMIT restartNeededChanged();
}

PackageKitTransaction *SoftwareUpdates::begin()
{
    if (m_transaction != nullptr)
        m_transaction->deleteLater();
    m_transaction = new PackageKitTransaction(this);
    // While apt runs in a terminal, or the daily check has the lists.
    m_transaction->setPatient(true);
    m_current.clear();
    connect(m_transaction, &PackageKitTransaction::changed, this, &SoftwareUpdates::progressChanged);
    connect(m_transaction, &PackageKitTransaction::missing, this, &SoftwareUpdates::gone);
    Q_EMIT progressChanged();
    return m_transaction;
}

void SoftwareUpdates::gone()
{
    m_missing = true;
    setState(Unknown);
    Q_EMIT stateChanged();
}

void SoftwareUpdates::joinOrCheck()
{
    setState(Checking);
    const QDBusMessage message = QDBusMessage::createMethodCall(
        PackageKitTransaction::service, PackageKitTransaction::path, PackageKitTransaction::service,
        u"GetTransactionList"_s);
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusPendingReply<QList<QDBusObjectPath>> reply = *watcher;
        QStringList paths;
        if (!reply.isError()) {
            const QList<QDBusObjectPath> running = reply.value();
            for (const QDBusObjectPath &path : running)
                paths << path.path();
        }
        joinFirst(paths);
    });
}

// Joins the first of these that is installing updates.
void SoftwareUpdates::joinFirst(QStringList paths)
{
    if (paths.isEmpty()) {
        setState(Unknown);
        check();
        return;
    }
    const QString path = paths.takeFirst();
    QDBusMessage message = QDBusMessage::createMethodCall(PackageKitTransaction::service, path,
                                                          u"org.freedesktop.DBus.Properties"_s, u"GetAll"_s);
    message.setArguments({PackageKitTransaction::transactionInterface});
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(message), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, path, paths] {
        watcher->deleteLater();
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        const QVariantMap properties = reply.isError() ? QVariantMap() : reply.value();
        if (properties.value(u"Role"_s).toUInt() != roleUpdatePackages
            || (properties.value(u"TransactionFlags"_s).toULongLong() & flagSimulate) != 0) {
            joinFirst(paths);
            return;
        }
        qCDebug(lcUpdates) << "updates: an installation is running";
        follow(begin());
        setState(Preparing);
        m_transaction->join(path);
    });
}

void SoftwareUpdates::check()
{
    if (busy())
        return;
    m_missing = false;
    m_installed = 0;
    setProblem({});
    setState(Checking);
    PackageKitTransaction *transaction = begin();
    connect(transaction, &PackageKitTransaction::error, this, [this](uint code, const QString &details) {
        if (code != errorCancelled)
            setProblem(problemText(code, details));
    });
    // What an earlier look found is still worth showing.
    connect(transaction, &PackageKitTransaction::finished, this, [this](uint exit) {
        if (exit == exitSuccess)
            m_checked.start();
        list();
    });
    transaction->run(u"RefreshCache"_s, {false});
}

void SoftwareUpdates::list()
{
    setState(Checking);
    PackageKitTransaction *transaction = begin();
    m_ids.clear();
    m_next.clear();
    m_heldBack = 0;
    m_compare = false;
    m_stale = false;
    connect(transaction, &PackageKitTransaction::package, this,
            [this](uint info, const QString &id, const QString &summary) {
                if (info == infoBlocked) {
                    ++m_heldBack;
                } else if (isUpdate(info)) {
                    m_ids << id;
                    m_next << Change{packageName(id), packageVersion(id), summary, Kind::Update};
                }
            });
    connect(transaction, &PackageKitTransaction::error, this, [this](uint code, const QString &details) {
        setProblem(problemText(code, details));
    });
    connect(transaction, &PackageKitTransaction::finished, this, [this](uint) {
        if (m_ids.isEmpty()) {
            m_changes.clear();
            m_downloadSize = 0;
            // Nothing is known when it could not even ask.
            setState(m_problem.isEmpty() ? UpToDate : Unknown);
            Q_EMIT changesChanged();
        } else {
            simulate();
        }
    });
    transaction->run(u"GetUpdates"_s, {QVariant::fromValue(filterNone)});
}

// What installing them would do: the packages they need that are new, and
// those that have to go.
void SoftwareUpdates::simulate()
{
    PackageKitTransaction *transaction = begin();
    const auto found = std::make_shared<QList<Change>>();
    connect(transaction, &PackageKitTransaction::package, this,
            [found](uint info, const QString &id, const QString &summary) {
                const Change change{packageName(id), packageVersion(id), summary, kindOf(info)};
                if (change.kind != Kind::None && !found->contains(change))
                    *found << change;
            });
    connect(transaction, &PackageKitTransaction::error, this, [this](uint code, const QString &details) {
        setProblem(problemText(code, details));
    });
    connect(transaction, &PackageKitTransaction::finished, this, [this, transaction, found](uint exit) {
        m_changes = exit == exitSuccess && !found->isEmpty() ? *found : m_next;
        order(m_changes);
        m_downloadSize = transaction->downloadSize();
        setState(Available);
        Q_EMIT changesChanged();
        qCDebug(lcUpdates).noquote() << "updates:" << changes().size() << "to install," << removals().size()
                                      << "to remove," << m_heldBack << "held back, download" << downloadSize();
        if (m_compare)
            compareInstalled();
    });
    transaction->run(u"UpdatePackages"_s, {QVariant::fromValue(flagOnlyTrusted | flagSimulate), m_ids});
}

void SoftwareUpdates::install()
{
    if (m_state != Available || m_ids.isEmpty())
        return;
    setProblem({});
    PackageKitTransaction *transaction = begin();
    follow(transaction);
    setState(Preparing);
    transaction->run(u"UpdatePackages"_s, {QVariant::fromValue(flagOnlyTrusted), m_ids});
}

// An installation, started here or found running.
void SoftwareUpdates::follow(PackageKitTransaction *transaction)
{
    connect(transaction, &PackageKitTransaction::changed, this, [this, transaction] {
        if (!installing())
            return;
        switch (transaction->waiting() ? Phase::Waiting : phaseOf(transaction->status())) {
        case Phase::Downloading:
            setState(Downloading);
            break;
        case Phase::Installing:
            setState(Installing);
            break;
        case Phase::Waiting:
            setState(Waiting);
            break;
        case Phase::Preparing:
            // Between two steps of one: not back to the start.
            if (m_state == Waiting)
                setState(Preparing);
            break;
        }
    });
    const auto touched = std::make_shared<QStringList>();
    connect(transaction, &PackageKitTransaction::package, this,
            [this, touched](uint, const QString &id, const QString &) {
                const QString name = packageName(id);
                if (!touched->contains(name))
                    *touched << name;
                if (name != m_current) {
                    m_current = name;
                    Q_EMIT progressChanged();
                }
            });
    connect(transaction, &PackageKitTransaction::restartRequired, this, &SoftwareUpdates::needRestart);
    connect(transaction, &PackageKitTransaction::error, this, [this](uint code, const QString &details) {
        if (code != errorCancelled)
            setProblem(problemText(code, details));
    });
    connect(transaction, &PackageKitTransaction::finished, this, [this, touched](uint exit) {
        if (exit == exitSuccess) {
            for (const Change &change : std::as_const(m_changes)) {
                if (!touched->contains(change.name))
                    *touched << change.name;
            }
            const QStringList removed = removals();
            m_installed = int(std::count_if(touched->cbegin(), touched->cend(), [&removed](const QString &name) {
                return !removed.contains(name);
            }));
        }
        // Part of it may be installed when it failed, but not when the
        // download was stopped. One that worked is installed, also when
        // downloading was the last that PackageKit said about it.
        if ((exit == exitSuccess || (exit != exitCancelled && m_state != Downloading))
            && std::any_of(touched->cbegin(), touched->cend(), wantsRestart))
            needRestart();
        qCDebug(lcUpdates) << "updates: installed" << m_installed << "exit" << exit;
        list();
    });
}

void SoftwareUpdates::cancel()
{
    if (canCancel())
        m_transaction->cancel();
}

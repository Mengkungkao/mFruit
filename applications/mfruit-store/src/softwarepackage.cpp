#include "softwarepackage.h"

#include "logging.h"
#include "packagekit.h"
#include "packagelogic.h"

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;
using namespace packagelogic;
using namespace storelogic;

SoftwarePackage::SoftwarePackage(const QString &name, const QString &title, const QString &installed, QObject *parent)
    : Software(parent)
    , m_name(name)
    , m_title(title)
    , m_state(installed.isEmpty() ? Available : Installed)
    , m_installedVersion(installed)
{
}

bool SoftwarePackage::waiting() const
{
    return m_transaction && m_transaction->waiting();
}

QString SoftwarePackage::version() const
{
    if (m_state == Installed)
        return versionText(m_installedVersion, m_candidateId.section(u';', 1, 1));
    return versionText(m_candidateId.section(u';', 1, 1));
}

QString SoftwarePackage::newVersion() const
{
    if (m_state != Installed || m_candidateId.isEmpty())
        return {};
    return versionText(m_candidateId.section(u';', 1, 1), m_installedVersion);
}

QString SoftwarePackage::installedSize() const
{
    return m_state == Installed ? sizeText(m_installedSize) : QString();
}

QString SoftwarePackage::downloadSize() const
{
    return sizeText(m_change.download);
}

double SoftwarePackage::progress() const
{
    const uint percentage = m_acting && m_transaction && !m_transaction->waiting() ? m_transaction->percentage() : 101;
    return percentage > 100 ? -1 : percentage / 100.0;
}

bool SoftwarePackage::canCancel() const
{
    // While it only looks, nothing has begun.
    return busy() && (!m_acting || (m_transaction && m_transaction->cancellable()));
}

void SoftwarePackage::setActivity(Activity activity)
{
    if (activity == m_activity)
        return;
    m_activity = activity;
    qCDebug(lcStore).noquote() << "package:" << m_name << activity;
}

void SoftwarePackage::setProblem(const QString &problem)
{
    m_problem = problem;
    if (!problem.isEmpty())
        qCWarning(lcStore).noquote() << "package:" << m_name << problem;
}

PackageKitTransaction *SoftwarePackage::begin()
{
    if (m_transaction) {
        disconnect(m_transaction, nullptr, this, nullptr);
        m_transaction->deleteLater();
    }
    m_transaction = new PackageKitTransaction(this);
    m_transaction->setPatient(true);
    connect(m_transaction, &PackageKitTransaction::missing, this, &SoftwarePackage::gone);
    return m_transaction;
}

void SoftwarePackage::gone()
{
    m_looking = false;
    m_acting = false;
    // What was asked for cannot be done; a look alone says nothing.
    if (m_action != Action::None)
        setProblem(u"PackageKit, which installs apps, is not on this computer."_s);
    m_action = Action::None;
    setActivity(None);
    Q_EMIT changed();
}

bool SoftwarePackage::setInstalled(const QString &version)
{
    if (version == m_installedVersion)
        return false;
    m_installedVersion = version;
    if (m_acting) {
        // The action's own doing: it looks when it has ended.
        return false;
    }
    if (m_state != Unavailable || !version.isEmpty())
        m_state = version.isEmpty() ? Available : Installed;
    // What was known is about the old one.
    m_installedId.clear();
    m_change = {};
    m_removal = {};
    look();
    return true;
}

void SoftwarePackage::setInstalledSize(qulonglong bytes)
{
    if (bytes == m_installedSize)
        return;
    m_installedSize = bytes;
    Q_EMIT changed();
}

void SoftwarePackage::systemChanged()
{
    if (!m_acting) {
        look();
        return;
    }
    // Its own doing, or too late.
    if (!waiting())
        return;
    // What the action would do may be something else now. The transaction that
    // waits goes, and start() makes another once that is known.
    PackageKitTransaction *old = m_transaction;
    m_transaction = nullptr;
    disconnect(old, nullptr, this, nullptr);
    connect(old, &PackageKitTransaction::finished, old, &QObject::deleteLater);
    old->cancel();
    m_acting = false;
    m_waited = true;
    look();
}

void SoftwarePackage::showLooking()
{
    if (busy())
        setActivity(waiting() || m_waited ? Waiting : Preparing);
    Q_EMIT changed();
}

void SoftwarePackage::look()
{
    if (m_acting)
        return;
    if (m_looking) {
        m_lookAgain = true;
        return;
    }
    m_looking = true;
    m_lookAgain = false;
    resolve();
    Q_EMIT changed();
}

void SoftwarePackage::resolve()
{
    PackageKitTransaction *transaction = begin();
    struct Found
    {
        QString installed;
        QString candidate;
        QString problem;
    };
    const auto found = std::make_shared<Found>();
    connect(transaction, &PackageKitTransaction::package, this, [this, found](uint info, const QString &id) {
        // A name can find what provides it, too.
        if (packageName(id) != m_name)
            return;
        (info == infoInstalled ? found->installed : found->candidate) = id;
    });
    connect(transaction, &PackageKitTransaction::error, this, [this, found](uint code, const QString &details) {
        qCWarning(lcStore).noquote() << "package:" << m_name << "cannot look:" << code << details.trimmed();
        found->problem = problemText(m_action, m_title, code, details);
    });
    connect(transaction, &PackageKitTransaction::changed, this, &SoftwarePackage::showLooking);
    connect(transaction, &PackageKitTransaction::finished, this, [this, found](uint) {
        if (!found->problem.isEmpty()) {
            // What dpkg says still holds.
            m_change = {};
            m_removal = {};
            m_change.problem = found->problem;
            m_removal.problem = found->problem;
            looked();
            return;
        }
        // The same as before: what the actions do stands until it is worked
        // out anew, so that the buttons do not come and go.
        if (found->installed != m_installedId || found->candidate != m_candidateId) {
            m_change = {};
            m_removal = {};
        }
        m_installedId = found->installed;
        m_candidateId = found->candidate;
        if (!m_installedId.isEmpty()) {
            m_state = Installed;
            m_installedVersion = m_installedId.section(u';', 1, 1);
        } else {
            m_installedVersion.clear();
            m_state = m_candidateId.isEmpty() ? Unavailable : Available;
        }
        Q_EMIT changed();
        simulateChange();
    });
    transaction->run(u"Resolve"_s, {QVariant::fromValue(filterArchitecture), QStringList{m_name}});
}

void SoftwarePackage::simulateChange()
{
    if (m_candidateId.isEmpty()) {
        simulateRemoval();
        return;
    }
    simulate(m_state == Installed ? u"UpdatePackages"_s : u"InstallPackages"_s,
             {QVariant::fromValue(flagOnlyTrusted | flagSimulate), QStringList{m_candidateId}}, &m_change,
             &SoftwarePackage::simulateRemoval);
}

void SoftwarePackage::simulateRemoval()
{
    if (m_state != Installed) {
        looked();
        return;
    }
    if (isOurs(m_name)) {
        m_removal = {};
        m_removal.needed = true;
        looked();
        return;
    }
    simulate(u"RemovePackages"_s, {QVariant::fromValue(flagSimulate), QStringList{m_installedId}, true, false},
             &m_removal, &SoftwarePackage::looked);
}

void SoftwarePackage::simulate(const QString &method, const QVariantList &arguments, Consequences *into,
                               void (SoftwarePackage::*then)())
{
    PackageKitTransaction *transaction = begin();
    const auto found = std::make_shared<Consequences>();
    const auto extras = std::make_shared<QStringList>();
    connect(transaction, &PackageKitTransaction::package, this, [this, found, extras](uint info, const QString &id) {
        const QString name = packageName(id);
        if (name == m_name)
            return;
        const Kind kind = kindOf(info);
        if (kind == Kind::Remove) {
            if (!found->removed.contains(name))
                found->removed << name;
        } else if (kind != Kind::None && !extras->contains(name)) {
            *extras << name;
        }
    });
    connect(transaction, &PackageKitTransaction::error, this,
            [this, found, removing = into == &m_removal](uint code, const QString &details) {
                qCDebug(lcStore).noquote() << "package:" << m_name << "cannot simulate:" << code << details.trimmed();
                found->problem = problemText(removing ? Action::Remove : Action::Install, m_title, code, details);
                found->needed = removing && code == errorNeededBySystem;
            });
    connect(transaction, &PackageKitTransaction::changed, this, &SoftwarePackage::showLooking);
    connect(transaction, &PackageKitTransaction::finished, this, [this, transaction, found, extras, into, then](uint exit) {
        found->known = exit == exitSuccess;
        found->extras = int(extras->size());
        found->removed.sort();
        found->download = transaction->downloadSize();
        if (into == &m_removal && found->known && anyIsOurs(found->removed))
            found->needed = true;
        *into = *found;
        (this->*then)();
    });
    transaction->run(method, arguments);
}

void SoftwarePackage::looked()
{
    m_looking = false;
    qCDebug(lcStore).noquote() << "package:" << m_name << m_state << "version" << version() << "new" << newVersion()
                               << "download" << downloadSize() << "extras" << extraCount() << "replaces"
                               << m_change.removed.join(u' ') << "removes" << m_removal.removed.join(u' ')
                               << (m_removal.needed ? "required" : "");
    if (std::exchange(m_lookAgain, false)) {
        look();
        return;
    }
    if (m_action != Action::None)
        start();
    else
        Q_EMIT changed();
}

void SoftwarePackage::act(Action action)
{
    if (busy())
        return;
    setProblem({});
    m_action = action;
    m_retried = false;
    m_waited = false;
    const Consequences &does = action == Action::Remove ? m_removal : m_change;
    m_agreed = does.removed;
    setActivity(waiting() ? Waiting : Preparing);
    // What it does was not worked out: perhaps it can be now.
    const bool known = does.known || does.needed;
    if (!m_looking && !known)
        look();
    else if (!m_looking)
        start();
    else
        Q_EMIT changed();
}

void SoftwarePackage::start()
{
    const bool removing = m_action == Action::Remove;
    const Consequences &does = removing ? m_removal : m_change;
    // Done already, by someone else, while it waited.
    const bool done = m_action == Action::Install   ? m_state == Installed
                      : m_action == Action::Update ? m_state == Installed && m_candidateId.isEmpty()
                                                   : m_state != Installed;
    if (done) {
        stop();
        return;
    }
    if (removing && m_removal.needed) {
        setProblem(u"%1 comes with mFruit OS, which needs it."_s.arg(m_title));
        stop();
        return;
    }
    if (!removing && m_state == Unavailable) {
        setProblem(u"%1 is not available for this computer."_s.arg(m_title));
        stop();
        return;
    }
    if (!does.known) {
        setProblem(does.problem.isEmpty() ? u"The package system could not say what this would change."_s
                                          : does.problem);
        stop();
        return;
    }
    if (anyIsOurs(does.removed)) {
        setProblem(u"%1 does not fit with mFruit OS at the moment, so nothing was changed."_s.arg(m_title));
        stop();
        return;
    }
    const bool told = std::all_of(does.removed.cbegin(), does.removed.cend(),
                                  [this](const QString &name) { return m_agreed.contains(name); });
    if (!told) {
        setProblem(u"This would also remove %1. If that is fine, choose %2 again."_s.arg(
            does.removed.join(u", "_s), removing                      ? u"Remove"_s
                                        : m_action == Action::Update ? u"Update"_s
                                                                      : u"Install"_s));
        stop();
        return;
    }
    switch (m_action) {
    case Action::Install:
        follow(u"InstallPackages"_s, {QVariant::fromValue(flagOnlyTrusted), QStringList{m_candidateId}});
        break;
    case Action::Update:
        follow(u"UpdatePackages"_s, {QVariant::fromValue(flagOnlyTrusted), QStringList{m_candidateId}});
        break;
    case Action::Remove:
        // Never "autoremove", the last one.
        follow(u"RemovePackages"_s,
               {QVariant::fromValue(qulonglong(0)), QStringList{m_installedId}, !m_removal.removed.isEmpty(), false});
        break;
    case Action::None:
        break;
    }
}

void SoftwarePackage::follow(const QString &method, const QVariantList &arguments)
{
    m_acting = true;
    PackageKitTransaction *transaction = begin();
    // Someone who is not an administrator is asked for a password.
    transaction->setPolkitAction(m_action == Action::Remove   ? u"org.freedesktop.packagekit.package-remove"_s
                                 : m_action == Action::Update ? u"org.freedesktop.packagekit.system-update"_s
                                                              : u"org.freedesktop.packagekit.package-install"_s);
    if (m_waited)
        transaction->setStillWaiting();
    connect(transaction, &PackageKitTransaction::changed, this, [this, transaction] {
        switch (transaction->waiting() ? Phase::Waiting : phaseOf(transaction->status())) {
        case Phase::Waiting:
            setActivity(Waiting);
            break;
        case Phase::Downloading:
            setActivity(Downloading);
            break;
        case Phase::Installing:
            setActivity(m_action == Action::Remove ? Removing : Installing);
            break;
        case Phase::Preparing:
            // Between two steps of one: not back to the start. One that
            // waited says so until it does something.
            if (m_activity == Waiting && !m_waited)
                setActivity(Preparing);
            break;
        }
        Q_EMIT changed();
    });
    struct Failure
    {
        uint code = 0;
        QString details;
    };
    const auto failure = std::make_shared<Failure>();
    connect(transaction, &PackageKitTransaction::error, this, [failure](uint code, const QString &details) {
        if (failure->code == 0)
            *failure = {code, details};
    });
    connect(transaction, &PackageKitTransaction::finished, this, [this, failure](uint exit) {
        m_acting = false;
        qCDebug(lcStore).noquote() << "package:" << m_name << "ended with" << exit << failure->code;
        if (exit == exitSuccess) {
            succeeded();
        } else if (exit == exitCancelled || failure->code == errorCancelled) {
            stop();
            look();
        } else {
            failed(failure->code, failure->details);
        }
    });
    transaction->run(method, arguments);
    Q_EMIT changed();
}

void SoftwarePackage::succeeded()
{
    // Known at once; the look says the rest.
    if (m_action == Action::Remove) {
        m_state = Available;
        m_installedVersion.clear();
        m_installedId.clear();
    } else {
        m_state = Installed;
        m_installedVersion = m_candidateId.section(u';', 1, 1);
        m_installedId = m_candidateId;
        m_candidateId.clear();
    }
    m_change = {};
    m_removal = {};
    stop();
    look();
}

void SoftwarePackage::failed(uint code, const QString &details)
{
    const Problem why = problemOf(code, details);
    // The archives have moved on since apt last got their lists.
    const bool old = why == Problem::Download || why == Problem::Unreachable || code == errorPackageNotFound;
    if (old && !m_retried && m_action != Action::Remove) {
        refreshAndRetry();
        return;
    }
    setProblem(problemText(m_action, m_title, code, details));
    stop();
    look();
}

void SoftwarePackage::refreshAndRetry()
{
    qCDebug(lcStore).noquote() << "package:" << m_name << "gets the lists and tries again";
    m_retried = true;
    // It had its turn.
    m_waited = false;
    // The look that follows begins the action again.
    m_looking = true;
    setActivity(Preparing);
    PackageKitTransaction *transaction = begin();
    connect(transaction, &PackageKitTransaction::changed, this, &SoftwarePackage::showLooking);
    connect(transaction, &PackageKitTransaction::finished, this, [this](uint) {
        // Without new lists the old ones say what is wrong.
        resolve();
    });
    transaction->run(u"RefreshCache"_s, {false});
    Q_EMIT changed();
}

void SoftwarePackage::cancel()
{
    if (!canCancel())
        return;
    if (m_acting)
        m_transaction->cancel();
    else
        stop();
}

void SoftwarePackage::stop()
{
    m_action = Action::None;
    setActivity(None);
    Q_EMIT changed();
}

// One package in mFruit Store: whether it is installed, what installing,
// updating or removing it does, and doing that, through PackageKit.
//
// look() asks what there is, and has PackageKit work out each action without
// doing it. Install, update and remove can be asked for meanwhile: they begin
// when that is known. While something else installs, on this computer's one
// package system, they wait, for as long as it takes, and go on by
// themselves.
//
// What an action takes away besides is in replaced and alsoRemoved, for a
// question before it. When that has changed by the time it could begin,
// because something else was installed meanwhile, it does not: problem says
// what would go now. An action that would take one of mFruit OS's own packages
// away is not done: such an app is required.
//
// Only signed packages are installed, packages that nothing needs any more
// stay, and configuration files that were changed here are kept.
#pragma once

#include "software.h"
#include "storelogic.h"

#include <QPointer>
#include <QStringList>
#include <QtQmlIntegration>

class PackageKitTransaction;

class SoftwarePackage : public Software
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Store.package() gives them")

public:
    // title is what to call it in a problem. installed is the version that is
    // installed, or "".
    SoftwarePackage(const QString &name, const QString &title, const QString &installed, QObject *parent = nullptr);

    QString name() const override { return m_name; }
    State state() const override { return m_state; }
    bool looking() const override { return m_looking; }
    Activity activity() const override { return m_activity; }
    bool waiting() const override;
    QString version() const override;
    QString newVersion() const override;
    QString installedSize() const override;
    QString downloadSize() const override;
    int extraCount() const override { return m_change.extras; }
    QStringList replaced() const override { return m_change.removed; }
    bool removable() const override { return m_state == Installed && m_removal.known && !required(); }
    QStringList alsoRemoved() const override { return m_removal.removed; }
    bool required() const override { return m_state == Installed && m_removal.needed; }
    double progress() const override;
    bool canCancel() const override;
    QString problem() const override { return m_problem; }

    void look() override;
    void install() override { act(storelogic::Action::Install); }
    void update() override { act(storelogic::Action::Update); }
    void remove() override { act(storelogic::Action::Remove); }
    void cancel() override;

    // The version dpkg has now, or "": looks again when that is news, and
    // says whether it does.
    bool setInstalled(const QString &version);
    // What dpkg says its files take, in bytes; 0 when it is not installed.
    void setInstalledSize(qulonglong bytes);
    // Something else was installed or removed: looks again, and so does an
    // action that waits, before it goes on.
    void systemChanged();

private:
    using Action = storelogic::Action;

    // What an action does besides.
    struct Consequences
    {
        bool known = false;
        int extras = 0;
        QStringList removed;
        qulonglong download = 0;
        // Of a removal: mFruit OS or the system needs the package.
        bool needed = false;
        // Why it could not be worked out.
        QString problem;
    };

    PackageKitTransaction *begin();
    void resolve();
    // The candidate's installation or update, then the removal.
    void simulateChange();
    void simulateRemoval();
    void simulate(const QString &method, const QVariantList &arguments, Consequences *into,
                  void (SoftwarePackage::*then)());
    void looked();
    // Waiting or Preparing, while it looks for an action.
    void showLooking();

    void act(Action action);
    // The action that was asked for, now that a look says what it does.
    void start();
    void follow(const QString &method, const QVariantList &arguments);
    void succeeded();
    void failed(uint code, const QString &details);
    // The lists are old: gets them, looks again, and starts once more.
    void refreshAndRetry();
    void stop();
    void setActivity(Activity activity);
    void setProblem(const QString &problem);
    void gone();

    const QString m_name;
    const QString m_title;
    State m_state;
    // PackageKit's names: "name;version;architecture;where from".
    QString m_installedId;
    QString m_candidateId;
    // dpkg's version of the installed one.
    QString m_installedVersion;
    qulonglong m_installedSize = 0;
    Consequences m_change;
    Consequences m_removal;
    bool m_looking = false;
    // Whether something changed since the look began.
    bool m_lookAgain = false;

    Action m_action = Action::None;
    Activity m_activity = None;
    // The action itself runs, not the look before it.
    bool m_acting = false;
    // It waited, and looks again before it goes on.
    bool m_waited = false;
    // What else the person knows will go.
    QStringList m_agreed;
    bool m_retried = false;
    QString m_problem;
    // The one that asks or acts now; there is one at a time.
    QPointer<PackageKitTransaction> m_transaction;
};

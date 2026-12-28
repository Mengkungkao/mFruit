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

#include "storelogic.h"

#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QtQmlIntegration>

class PackageKitTransaction;

class SoftwarePackage : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Store.package() gives them")

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(State state READ state NOTIFY changed)
    // It is still asking; what follows may be old or missing.
    Q_PROPERTY(bool looking READ looking NOTIFY changed)
    Q_PROPERTY(Activity activity READ activity NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // Something else installs, and the answer or the action waits for it.
    Q_PROPERTY(bool waiting READ waiting NOTIFY changed)

    // The version that is installed or, when none is, that would be.
    Q_PROPERTY(QString version READ version NOTIFY changed)
    // The version an update would bring, or "".
    Q_PROPERTY(QString newVersion READ newVersion NOTIFY changed)
    // What installing or updating downloads, such as "84 MB", or ""; how many
    // other packages come along; and which have to go.
    Q_PROPERTY(QString downloadSize READ downloadSize NOTIFY changed)
    Q_PROPERTY(int extraCount READ extraCount NOTIFY changed)
    Q_PROPERTY(QStringList replaced READ replaced NOTIFY changed)
    // Whether it can be removed, which is known after a look, what goes with
    // it, and whether mFruit OS needs it.
    Q_PROPERTY(bool removable READ removable NOTIFY changed)
    Q_PROPERTY(QStringList alsoRemoved READ alsoRemoved NOTIFY changed)
    Q_PROPERTY(bool required READ required NOTIFY changed)

    // How far the action is, from 0 to 1, or -1 when that is not known.
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(bool canCancel READ canCancel NOTIFY changed)
    // Why the last action did not work, or "".
    Q_PROPERTY(QString problem READ problem NOTIFY changed)

public:
    enum State {
        Unavailable, // the archives do not have it
        Available,
        Installed,
    };
    Q_ENUM(State)
    enum Activity {
        None,
        Preparing,
        Waiting,
        Downloading,
        Installing,
        Removing,
    };
    Q_ENUM(Activity)

    // title is what to call it in a problem. installed is the version that is
    // installed, or "".
    SoftwarePackage(const QString &name, const QString &title, const QString &installed, QObject *parent = nullptr);

    QString name() const { return m_name; }
    State state() const { return m_state; }
    bool looking() const { return m_looking; }
    Activity activity() const { return m_activity; }
    bool busy() const { return m_activity != None; }
    bool waiting() const;
    QString version() const;
    QString newVersion() const;
    QString downloadSize() const;
    int extraCount() const { return m_change.extras; }
    QStringList replaced() const { return m_change.removed; }
    bool removable() const { return m_state == Installed && m_removal.known && !required(); }
    QStringList alsoRemoved() const { return m_removal.removed; }
    bool required() const { return m_state == Installed && m_removal.needed; }
    double progress() const;
    bool canCancel() const;
    QString problem() const { return m_problem; }

    Q_INVOKABLE void look();
    Q_INVOKABLE void install() { act(storelogic::Action::Install); }
    Q_INVOKABLE void update() { act(storelogic::Action::Update); }
    Q_INVOKABLE void remove() { act(storelogic::Action::Remove); }
    Q_INVOKABLE void cancel();

    // The version dpkg has now, or "": looks again when that is news, and
    // says whether it does.
    bool setInstalled(const QString &version);
    // Something else was installed or removed: looks again, and so does an
    // action that waits, before it goes on.
    void systemChanged();

Q_SIGNALS:
    void changed();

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

// What an app's page works with: whether the app is installed, what is being
// done to it and how far that is, and doing it. SoftwarePackage does it for
// the packages of the archives, PiAppsSoftware for the apps of Pi-Apps.
#pragma once

#include <QObject>
#include <QStringList>
#include <QtQmlIntegration>

class Software : public QObject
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
    // The older version that is still kept and goBack() would bring, or "".
    Q_PROPERTY(QString versionBefore READ versionBefore NOTIFY changed)
    // What the installed app takes, such as "372 MB", without other packages
    // that it needs, or "".
    Q_PROPERTY(QString installedSize READ installedSize NOTIFY changed)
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
    // What the action says while it works, its last line and all of it; "" for
    // one that says nothing.
    Q_PROPERTY(QString lastLine READ lastLine NOTIFY outputChanged)
    Q_PROPERTY(QString output READ output NOTIFY outputChanged)
    // The desktop file that Open starts, when only the installed app says
    // which: before that of the catalogue. Or "".
    Q_PROPERTY(QString opens READ opens NOTIFY changed)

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

    using QObject::QObject;

    virtual QString name() const = 0;
    virtual State state() const = 0;
    virtual Activity activity() const = 0;
    bool busy() const { return activity() != None; }
    virtual bool looking() const { return false; }
    virtual bool waiting() const { return activity() == Waiting; }
    virtual QString version() const { return {}; }
    virtual QString newVersion() const { return {}; }
    virtual QString versionBefore() const { return {}; }
    virtual QString installedSize() const { return {}; }
    virtual QString downloadSize() const { return {}; }
    virtual int extraCount() const { return 0; }
    virtual QStringList replaced() const { return {}; }
    virtual bool removable() const = 0;
    virtual QStringList alsoRemoved() const { return {}; }
    virtual bool required() const { return false; }
    virtual double progress() const { return -1; }
    virtual bool canCancel() const = 0;
    virtual QString problem() const = 0;
    virtual QString lastLine() const { return {}; }
    virtual QString output() const { return {}; }
    virtual QString opens() const { return {}; }

    Q_INVOKABLE virtual void look() = 0;
    Q_INVOKABLE virtual void install() = 0;
    Q_INVOKABLE virtual void update() = 0;
    Q_INVOKABLE virtual void goBack() {}
    Q_INVOKABLE virtual void remove() = 0;
    Q_INVOKABLE virtual void cancel() = 0;

Q_SIGNALS:
    void changed();
    void outputChanged();
};

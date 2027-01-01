// The systemd units of an app: whoever starts an app gives it a scope or a
// service of its own in the person's systemd, named after its desktop file
// (the XDG convention for app units: app[-<launcher>]-<ID>-<random>.scope,
// app[-<launcher>]-<ID>@<random>.service). Ending them ends all of the app,
// also one that hangs, and nothing else. They are the person's own: no
// rights are needed.
#pragma once

#include <QDBusConnection>
#include <QObject>
#include <functional>

class AppUnits : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;

    // Those of `units` that are this app's.
    static QStringList ofApp(const QStringList &units, const QString &desktopId);

    // Whether the app has any that run: found() says.
    void find(const QString &desktopId);
    // Ends the app at once (SIGKILL): what it has not saved is lost.
    void end(const QString &desktopId);

Q_SIGNALS:
    void found(const QString &desktopId, bool any);
    void failed(const QString &desktopId, const QString &why);

private:
    void list(const QString &desktopId, const std::function<void(const QStringList &units, const QString &error)> &then);
};

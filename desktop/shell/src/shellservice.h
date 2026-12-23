// The shell on the session bus: org.mfruitos.Shell at /org/mfruitos/Shell,
// interface org.mfruitos.Shell. The compositor's keys reach the shell here;
// for Super on its own labwc runs
//
//     busctl --user call org.mfruitos.Shell /org/mfruitos/Shell org.mfruitos.Shell ToggleSearch
//
// A shell that starts again takes the name over from one that has not quite
// gone.
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

class ShellService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_CLASSINFO("D-Bus Interface", "org.mfruitos.Shell")
    // Whether the shell has its name on the session bus.
    Q_PROPERTY(bool registered READ registered CONSTANT)

public:
    static ShellService *create(QQmlEngine *, QJSEngine *);
    bool registered() const { return m_registered; }

public Q_SLOTS:
    // Opens search for apps, or closes it if it is open.
    Q_SCRIPTABLE void ToggleSearch();

Q_SIGNALS:
    void toggleSearchRequested();

private:
    explicit ShellService(QObject *parent = nullptr);
    bool m_registered = false;
};

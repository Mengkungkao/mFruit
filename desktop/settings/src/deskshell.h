// Asks the shell, on the session bus, for what is the shell's own to put back:
// which apps are in the dock, and where the apps are on the home screen.
//
//     DeskShell { id: shell; onFailed: message => ... }
//     ... shell.resetDock()
#pragma once

#include <QObject>
#include <QtQml/qqmlregistration.h>

class DeskShell : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QObject::QObject;

    Q_INVOKABLE void resetDock();
    Q_INVOKABLE void resetHome();

Q_SIGNALS:
    void done();
    // For the person to read.
    void failed(const QString &message);

private:
    void ask(const QString &method);
};

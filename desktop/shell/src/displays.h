// The screens, for Control Centre's Screens and for Main.qml: how several
// work together, and which is the main one. It also looks after them as they
// come and go.
#pragma once

#include "displayserver.h"

#include <QTimer>
#include <QtQml/qqmlregistration.h>

class Displays : public DisplayServer
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit Displays(QObject *parent = nullptr);

    // Says settled() a moment from now: a screen that comes is announced by
    // Qt first, and by the compositor's list of screens after that.
    Q_INVOKABLE void settle();

Q_SIGNALS:
    // The screens changed, or the main one did, and it has all been said.
    void settled();

private:
    QTimer m_settle;
};

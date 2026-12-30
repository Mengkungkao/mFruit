// Asks polkit whether this program may do something, before a service that
// would ask it too: polkit then has the desktop's password prompt ask the
// person, and says so when they put it away, which a service such as
// NetworkManager does not pass on. A password given is kept for a few
// minutes, for this program and that kind of change, so the service does not
// ask for it again.
#pragma once

#include <QString>
#include <functional>

class QObject;

namespace PolkitAsk {

enum class Answer {
    Allowed,   // or polkit cannot be asked: the service decides itself
    Denied,    // no, a wrong password, or nothing that could ask for one
    Cancelled, // the person put the password prompt away
};

// Hands done the answer about a polkit action, however long the person takes,
// unless context has gone.
void ask(QObject *context, const QString &action, const std::function<void(Answer)> &done);

} // namespace PolkitAsk

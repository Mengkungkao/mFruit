// The shell as polkit's authentication agent for its login session: when an
// app asks polkit for something that needs an administrator's password,
// polkit asks the agent, and PasswordAgent asks the person.
//
// It goes through polkit's own library (libpolkit-agent-1). The library runs
// polkit's helper, which checks the password with PAM as root and tells
// polkit; the shell only passes on what was typed, and has no privileges.
// polkit lets one agent serve a session. When polkit starts again the
// library registers the agent again.
#pragma once

#include "passwordagent.h"

#include <QObject>
#include <QTimer>
#include <functional>

typedef struct _PolkitAgentListener PolkitAgentListener;
typedef struct _GCancellable GCancellable;

class PolkitAgent : public QObject
{
    Q_OBJECT

public:
    // Checks the password of this user for polkit's cookie, the number of
    // its question.
    using MakeCheck = std::function<PasswordCheck *(uint uid, const QByteArray &cookie)>;

    // makeCheck stands in for polkit's helper, in tests.
    explicit PolkitAgent(PasswordAgent *agent, MakeCheck makeCheck = {}, QObject *parent = nullptr);
    ~PolkitAgent() override;

    // Registers with polkit, without waiting for it here. When that fails it
    // tries again a few times: a shell that starts again may meet the agent
    // of one that has not quite gone.
    void start();

    // What polkit's library calls.
    PolkitAgentListener *listener() const { return m_listener; }
    PasswordAgent *agent() const { return m_agent; }
    PasswordCheck *check(uint uid, const QByteArray &cookie) const { return m_makeCheck(uid, cookie); }

private:
    void registerFor(const QByteArray &session);
    void failed(const QString &why);

    PasswordAgent *m_agent;
    MakeCheck m_makeCheck;
    PolkitAgentListener *m_listener = nullptr;
    void *m_registration = nullptr;
    GCancellable *m_cancellable = nullptr;
    QTimer m_again;
    int m_tries = 0;
};

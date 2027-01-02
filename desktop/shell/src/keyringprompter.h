// The session's prompter for secrets, org.gnome.keyring.SystemPrompter:
// gnome-keyring asks it when a program wants passwords that are locked. It is
// GNOME's own library, libgcr, that answers on the bus and encrypts the
// secret; KeyringAgent asks the person.
#pragma once

#include "keyringagent.h"

typedef struct _GDBusConnection GDBusConnection;
typedef struct _GcrSystemPrompter GcrSystemPrompter;

class KeyringPrompter : public QObject
{
    Q_OBJECT

public:
    explicit KeyringPrompter(KeyringAgent *agent, QObject *parent = nullptr);
    ~KeyringPrompter() override;

    // On the session bus, without waiting for it.
    void start();

    KeyringAgent *agent() const { return m_agent; }

Q_SIGNALS:
    // It has the name on the bus.
    void ready();

private:
    void onConnected(GDBusConnection *bus);

    KeyringAgent *m_agent;
    GcrSystemPrompter *m_prompter = nullptr;
    // It is on the bus.
    bool m_registered = false;
    unsigned m_name = 0;
};

// The apps pinned to the dock: desktop file IDs in the setting Dock/pinned
// of ~/.config/mfruitos/shell.conf, or of /etc/xdg/mfruitos/shell.conf when
// the person has not changed them. The dock shows them; the home screen
// leaves them out, as a phone does. Both follow changed().
#pragma once

#include <QObject>
#include <QStringList>

class Pinned : public QObject
{
    Q_OBJECT

public:
    static Pinned *instance();

    // The pinned apps when no setting gives them.
    static QStringList defaults();
    // The pinned apps the settings give, or the defaults.
    QStringList apps() const { return m_apps; }

    // After the others; saved at once. Nothing happens for one that is
    // there already, or is not.
    void add(const QString &id);
    void remove(const QString &id);
    // Before another that is there, or after the others when `before` is
    // not; one that is there already moves.
    void put(const QString &id, const QString &before);
    // What the shell came with again, or the system's (shell.conf).
    void reset();
    // Reads the settings again.
    void reload();

Q_SIGNALS:
    void changed();

private:
    explicit Pinned(QObject *parent = nullptr);
    void set(const QStringList &apps);
    QStringList m_apps;
};

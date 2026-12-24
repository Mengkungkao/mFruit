// The on-screen keyboard for the status bar's keyboard button: Raspberry
// Pi's, squeekboard, which types into every app. It is shown and hidden over
// D-Bus (sm.puri.OSK0 on the session bus: SetVisible, and its Visible
// property, which it signals). raspi-config's On-screen Keyboard option
// decides whether it starts with the session, through
// /etc/xdg/autostart/squeekboard.desktop; Always Off takes that file away,
// and then there is no button. When it is not running, the button starts it
// (Raspberry Pi's sbout, which picks the screen) and shows it once it is on
// the bus. Nothing is polled: the bus says when it comes and goes, and the
// autostart file's folder is watched.
#pragma once

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class QDBusServiceWatcher;
class QFileSystemWatcher;

class Keyboard : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // squeekboard is installed, and raspi-config has not turned it off.
    Q_PROPERTY(bool available READ available NOTIFY changed)
    // It is on the session bus.
    Q_PROPERTY(bool running READ running NOTIFY changed)
    // It shows.
    Q_PROPERTY(bool visible READ visible NOTIFY changed)

public:
    explicit Keyboard(QObject *parent = nullptr);

    bool available() const { return m_available; }
    bool running() const { return m_running; }
    bool visible() const { return m_visible; }

    // Shows it, or hides it; starts it first when it is not running.
    Q_INVOKABLE void toggle();
    // Looks again at what decides available.
    void recheck();

    // What starts it: Raspberry Pi's sbout, else squeekboard itself, if
    // executable; none otherwise.
    static QStringList startCommand(const QString &sbout, const QString &squeekboard);

Q_SIGNALS:
    void changed();

private Q_SLOTS:
    void ownerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void visibleRead(bool visible);
    void propertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void readVisible();
    void setVisible(bool visible);
    void start();

    QString m_autostart;
    QString m_sbout;
    QString m_squeekboard;
    QDBusServiceWatcher *m_watcher;
    QFileSystemWatcher *m_files;
    bool m_available = false;
    bool m_running = false;
    bool m_visible = false;
    // Started from the button: show it once it is on the bus.
    bool m_showWhenRunning = false;
};

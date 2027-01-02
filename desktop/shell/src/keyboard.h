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
//
// It opens by itself, when a text field is pressed, only with no keyboard
// connected (KeyboardDevices). squeekboard goes by the setting
// org.gnome.desktop.a11y.applications screen-keyboard-enabled, which this
// sets: off while a keyboard is connected, on while none is, and on too for
// as long as the one the button opened shows, because squeekboard forgets the
// button once a text field is entered or left. With no keyboard connected it
// is started, not shown, if the session did not (raspi-config's Autodetect
// starts it only for a touch screen). Settings' Accessibility page can have it
// so with a keyboard too (AccessChoices::keyboardAlways).
#pragma once

#include <QObject>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

class AccessChoices;
class KeyboardDevices;
class QDBusServiceWatcher;
class QFileSystemWatcher;
class QTimer;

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
    // A passcode is typed on number buttons: there is a touch screen, or no
    // keyboard.
    Q_PROPERTY(bool passcodeButtons READ passcodeButtons NOTIFY devicesChanged)

public:
    explicit Keyboard(QObject *parent = nullptr);
    ~Keyboard() override;

    bool available() const { return m_available; }
    bool running() const { return m_running; }
    bool visible() const { return m_visible; }
    bool passcodeButtons() const;

    // Shows it, or hides it; starts it first when it is not running.
    Q_INVOKABLE void toggle();
    // Looks again at what decides available.
    void recheck();

    // What starts it: Raspberry Pi's sbout, else squeekboard itself, if
    // executable; none otherwise.
    static QStringList startCommand(const QString &sbout, const QString &squeekboard);

Q_SIGNALS:
    void changed();
    void devicesChanged();
    // The button asked for it, and it will not come.
    void failed();

private Q_SLOTS:
    void ownerChanged(const QString &name, const QString &oldOwner, const QString &newOwner);
    void visibleRead(bool visible);
    void propertiesChanged(const QString &interface, const QVariantMap &changed, const QStringList &invalidated);

private:
    void readVisible();
    void setVisible(bool visible);
    void refused(const QString &why);
    void giveUp();
    // Starts it, to show it once it is on the bus or only to have it ready.
    void start(bool show);
    void keyboardsChanged();
    // It opens for text fields: no keyboard is connected, or always.
    bool wanted() const;
    // Has it ready for a text field, when it is wanted.
    void getReady();
    // The button asked for it, or that is over.
    void setAsked(bool asked);
    void applyRule();

    QString m_autostart;
    QString m_sbout;
    QString m_squeekboard;
    QDBusServiceWatcher *m_watcher;
    QFileSystemWatcher *m_files;
    KeyboardDevices *m_devices;
    AccessChoices *m_access;
    // At first, the session's own start of it has this long.
    QTimer *m_grace;
    // Set from its start until it is on the bus, or too long has passed.
    QTimer *m_starting;
    // GSettings, null without the schema.
    void *m_settings = nullptr;
    bool m_available = false;
    bool m_running = false;
    bool m_visible = false;
    // Asked for with the button: from the press until it hides.
    bool m_asked = false;
    // The button was pressed before it ran: show it once it is on the bus.
    bool m_showWhenRunning = false;
};

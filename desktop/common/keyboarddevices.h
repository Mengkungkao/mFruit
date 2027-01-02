// The keyboards connected to the computer, by USB, by Bluetooth or built in,
// as udev knows them: for the on-screen keyboards of the desktop (the shell)
// and the login screen (the greeter), which open by themselves only when
// there are none. udev says when a device comes or goes; nothing is
// polled.
//
// A wireless mouse's USB receiver often says it is a keyboard as well, for
// the mouse's extra buttons. A real USB keyboard has lights for Caps Lock and
// the others, which the computer turns on (they are in what the device says
// of itself, lit or not), and such a receiver has none: a USB device counts
// only with them. A wireless keyboard's receiver counts for as long as it is
// plugged in, for it does not say whether the keyboard is on.
//
// One that a program makes (uinput) does not count: RustDesk has one for the
// keys that come over the network, for as long as it runs, and nobody has
// it under their hands.
//
// It knows of touch screens too, for the passcode's number buttons, and of
// trackpads, for Settings' page about them.
#pragma once

#include <QByteArray>
#include <QObject>

class QFileSystemWatcher;
class QSocketNotifier;
class QTimer;
struct udev;
struct udev_monitor;

class KeyboardDevices : public QObject
{
    Q_OBJECT

public:
    explicit KeyboardDevices(QObject *parent = nullptr);
    ~KeyboardDevices() override;

    bool connected() const { return m_connected; }
    // There is a touch screen.
    bool touchScreen() const { return m_touchScreen; }
    // There is a trackpad.
    bool touchpad() const { return m_touchpad; }

    // Whether an input device is a keyboard a person types on: what udev
    // says of it (ID_INPUT_KEYBOARD), and the kernel's bus type and lights,
    // both in hexadecimal, as in /sys, and where it is there.
    static bool counts(bool udevKeyboard, const QByteArray &busType, const QByteArray &lights,
                       const QByteArray &sysPath = {});

Q_SIGNALS:
    void connectedChanged();
    void touchScreenChanged();
    void touchpadChanged();

private:
    struct Found {
        bool keyboard = false;
        bool touchScreen = false;
        bool touchpad = false;
    };
    void look();
    Found find() const;

    // The tests' stand-in for udev: a folder, with a file for each keyboard,
    // and ones called touchscreen and touchpad.
    QString m_folder;
    QFileSystemWatcher *m_files = nullptr;
    udev *m_udev = nullptr;
    udev_monitor *m_monitor = nullptr;
    QSocketNotifier *m_notifier = nullptr;
    QTimer *m_settle;
    bool m_connected = false;
    bool m_touchScreen = false;
    bool m_touchpad = false;
};

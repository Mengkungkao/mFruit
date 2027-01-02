#include "keyboarddevices.h"

#include <QDir>
#include <QFileSystemWatcher>
#include <QLoggingCategory>
#include <QSocketNotifier>
#include <QTimer>

#include <libudev.h>

// QT_LOGGING_RULES="mfruit.keyboards.debug=true" says what it finds.
Q_LOGGING_CATEGORY(lcKeyboards, "mfruit.keyboards", QtInfoMsg)

namespace {
// The kernel's BUS_USB (linux/input.h).
constexpr int busUsb = 0x03;
// A receiver is several devices, which come and go together.
constexpr int settleMs = 150;
} // namespace

KeyboardDevices::KeyboardDevices(QObject *parent)
    : QObject(parent)
    , m_folder(qEnvironmentVariable("MFRUIT_KEYBOARDS"))
    , m_settle(new QTimer(this))
{
    m_settle->setSingleShot(true);
    m_settle->setInterval(settleMs);
    connect(m_settle, &QTimer::timeout, this, &KeyboardDevices::look);
    const auto settle = [this] { m_settle->start(); };
    if (!m_folder.isEmpty()) {
        m_files = new QFileSystemWatcher({m_folder}, this);
        connect(m_files, &QFileSystemWatcher::directoryChanged, this, settle);
    } else if ((m_udev = udev_new())) {
        // "udev", not "kernel": told once udev has said what the device is.
        m_monitor = udev_monitor_new_from_netlink(m_udev, "udev");
        if (m_monitor && udev_monitor_filter_add_match_subsystem_devtype(m_monitor, "input", nullptr) >= 0
            && udev_monitor_enable_receiving(m_monitor) >= 0) {
            m_notifier = new QSocketNotifier(udev_monitor_get_fd(m_monitor), QSocketNotifier::Read, this);
            connect(m_notifier, &QSocketNotifier::activated, this, [this, settle] {
                while (udev_device *device = udev_monitor_receive_device(m_monitor))
                    udev_device_unref(device);
                settle();
            });
        } else {
            qCWarning(lcKeyboards) << "udev does not say when a keyboard comes or goes";
        }
    }
    // Following before looking, so none is missed in between.
    const Found found = find();
    m_connected = found.keyboard;
    m_touchScreen = found.touchScreen;
    m_touchpad = found.touchpad;
    qCDebug(lcKeyboards) << "keyboards:" << (m_connected ? "connected" : "none connected");
}

KeyboardDevices::~KeyboardDevices()
{
    // It watches the monitor's socket: it goes first.
    delete m_notifier;
    if (m_monitor)
        udev_monitor_unref(m_monitor);
    if (m_udev)
        udev_unref(m_udev);
}

bool KeyboardDevices::counts(bool udevKeyboard, const QByteArray &busType, const QByteArray &lights,
                             const QByteArray &sysPath)
{
    // A Bluetooth keyboard is under devices/virtual too, but in misc/uhid.
    if (!udevKeyboard || sysPath.startsWith("/sys/devices/virtual/input/"))
        return false;
    if (busType.trimmed().toInt(nullptr, 16) != busUsb)
        return true;
    // Words in hexadecimal, a bit for each light.
    for (const QByteArray &word : lights.simplified().split(' ')) {
        if (word.toULongLong(nullptr, 16) != 0)
            return true;
    }
    return false;
}

KeyboardDevices::Found KeyboardDevices::find() const
{
    Found found;
    if (!m_folder.isEmpty()) {
        QStringList files = QDir(m_folder).entryList(QDir::Files);
        found.touchScreen = files.removeAll(QStringLiteral("touchscreen")) > 0;
        found.touchpad = files.removeAll(QStringLiteral("touchpad")) > 0;
        found.keyboard = !files.isEmpty();
        return found;
    }
    if (!m_udev)
        return found;
    udev_enumerate *list = udev_enumerate_new(m_udev);
    udev_enumerate_add_match_subsystem(list, "input");
    udev_enumerate_add_match_sysname(list, "event*");
    udev_enumerate_scan_devices(list);
    for (udev_list_entry *entry = udev_enumerate_get_list_entry(list);
         entry && !(found.keyboard && found.touchScreen && found.touchpad);
         entry = udev_list_entry_get_next(entry)) {
        udev_device *event = udev_device_new_from_syspath(m_udev, udev_list_entry_get_name(entry));
        if (!event)
            continue;
        const bool udevKeyboard = qstrcmp(udev_device_get_property_value(event, "ID_INPUT_KEYBOARD"), "1") == 0;
        if (qstrcmp(udev_device_get_property_value(event, "ID_INPUT_TOUCHSCREEN"), "1") == 0)
            found.touchScreen = true;
        if (qstrcmp(udev_device_get_property_value(event, "ID_INPUT_TOUCHPAD"), "1") == 0)
            found.touchpad = true;
        // The input device the event device reads: it holds what the device
        // says of itself. It belongs to event, and goes with it.
        if (udev_device *input = udev_device_get_parent_with_subsystem_devtype(event, "input", nullptr)) {
            const bool keyboard = counts(udevKeyboard, udev_device_get_sysattr_value(input, "id/bustype"),
                                         udev_device_get_sysattr_value(input, "capabilities/led"),
                                         udev_device_get_syspath(input));
            found.keyboard = found.keyboard || keyboard;
            if (keyboard)
                qCDebug(lcKeyboards) << "keyboards:" << udev_device_get_sysattr_value(input, "name");
        }
        udev_device_unref(event);
    }
    udev_enumerate_unref(list);
    return found;
}

void KeyboardDevices::look()
{
    const Found found = find();
    if (found.touchScreen != m_touchScreen) {
        m_touchScreen = found.touchScreen;
        Q_EMIT touchScreenChanged();
    }
    if (found.touchpad != m_touchpad) {
        m_touchpad = found.touchpad;
        Q_EMIT touchpadChanged();
    }
    if (found.keyboard == m_connected)
        return;
    m_connected = found.keyboard;
    qCDebug(lcKeyboards) << "keyboards:" << (m_connected ? "connected" : "none connected");
    Q_EMIT connectedChanged();
}

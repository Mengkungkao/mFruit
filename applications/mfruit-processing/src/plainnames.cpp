#include "plainnames.h"

#include <iterator>

using namespace Qt::StringLiterals;

namespace {

struct Row
{
    const char *unit;
    const char *name;
    const char *glyph;
};

// A name with an @ stands for all of its kind: getty@tty1.service.
const Row systemRows[] = {
    {"NetworkManager.service", "Network Manager", "ethernet"},
    {"alsa-restore.service", "Sound Cards", "speaker"},
    {"alsa-state.service", "Sound Cards", "speaker"},
    {"avahi-daemon.service", "Network Discovery", "ethernet"},
    {"bluetooth.service", "Bluetooth", "bluetooth"},
    {"cron.service", "Timed Tasks", "clock"},
    {"cups-browsed.service", "Printer Search", ""},
    {"cups.service", "Printing", ""},
    {"dbus.service", "App Messages", ""},
    {"getty@.service", "Text Login", "keyboard"},
    {"greetd.service", "Login Screen", "lock"},
    {"mfruitos-system.service", "mFruit OS Settings", "switches"},
    {"mfruitos-wifi-keepalive.service", "Wi-Fi Keep-Alive", "wifi"},
    {"packagekit.service", "Software Updates", "update"},
    {"polkit.service", "Permissions", "lock"},
    {"rtkit-daemon.service", "Sound Priority", "speaker"},
    {"serial-getty@.service", "Serial Login", "keyboard"},
    {"ssh.service", "Remote Login Service", "lock"},
    {"systemd-hostnamed.service", "Computer Name", "info"},
    {"systemd-journald.service", "System Log", "info"},
    {"systemd-localed.service", "Language and Keyboard", "keyboard"},
    {"systemd-logind.service", "Logins", "lock"},
    {"systemd-timedated.service", "Date and Time", "clock"},
    {"systemd-timesyncd.service", "Network Time", "clock"},
    {"systemd-udevd.service", "Device Detection", "chip"},
    {"udisks2.service", "Disks", ""},
    {"upower.service", "Battery and Power", "battery"},
    {"user@.service", "Session Manager", ""},
    {"wayvnc-control.service", "Screen Sharing Control", "display"},
    {"wayvnc.service", "Screen Sharing", "display"},
    {"wpa_supplicant.service", "Wi-Fi", "wifi"},
};

const Row personalRows[] = {
    {"at-spi-dbus-bus.service", "Accessibility", ""},
    {"dbus.service", "App Messages", ""},
    {"dconf.service", "App Settings", "switches"},
    {"filter-chain.service", "Sound Effects", "speaker"},
    {"gcr-ssh-agent.service", "Keys for Remote Login", "lock"},
    {"gnome-keyring-daemon.service", "Saved Passwords", "lock"},
    {"gvfs-daemon.service", "Drives and Network Folders", ""},
    {"mfruit-shell.service", "Home Screen and Dock", "grid"},
    {"mfruitos-core.service", "App Launcher", "grid"},
    {"mfruitos-displays.service", "Screen Settings", "display"},
    {"mfruitos-hardware.service", "Connected Hardware", "chip"},
    {"mpris-proxy.service", "Bluetooth Media Keys", "bluetooth"},
    {"pipewire-pulse.service", "Sound for Apps", "speaker"},
    {"pipewire.service", "Sound", "speaker"},
    {"ssh-agent.service", "Keys for Remote Login", "lock"},
    {"wireplumber.service", "Sound Devices", "speaker"},
    {"xdg-desktop-portal-gtk.service", "App Windows and Files", ""},
    {"xdg-desktop-portal-wlr.service", "Screen Recording", "display"},
    {"xdg-desktop-portal.service", "App Requests", ""},
    {"xdg-document-portal.service", "Shared Files", ""},
    {"xdg-permission-store.service", "App Permissions", "lock"},
};

template<size_t size>
PlainName find(const Row (&rows)[size], const QString &unit)
{
    for (const Row &row : rows) {
        if (unit == QLatin1StringView(row.unit))
            return {QString::fromLatin1(row.name), QString::fromLatin1(row.glyph)};
    }
    return {};
}

} // namespace

PlainName plainName(const QString &unit, bool personal)
{
    // getty@tty1.service is a getty@.service.
    QString name = unit;
    const qsizetype at = unit.indexOf(u'@');
    if (at >= 0)
        name = unit.first(at + 1) + unit.sliced(qMax(at + 1, unit.lastIndexOf(u'.')));
    return personal ? find(personalRows, name) : find(systemRows, name);
}

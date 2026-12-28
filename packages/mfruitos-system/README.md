# mfruitos-system

The mFruit OS system service, `org.mfruitos.System1` on the system bus: the
computer's name, its time zone, its clock, the Raspberry Pi's interfaces and
how it starts, which only an administrator may change, through raspi-config,
systemd-timedated and systemd and behind polkit; restarting and shutting
down; and what the firmware says about power and heat. Its code is in
[platform/system](../../platform/system/README.md) and its interfaces in
[platform/dbus](../../platform/dbus/README.md); `system/` and `dbus/` here
are links to them.

| Installs | What |
|---|---|
| `/usr/libexec/mfruitos-system` | The service, a C program on GLib, run as root |
| `/usr/share/dbus-1/interfaces/org.mfruitos.System1.Settings.xml`, `org.mfruitos.System1.Power.xml` | Its interfaces, as compiled into it |
| `/usr/share/dbus-1/system-services/org.mfruitos.System1.service` | D-Bus starts it on the first call, as root |
| `/usr/lib/systemd/system/mfruitos-system.service` | ... through this systemd unit |
| `/usr/libexec/mfruitos-wifi-keepalive`, `/usr/lib/systemd/system/mfruitos-wifi-keepalive.service` | One ping to the router every 30 seconds while the computer is on Wi-Fi, so that the router does not forget it; it runs without any rights, from the installation on |
| `/usr/share/dbus-1/system.d/org.mfruitos.System1.conf` | The system bus's policy: only root may own the name |
| `/usr/share/polkit-1/actions/org.mfruitos.system1.policy` | The polkit actions it asks about |
| `/usr/share/polkit-1/rules.d/org.mfruitos.system1.rules` | An administrator at the screen needs no password |
| `/usr/share/polkit-1/rules.d/org.mfruitos.packages.rules` | ... nor to install, update and remove signed packages through PackageKit, in mFruit Store and Software Update |

It builds with CMake against GLib (`libglib2.0-dev`), and the build runs its
unit tests. It depends on GLib, the system bus, polkit (`polkitd`),
`raspi-config` and `linux-sysctl-defaults` (which lets anyone ping), and
recommends `raspi-utils`, which has `vcgencmd`.

## Tests

- `tests/test_system.py`: builds it, runs the unit tests, then the service
  on a private bus with stand-ins for raspi-config, apt-get, vcgencmd,
  polkit, systemd, timedated and logind.
- `tests/test_wifi_keepalive.py`: runs `mfruitos-wifi-keepalive` with the
  loopback device standing for the Wi-Fi one.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite with the
  real raspi-config and polkit: `tests/test_system_dpkg.py`, where a user
  who is not an administrator gets a password prompt and an administrator
  succeeds.
- `tests/device/system.sh`: on a Pi.

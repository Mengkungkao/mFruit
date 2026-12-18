# platform/pi

`raspi.py` reads and changes Raspberry Pi settings through
`raspi-config nonint`, Raspberry Pi's own non-interactive interface. mFruit OS
has no settings tool of its own for these: raspi-config edits `config.txt`,
`cmdline.txt` and the services exactly as it does on Raspberry Pi OS, and the
wrapper only gives it a Python interface with checked input and clear results.

| Setting | Read | Change | raspi-config functions | Restart |
|---|---|---|---|---|
| I2C | `i2c()` | `set_i2c(on)` | `get_i2c`, `do_i2c` | yes |
| SPI | `spi()` | `set_spi(on)` | `get_spi`, `do_spi` | yes |
| Serial port | `serial()` | `set_serial("off" / "port" / "console")` | `get_serial_hw`, `get_serial_cons`, `do_serial_hw`, `do_serial_cons` | yes |
| Camera detection | `camera()` | `set_camera(on)` | `get_camera`, `do_camera` | yes |
| SSH | `ssh()` | `set_ssh(on)` | `get_ssh`, `do_ssh` | no |
| VNC | `vnc()` | `set_vnc(on)` | `get_vnc`, `do_vnc` | no |
| Wi-Fi country | `wifi_country()` | `set_wifi_country("AU")` | `get_wifi_country`, `do_wifi_country` | no |
| Hostname | `hostname()` | `set_hostname("name")` | `get_hostname`, `do_hostname` | yes |
| Boot | `boot()` | `set_boot("console" / "console-autologin" / "desktop" / "desktop-autologin")` | `get_boot_cli`, `get_autologin`, `do_boot_behaviour` B1–B4 | yes |

Each `set_*` call reads the setting, runs raspi-config only if the value
differs, reads it back, and returns a `Change`: `before`, `after`, `reboot`
and `message()`. If raspi-config fails, or runs but the value does not change,
it raises `RaspiConfigError`. Input is checked before raspi-config runs. That
matters most for the hostname: in nonint mode raspi-config does not check it,
and puts it into a `sed` command.

## Restart

I2C, SPI, the serial port, camera detection, the boot mode and the hostname
take effect after a restart. `Change.reboot` is then `True` and the message
ends with "Restart the computer for this to take effect." Any tool or screen
that changes these must say so too. raspi-config itself asks for a restart
only for some of them; the wrapper says it for all.

## Serial port and Bluetooth

`"port"` turns on the serial port on the 40-pin header; `"console"` also puts
a login shell on it. Bluetooth and the serial port can share a UART. On a
board where Bluetooth uses the full UART, raspi-config leaves it there and the
serial port gets the mini UART: Bluetooth keeps working. Giving the serial
port the full UART instead, with `dtoverlay=disable-bt` in `config.txt`, turns
Bluetooth off. Turning the serial port on returns this as a note in the
message. Which boards are like this is in `hardware/profiles/`.

A fresh Raspberry Pi OS has `console=serial0,115200` in `cmdline.txt` but the
port off. `serial()` reads that as `"off"`: there is no port to log in on.

## Using it

Reading needs no privileges. Changing needs root, because raspi-config writes
to `/boot/firmware` and `/etc`: as another user, `set_*` raises
`PermissionError` before running anything. The desktop will reach it through
a privileged service with polkit, never by running the UI as root. To run
raspi-config through another command, pass it:
`RaspiConfig(command=("sudo", "raspi-config"))`.

The folder `platform/` has the name of a module in Python's standard library,
so `import platform.pi.raspi` does not work. Put this folder on the path and
`import raspi`, or run the file:

```sh
python3 raspi.py status          # every setting, as name=value
python3 raspi.py i2c             # one setting
sudo python3 raspi.py i2c on     # change it
sudo python3 raspi.py serial port
sudo python3 raspi.py wifi-country AU
sudo python3 raspi.py boot console-autologin
```

`status` prints values in the form the commands take, so a saved status can be
put back setting by setting.

## Limits

- Boot to the desktop works only with LightDM, which raspi-config's
  `do_boot_behaviour` checks for. The mFruit OS desktop (greetd and labwc) is
  a later prompt; until then `set_boot("desktop")` fails with a message that
  says so. Raspberry Pi OS Lite has no desktop either.
- VNC: raspi-config turns on wayvnc under labwc, and otherwise installs and
  starts RealVNC Server. Without a desktop neither has anything to show.
- raspi-config can set a Wi-Fi country but not take it away.

## Tests

- `tests/test_raspi.py`: unit tests against a stand-in for raspi-config.
- `tests/conversion/raspi-tools.sh`: the real raspi-config in the Raspberry Pi
  OS Lite container, after the conversion to mFruit OS. Each setting is turned
  to another value and back, with checks of the files raspi-config changes.
- `tests/device/pi-tools.sh`: the same on a Pi, then I2C, SPI, the serial port
  and camera detection on, a restart, and checks that the device nodes in the
  board's hardware profile appear and Bluetooth stays.

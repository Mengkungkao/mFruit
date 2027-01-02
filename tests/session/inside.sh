#!/bin/sh
# The session test, inside a container made from the Raspberry Pi OS Lite
# image; tests/session/run.sh starts it as root, with the repository at /src
# (read-only) and the place for pictures at /out. It installs the built
# packages with apt, from Raspberry Pi OS's own sources (Debian and
# archive.raspberrypi.com) for everything else, and runs the tests:
# tests/test_system_dpkg.py last, as it starts a system bus.
set -eu

export DEBIAN_FRONTEND=noninteractive PYTHONDONTWRITEBYTECODE=1
# The pictures and logs go back to the user who ran run.sh, however this ends.
trap 'chown -R "$HOST_UID:$HOST_GID" /out' EXIT

# apt reads local packages as its sandbox user.
mkdir -p /tmp/debs
# mfruitos-desktop brings the rest from Raspberry Pi OS's sources: Chromium,
# PCManFM, PipeWire, UPower, Xwayland.
for package in mfruitos-theme mfruitos-desktop-theme mfruitos-shell mfruitos-session \
	mfruitos-greeter mfruitos-desktop mfruitos-core mfruitos-system mfruitos-settings \
	mfruitos-store mfruitos-processing mfruitos-hardware mfruitos-gpio \
	mfruitos-apps mfruitos-keyring mfruitos-lock mfruitos-mdeveloper mfruitos-browser; do
	cp /src/build/out/"$package"/*.deb /tmp/debs/
done
# With it mFruit Store fetches Pi-Apps from the internet, which is not ours to
# test here. Its password window is: that is unpacked beside the system.
for deb in /tmp/debs/mfruitos-store-pi-apps_*.deb; do
	dpkg-deb -x "$deb" /opt/store-pi-apps
done
rm -f /tmp/debs/mfruitos-store-pi-apps*.deb
chmod -R a+rX /tmp/debs

apt-get update -q
apt-get install -y -q --no-install-recommends /tmp/debs/*.deb
# What the tests use: pytest, grim for pictures, fontconfig's fc-match,
# gsettings, GTK 3 for Python; for the status bar, python-dbusmock and a
# D-Bus daemon for the stand-in NetworkManager, UPower and BlueZ, and
# PulseAudio with pactl for the sound; wtype to press keys (the Super key,
# typing in search, Alt+Tab) and wlrctl to move and click the pointer (the
# status bar's icons); notify-send, as from a terminal; wlr-randr to turn the
# screen off and on, as a cable pulled out and pushed in; htop, and xterm for
# it to run in (Zutty, which the image has, wants a GPU); Tk for Python, for a
# window like Thonny's; PackageKit, which Settings recommends, for its
# Software Update page. The lists have no catalogue of apps, as appstream came
# after them: mFruit Store has to get it.
apt-get install -y -q --no-install-recommends python3-pytest grim fontconfig \
	libglib2.0-bin python3-gi gir1.2-gtk-3.0 python3-dbusmock python3-dbus dbus-daemon \
	pulseaudio pulseaudio-utils wtype wlrctl libnotify-bin wlr-randr htop xterm \
	python3-tk packagekit gnome-keyring
# D-Bus wants a machine ID, which the image leaves to the first boot.
dbus-uuidgen --ensure
dpkg-query -W -f '${Package} ${Version}\n' labwc cage greetd qml-qt6 \
	qml6-module-org-kde-layershell mfruitos-greeter mfruitos-session mfruitos-shell \
	mfruitos-desktop-theme mfruitos-theme mfruitos-desktop mfruitos-core mfruitos-system \
	mfruitos-settings mfruitos-store mfruitos-processing mfruitos-gpio python3-gpiozero \
	python3-lgpio polkitd packagekit appstream mfruitos-mdeveloper mfruitos-browser \
	raspi-config chromium pcmanfm

cd /src
MFRUITOS_SESSION_TEST=1 MFRUITOS_TEST_OUT=/out python3 -m pytest -q -rs -p no:cacheprovider \
	tests/test_session_dpkg.py tests/test_two_screens_dpkg.py tests/test_greeter.py \
	tests/test_hardware_dpkg.py tests/test_apps_dpkg.py \
	tests/test_system_dpkg.py
# The helper of GPIO & Sensors as installed, with Raspberry Pi's GPIO Zero 2 and
# lgpio: the build container has Debian's GPIO Zero 1.6.
MFRUIT_GPIO_HELPER=/usr/share/mfruit-gpio python3 -m pytest -q -rs -p no:cacheprovider \
	tests/test_gpio_helper.py

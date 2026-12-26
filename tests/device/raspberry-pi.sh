#!/bin/sh
# Device test for the Raspberry Pi page of mfruitos-settings: the interfaces of
# a Pi and how it starts, with the owner at its screen. Over SSH, as the
# person logged in to the mFruit OS desktop on the Pi, who is an administrator
# (in the group sudo):
#
#   tests/device/raspberry-pi.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-system 0.3,
# mfruitos-greeter 0.6 and mfruitos-settings 0.9, or later): sudo on the Pi
# asks for the password of that user; type it when asked.
#
# The test opens Settings at its Raspberry Pi page on the Pi's screen, with
# its debug messages on, and asks the owner to turn I2C, VNC and automatic
# login on, then to RESTART THE PI from the page: save your work on it first.
# When the Pi is back it must have an I2C bus and be logged in to the desktop
# without anyone typing a password. Then the owner puts the settings back.
# SSH is not touched: the test runs over it. VNC installs wayvnc from Raspberry
# Pi's archive if it is missing (the Pi needs the internet); it stays
# installed, turned off.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/raspberry-pi.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
address=${host#*@}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/raspberry-pi-$stamp.log
unit=mfruit-settings-raspberry-pi-test
dropin=/etc/systemd/system/getty@tty1.service.d/autologin.conf
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

# What a command on the Pi prints, without a terminal.
on_pi() {
	# shellcheck disable=SC2029 # expands here on purpose
	ssh -o ConnectTimeout=5 "$host" "$@" 2>/dev/null
}

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) say "PASS: $2" ;;
	*) say "FAIL: not $2" ;;
	esac
}

wait_for_owner() {
	printf '%s\nPress Return here when done. ' "$1"
	read -r _ </dev/tty
}

# check <what it is> <what it must be> <words>
check() {
	if [ "$1" = "$2" ]; then say "PASS: $3"; else say "FAIL: not $3: it is ${1:-nothing}, not $2"; fi
}

# A setting as raspi-config reads it: 0 is on, 1 off.
raspi() { on_pi "raspi-config nonint get_$1"; }

# Who is logged in automatically, or nothing.
autologin() { on_pi "sed -n 's/^ExecStart=.*--autologin \([^ ]*\).*/\1/p' $dropin 2>/dev/null" || true; }

desktop_runs() { on_pi "pgrep -u $person -x labwc" >/dev/null; }

vnc_answers() { timeout 5 bash -c "exec 3<>/dev/tcp/$address/5900" 2>/dev/null; }

app_log() { on_pi "journalctl --user-unit=$unit --boot --no-pager -o short-monotonic"; }

open_page() {
	on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
		systemd-run --user --quiet --collect --unit=$unit \
		--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings raspberry-pi" || true
	sleep 4
	if [ "$(on_pi "systemctl --user is-active $unit")" = active ]; then
		say "PASS: Settings is running"
	else
		say "FAIL: Settings is not running"
		app_log | tail -n 20 | tee -a "$log"
		exit 1
	fi
}

qml_warnings() {
	if app_log | tee -a "$log" | grep -qE '\.qml:[0-9]+'; then
		say "FAIL: QML warnings in the log"
	else
		say "PASS: no QML warnings"
	fi
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -q "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
	# The Pi may be switched off without shutting down.
	on_pi sync
fi

for need in mfruitos-system:0.3 mfruitos-greeter:0.6 mfruitos-settings:0.9; do
	package=${need%:*}
	version=$(on_pi "dpkg-query -W -f '\${Version}' $package") || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
if desktop_runs; then
	say "PASS: $person is logged in to the desktop"
else
	say "FAIL: $person is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi

say "== As it is now"
was_i2c=$(raspi i2c)
was_vnc=$(raspi vnc)
was_autologin=$(autologin)
boot=$(on_pi cat /proc/sys/kernel/random/boot_id)
say "INFO: I2C $was_i2c, VNC $was_vnc (0 is on), automatic login: ${was_autologin:-nobody}, starts to $(on_pi systemctl get-default)"

say "== Settings at its Raspberry Pi page"
open_page
ask "Do the switches show what the line above says?" "the page shows the settings"

say "== VNC"
if [ "$was_vnc" != 0 ]; then
	wait_for_owner "On the Pi: turn VNC on, and wait until it says how to reach this computer (a few minutes the first time)."
fi
check "$(raspi vnc)" 0 "VNC is on"
if vnc_answers; then say "PASS: a VNC server answers at $address"; else say "FAIL: no VNC server answers at $address"; fi
if [ "$was_vnc" != 0 ]; then
	wait_for_owner "Turn VNC off again."
	check "$(raspi vnc)" 1 "VNC is off"
	if vnc_answers; then say "FAIL: a VNC server still answers"; else say "PASS: no VNC server answers"; fi
fi

say "== I2C and automatic login"
if [ "$was_i2c" != 0 ]; then
	wait_for_owner "Turn I2C on."
	ask "Did a bar with Restart Now come up at the bottom, naming I2C, with no password asked for?" "the page offers to restart"
	check "$(raspi i2c)" 0 "I2C is on in config.txt"
fi
if [ "$was_autologin" != "$person" ]; then
	wait_for_owner "Turn Log In Automatically on."
fi
check "$(autologin)" "$person" "$person is to be logged in automatically"
on_pi sync
qml_warnings

say "== Restarting"
if [ "$was_i2c" != 0 ]; then
	wait_for_owner "Save what is open on the Pi. Then tap Restart Now, and Restart."
else
	say "INFO: I2C was on already, so nothing waits for a restart"
	wait_for_owner "Save what is open on the Pi. Then restart it from Control Centre or its power menu."
fi
say "Waiting for the Pi to come back (up to 4 minutes). Do not type anything on it."
tries=0
back=
while [ $tries -lt 48 ]; do
	now=$(on_pi cat /proc/sys/kernel/random/boot_id) || now=
	if [ -n "$now" ] && [ "$now" != "$boot" ]; then
		back=1
		break
	fi
	tries=$((tries + 1))
	sleep 5
done
if [ -z "$back" ]; then
	say "FAIL: the Pi did not restart, or did not come back"
	exit 1
fi
say "PASS: the Pi restarted"
sleep 25
if desktop_runs; then say "PASS: $person is logged in to the desktop"; else say "FAIL: $person is not logged in to the desktop"; fi
ask "Did the Pi go to the desktop by itself, with no login screen and no text on the way?" "the desktop came by itself"
if on_pi 'ls /dev/i2c-*' | tee -a "$log" | grep -q /dev/i2c-1; then
	say "PASS: there is an I2C bus, /dev/i2c-1"
else
	say "FAIL: there is no /dev/i2c-1"
fi
run 'journalctl -b -u greetd.service --no-pager | head -n 12' || true

say "== Putting it back"
open_page
if [ "$was_autologin" != "$person" ]; then
	wait_for_owner "Turn Log In Automatically off."
	check "$(autologin)" "" "nobody is logged in automatically"
fi
if [ "$was_i2c" != 0 ]; then
	wait_for_owner "Turn I2C off, unless you want to keep it."
fi
wait_for_owner "Log out of the desktop, and look at what comes."
ask "Did the login screen come?" "logging out shows the login screen"
qml_warnings
run 'journalctl -u mfruitos-system.service --boot --no-pager | tail -n 20' || true
on_pi "systemctl --user stop $unit" || true
on_pi sync

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

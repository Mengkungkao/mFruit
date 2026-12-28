#!/bin/sh
# Phase check of Prompt 06, services and Settings, on a real Raspberry Pi 4B:
# join Wi-Fi, pair a Bluetooth keyboard, change the audio output, the display
# scale and the time zone, enable I2C and reboot, all from Settings. Over SSH,
# as the person logged in to the mFruit OS desktop on the Pi, who is an
# administrator (in the group sudo):
#
#   tests/device/settings-phase.sh [--only <step>,...] <user>@<address> [<.deb> ...]
#
# --only does some of the steps, after a run in which the others passed:
# wifi, keyboard, sound, scale, zone and i2c. It restarts the Pi too, since
# each step also has to be so afterwards.
#
# The .deb files, if given, are installed first: sudo on the Pi asks for the
# password of that user; type it when asked.
#
# Have ready: the Wi-Fi password, a Bluetooth keyboard, a second thing that
# plays sound (headphones, or a screen with speakers), and a wired mouse or a
# touch screen. It takes about 15 minutes and RESTARTS THE PI: save your work
# on it first. The script opens Settings once, says what to change there, and
# checks each change with the Pi's own tools; after the restart it checks that
# all of it is still so. The tests for each page (wifi.sh, bluetooth.sh, ...)
# go into detail; this one asks only what the phase promises. It leaves the
# settings as you chose them.
#
# The result goes into docs/testing/settings.md. The session is saved in
# build/out/device/; it has the names of the Wi-Fi network and the keyboard.
set -eu

usage='usage: tests/device/settings-phase.sh [--only <step>,...] <user>@<address> [<.deb> ...]'
all=wifi,keyboard,sound,scale,zone,i2c
only=$all
if [ "${1-}" = --only ]; then
	only=${2:?$usage}
	shift 2
	for step in $(echo "$only" | tr , ' '); do
		case ",$all," in
		*",$step,"*) ;;
		*)
			echo "settings-phase.sh: no step $step: the steps are $all" >&2
			exit 2
			;;
		esac
	done
fi
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/settings-phase-$stamp.log
unit=mfruit-settings-phase-test
mkdir -p "$(dirname "$log")"

# Whether a step is to be done.
wanted() { case ",$only," in *",$1,"*) true ;; *) false ;; esac }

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
	if [ "$1" = "$2" ]; then say "PASS: $3"; else say "FAIL: not $3: it is ${1:-nothing}, not ${2:-nothing}"; fi
}

# changed <what it was> <what it is> <words>
changed() {
	if [ -n "$2" ] && [ "$1" != "$2" ]; then
		say "PASS: $3: $2 (it was ${1:-nothing})"
	else
		say "FAIL: not $3: it is ${2:-nothing}, as before"
	fi
}

# same <command> <what it must print> <words>: it may take a few seconds to
# be so again after the login.
same() {
	tries=5
	while [ "$("$1")" != "$2" ] && [ "$tries" -gt 0 ]; do
		tries=$((tries - 1))
		sleep 4
	done
	check "$("$1")" "$2" "$3"
}

# The Pi's answer over SSH, for up to $1 times 5 seconds.
wait_for_pi() {
	tries=$1
	until on_pi true; do
		tries=$((tries - 1))
		[ "$tries" -gt 0 ] || return 1
		sleep 5
	done
}

app_log() { on_pi "journalctl --user-unit=$unit --boot --no-pager -o short-monotonic"; }
desktop_runs() { on_pi "pgrep -u $person -x labwc" >/dev/null; }

# What each setting is, by the Pi's own tools.
network() { on_pi "nmcli -t -f ACTIVE,SSID device wifi list --rescan no | sed -n 's/^yes://p'"; }
keyboard() {
	# shellcheck disable=SC2016 # expands on the Pi
	on_pi 'for address in $(bluetoothctl devices Connected | cut -d" " -f2); do
		bluetoothctl info "$address" | grep -q "Icon: input-keyboard" && bluetoothctl info "$address" |
			sed -n "s/^[[:space:]]*Name: //p"
	done | head -n 1'
}
output() { on_pi "wpctl inspect @DEFAULT_AUDIO_SINK@ | sed -n 's/.*node\.name = \"\(.*\)\"/\1/p'"; }
# As Settings keeps it for the next login, one for each screen.
scale() { on_pi "sed -n 's/.*scale \([0-9.]*\).*/\1/p' ~/.config/mfruitos/displays.conf | paste -sd ' '" || true; }
# Not from timedatectl: systemd-timedated reads the time zone when it starts
# and gives that one until it exits, half a minute after it was last asked,
# and Settings' Date & Time page asks it.
zone() { on_pi "readlink /etc/localtime | sed 's,.*/zoneinfo/,,'"; }
i2c() { on_pi raspi-config nonint get_i2c; }

[ "$only" = "$all" ] || say "== Only these steps: $only"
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
	say "NOTE: if the shell or the session was installed, log out and in on the Pi before you go on."
	wait_for_owner "Is the desktop showing on the Pi, with you logged in?"
fi

for need in mfruitos-system:0.3 mfruitos-session:0.10 mfruitos-settings:0.9; do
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
was_network=$(network) || was_network=
was_keyboard=$(keyboard) || was_keyboard=
was_output=$(output) || was_output=
was_scale=$(scale)
was_zone=$(zone)
was_i2c=$(i2c)
boot=$(on_pi cat /proc/sys/kernel/random/boot_id)
say "INFO: Wi-Fi ${was_network:-not joined}; Bluetooth keyboard ${was_keyboard:-none}; sound to ${was_output:-nothing}"
say "INFO: scale ${was_scale:-as the screen comes}; time zone $was_zone; I2C $was_i2c (0 is on)"

on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings" || true
sleep 4
if [ "$(on_pi "systemctl --user is-active $unit")" = active ]; then
	say "PASS: Settings is open on the Pi's screen; do everything there, and leave it open"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi

if wanted wifi; then
	say "== 1. Join Wi-Fi"
	if [ -n "$was_network" ]; then
		wait_for_owner "On the Pi, in Settings: tap Wi-Fi, the (i) beside $was_network, and Forget This Network. Then join it (or \
another network) with its password. This SSH session may stop for a moment."
	else
		wait_for_owner "On the Pi, in Settings: tap Wi-Fi and join your network with its password."
	fi
	if ! wait_for_pi 24; then
		say "FAIL: the Pi does not answer over SSH: it may have another address on that network"
		exit 1
	fi
	now_network=$(network) || now_network=
	if [ -n "$now_network" ] && app_log | grep -qF "wifi: joined $now_network"; then
		say "PASS: Settings joined $now_network"
	else
		say "FAIL: Settings did not join a network (the Pi is on: ${now_network:-none})"
	fi
fi

if wanted keyboard; then
	say "== 2. Pair a Bluetooth keyboard"
	if [ -n "$was_keyboard" ]; then
		wait_for_owner "Tap Bluetooth, the (i) beside $was_keyboard, and Forget This Device."
		check "$(keyboard)" "" "$was_keyboard is forgotten"
	fi
	wait_for_owner "Put the keyboard in pairing mode, tap it under Nearby Devices, and type the code it asks for."
	now_keyboard=$(keyboard) || now_keyboard=
	if [ -n "$now_keyboard" ]; then
		say "PASS: $now_keyboard is paired and connected"
	else
		say "FAIL: no Bluetooth keyboard is connected"
	fi
	ask "Go back to the list of settings and type in its search field with that keyboard: does it write?" "the keyboard types"
fi

if wanted sound; then
	say "== 3. Change the audio output"
	wait_for_owner "Tap Sound and choose another output (plug in or connect the second one first)."
	now_output=$(output) || now_output=
	changed "$was_output" "$now_output" "sound goes somewhere else"
	ask "Play something: does the sound come from there?" "the new output plays"
fi

if wanted scale; then
	say "== 4. Change the display scale"
	wait_for_owner "Tap Display, then Scale (not Resolution), choose another one, and tap Keep. With only one to choose, choose a \
larger resolution first."
	now_scale=$(scale)
	changed "$was_scale" "$now_scale" "the scale changed"
	ask "Is everything on the screen larger or smaller now, and sharp?" "the screen shows the new scale"
fi

if wanted zone; then
	say "== 5. Change the time zone"
	wait_for_owner "Tap Date & Time, then Time Zone, and choose another city."
	now_zone=$(zone)
	changed "$was_zone" "$now_zone" "the time zone changed"
	ask "Does the clock at the top of the screen show the time there?" "the status bar follows the time zone"
fi

if wanted i2c; then
	say "== 6. Enable I2C and restart"
	if [ "$was_i2c" = 0 ]; then
		wait_for_owner "Tap Raspberry Pi and turn I2C off."
		check "$(i2c)" 1 "I2C is off"
		say "NOTE: it was on when the Pi started, so turning it on again waits for nothing: turn SPI on or off as well."
	fi
	wait_for_owner "Tap Raspberry Pi and turn I2C on. Do not restart yet."
	check "$(i2c)" 0 "I2C is on in config.txt"
fi

if app_log | tee -a "$log" | grep -qE '\.qml:[0-9]+'; then
	say "FAIL: QML warnings in the log"
else
	say "PASS: no QML warnings"
fi
on_pi sync
if wanted i2c; then
	wait_for_owner "Save what is open on the Pi. Then tap Restart Now at the bottom of the page, and Restart."
else
	say "== Restart"
	wait_for_owner "Save what is open on the Pi. Then open Control Centre from the status bar, and tap Restart."
fi
say "Waiting for the Pi to come back (up to 4 minutes)."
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
if wanted keyboard; then
	wait_for_owner "Log in on the Pi's screen, press a key on the Bluetooth keyboard, and wait a few seconds."
else
	wait_for_owner "Log in on the Pi's screen, and wait for the desktop."
fi

say "== After the restart"
if desktop_runs; then say "PASS: the desktop is back"; else say "FAIL: the desktop does not run"; fi
if wanted i2c; then
	if on_pi 'ls /dev/i2c-*' | tee -a "$log" | grep -q /dev/i2c-1; then
		say "PASS: there is an I2C bus, /dev/i2c-1"
	else
		say "FAIL: there is no /dev/i2c-1"
	fi
fi
if wanted wifi; then same network "$now_network" "Wi-Fi is on the same network"; fi
if wanted keyboard; then same keyboard "$now_keyboard" "the keyboard connected by itself"; fi
if wanted sound; then same output "$now_output" "sound goes to the same output"; fi
if wanted scale; then
	check "$(scale)" "$now_scale" "the scale is kept"
	ask "Is everything on the screen as large as just before the restart?" "the screen came back with the scale"
fi
if wanted zone; then check "$(zone)" "$now_zone" "the time zone is kept"; fi

say "== Result"
ask "Did you do all of it in Settings, with no terminal on the Pi?" "all of it was done from Settings"
on_pi sync
what="Prompt 06's phase check"
[ "$only" = "$all" ] || what="$what, only $only"
if grep -q '^FAIL: ' "$log"; then
	say "FAIL: $what. The session is in $log"
	exit 1
fi
say "PASS: $what. The session is in $log"

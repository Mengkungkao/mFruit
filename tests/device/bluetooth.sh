#!/bin/sh
# Device test for the Bluetooth page of mfruitos-settings: Bluetooth on a
# Pi's screen, with the owner at it, a real Bluetooth keyboard and, if there
# are some, Bluetooth headphones or a speaker. Over SSH, as the person logged
# in to the mFruit OS desktop on the Pi:
#
#   tests/device/bluetooth.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-theme 0.10 or
# later, mfruitos-settings 0.3 or later, and mfruitos-desktop 0.6 or later,
# or libspa-0.2-bluetooth, for the sound): sudo on the Pi asks for the
# password of that user; type it when asked.
#
# The test opens Settings at its Bluetooth page on the Pi's screen, with its
# debug messages on, and asks the owner to turn Bluetooth off and on, and to
# pair, disconnect, connect and forget a device. It checks each change with
# BlueZ (busctl, bluetoothctl) on the Pi, and reads what the app did from
# the journal. Turning Bluetooth off cuts a Bluetooth mouse or keyboard:
# have a wired one, or a touch screen.
#
# The session is saved in build/out/device/; it has the names and addresses
# of the devices paired, but no pairing codes.
set -eu

usage='usage: tests/device/bluetooth.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/bluetooth-$stamp.log
unit=mfruit-settings-bluetooth-test
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) say "PASS: $2" ;;
	*) say "FAIL: not $2" ;;
	esac
}

yes_or_no() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) return 0 ;;
	*) return 1 ;;
	esac
}

wait_for_owner() {
	printf '%s\nPress Return here when done. ' "$1"
	read -r _ </dev/tty
}

# What the app has logged since it started, with the times.
app_log() {
	# shellcheck disable=SC2029 # $unit expands here on purpose
	ssh "$host" "journalctl --user-unit=$unit -b --no-pager -o short-iso-precise" 2>/dev/null
}

expect() {
	if app_log | grep -qF "$1"; then
		say "PASS: $2"
	else
		say "FAIL: $2: the app did not log \"$1\""
	fi
}

# BlueZ's word: whether the first adapter is on, and whether a device with
# this name is paired or connected ("Paired", "Connected").
powered() {
	ssh "$host" busctl --system get-property org.bluez /org/bluez/hci0 org.bluez.Adapter1 Powered 2>/dev/null
}
# shellcheck disable=SC2029 # $1 expands here on purpose
listed() { ssh "$host" bluetoothctl devices "$1" 2>/dev/null | sed -n 's/^Device [0-9A-F:]* //p' | grep -qxF "$2"; }

# A device may take a while to connect, and the owner may be quicker than it:
# up to 30 seconds.
check() {
	waited=0
	until listed "$1" "$2"; do
		if [ $waited -ge 30 ]; then
			say "FAIL: BlueZ does not have $2 as $1 after $waited seconds"
			return
		fi
		sleep 2
		waited=$((waited + 2))
	done
	say "PASS: BlueZ has $2 as $1 (waited $waited seconds)"
}

check_not() {
	waited=0
	while listed "$1" "$2"; do
		if [ $waited -ge 10 ]; then
			say "FAIL: BlueZ still has $2 as $1 after $waited seconds"
			return
		fi
		sleep 2
		waited=$((waited + 2))
	done
	say "PASS: BlueZ no longer has $2 as $1"
}

# PipeWire's outputs and what plays to them, for the log only.
sound_state() {
	echo "-- $1" >>"$log"
	ssh "$host" 'LC_ALL=C.UTF-8 wpctl status -n; wpctl inspect @DEFAULT_AUDIO_SINK@; wpctl get-volume @DEFAULT_AUDIO_SINK@' \
		>>"$log" 2>&1 || true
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
	# run has the exit status of tee, not of apt.
	for deb in "$@"; do
		package=$(dpkg-deb -f "$deb" Package)
		wanted=$(dpkg-deb -f "$deb" Version)
		# shellcheck disable=SC2029 # $package expands here on purpose
		installed=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null) || installed=no
		if [ "$installed" != "$wanted" ]; then
			say "FAIL: $package $wanted did not install (the Pi has: $installed); apt says why above"
			exit 1
		fi
	done
	say "PASS: installed"
fi

# shellcheck disable=SC2016 # expands on the Pi
if ! version=$(ssh "$host" 'dpkg-query -W -f "\${Version}" mfruitos-settings' 2>/dev/null); then
	say "FAIL: mfruitos-settings is not installed"
	exit 1
fi
say "INFO: mfruitos-settings $version"
case $version in
0.[12] | 0.[12][!0-9]*)
	say "FAIL: mfruitos-settings $version has no Bluetooth page: install 0.3 or later"
	exit 1
	;;
esac
# shellcheck disable=SC2016 # expands on the Pi
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
if [ "$(ssh "$host" systemctl is-active bluetooth)" = active ]; then
	say "PASS: BlueZ runs"
else
	say "FAIL: BlueZ (bluetooth.service) does not run"
	exit 1
fi
start_powered=$(powered)
if [ -z "$start_powered" ]; then
	say "FAIL: BlueZ has no adapter hci0"
	exit 1
fi
say "INFO: Bluetooth is $([ "$start_powered" = "b true" ] && echo on || echo off)"
run "/usr/sbin/rfkill list bluetooth"

say "== Settings at its Bluetooth page"
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings; systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings bluetooth" 2>&1 | tee -a "$log"
sleep 4
# shellcheck disable=SC2029
if [ "$(ssh "$host" "systemctl --user is-active $unit")" = active ]; then
	say "PASS: Settings is running"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi
expect "showing bluetooth" "Settings opens at the Bluetooth page"

say "== Bluetooth off and on"
if [ "$start_powered" = "b true" ]; then
	wait_for_owner "On the Pi: tap the Bluetooth switch to turn Bluetooth off."
	expect "bluetooth: turning off" "the switch turns Bluetooth off"
	if [ "$(powered)" = "b false" ]; then say "PASS: BlueZ has Bluetooth off"; else say "FAIL: Bluetooth is not off"; fi
	ask "Did the devices go from the page?" "the page shows Bluetooth off"
fi
wait_for_owner "On the Pi: tap the Bluetooth switch to turn Bluetooth on."
expect "bluetooth: turning on" "the switch turns Bluetooth on"
if [ "$(powered)" = "b true" ]; then say "PASS: BlueZ has Bluetooth on"; else say "FAIL: Bluetooth is not on"; fi
expect "searching" "the page looks for devices"

say "== Pairing a keyboard"
if yes_or_no "Is there a Bluetooth keyboard to pair (it is forgotten again at the end)?"; then
	wait_for_owner "Put the keyboard in pairing mode and wait until it is under Nearby Devices."
	printf 'Its name, exactly as Settings shows it: '
	read -r keyboard </dev/tty
	wait_for_owner "On the Pi: tap $keyboard. If a code shows, type it on the keyboard, then Return there."
	expect "bluetooth: paired /org/bluez/" "Settings paired a device"
	check Paired "$keyboard"
	check Connected "$keyboard"
	if yes_or_no "Did it ask for or show a code?"; then
		ask "Was the code right, and did its sheet close by itself?" "the pairing code works"
	else
		say "INFO: this keyboard needed no code"
	fi
	ask "Is $keyboard under My Devices, as Connected?" "the page shows the keyboard connected"
	ask "Press Ctrl+F on the keyboard and type: do the letters show in Settings' search field?" "the keyboard types"
	wait_for_owner "Go back to the Bluetooth page. Tap the (i) beside $keyboard, then Disconnect, then Done."
	check_not Connected "$keyboard"
	check Paired "$keyboard"
	wait_for_owner "Tap $keyboard to connect it again (press one of its keys if it sleeps)."
	check Connected "$keyboard"
	wait_for_owner "Switch the keyboard off, wait until the page shows it as Not Connected, switch it on and press \
a key. Do not tap it on the page."
	check Connected "$keyboard"
	wait_for_owner "Tap the (i) beside $keyboard, then Forget This Device, then Forget."
	check_not Paired "$keyboard"
	ask "Did $keyboard go from My Devices?" "the page forgets the keyboard"
else
	say "SKIP: no Bluetooth keyboard"
fi

say "== Sound over Bluetooth"
# shellcheck disable=SC2016 # expands on the Pi
if ! ssh "$host" 'dpkg-query -W -f "\${Version}" libspa-0.2-bluetooth' >/dev/null 2>&1; then
	say "SKIP: libspa-0.2-bluetooth is not installed (mfruitos-desktop 0.6 brings it)"
elif yes_or_no "Are there Bluetooth headphones or a speaker to pair?"; then
	wait_for_owner "Put them in pairing mode and tap them under Nearby Devices."
	printf 'Their name, exactly as Settings shows it: '
	read -r sound </dev/tty
	check Paired "$sound"
	check Connected "$sound"
	if ssh "$host" wpctl status -n 2>/dev/null | grep -q bluez_output; then
		say "PASS: PipeWire has them as an output"
		if ssh "$host" wpctl inspect @DEFAULT_AUDIO_SINK@ 2>/dev/null | grep -q 'node.name = "bluez_output'; then
			say "PASS: they are the output that sound goes to"
		else
			say "FAIL: sound goes to another output (the log has which)"
		fi
		sound_state "outputs"
		if yes_or_no "Play a short test sound on them now (a voice says \"front center\")?"; then
			ssh "$host" pw-play /usr/share/sounds/alsa/Front_Center.wav 2>&1 | tee -a "$log"
			ask "Did you hear it on $sound?" "a test sound plays over Bluetooth"
		else
			say "SKIP: no test sound"
		fi
	else
		say "FAIL: PipeWire does not have them as an output (after installing the plugin, log out and in once)"
	fi
	wait_for_owner "On the Pi, play something with sound (a video in Chromium), and leave it playing."
	sound_state "while it plays"
	ask "Does it sound on $sound?" "sound plays over Bluetooth"
else
	say "SKIP: no Bluetooth headphones or speaker"
fi

say "== The app's log"
app_log >>"$log"
say "INFO: $(app_log | wc -l) lines, saved with the session"
echo "== BlueZ's log" >>"$log"
ssh "$host" journalctl -u bluetooth -b -n 100 --no-pager -o short-iso-precise >>"$log" 2>&1 || true
# shellcheck disable=SC2029
ssh "$host" "systemctl --user stop $unit" 2>/dev/null || true
if app_log | grep -E '\.qml:[0-9]+' | tee -a "$log" | grep -q .; then
	say "FAIL: QML warnings in the app's log"
else
	say "PASS: no QML warnings"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

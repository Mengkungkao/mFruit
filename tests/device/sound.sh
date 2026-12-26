#!/bin/sh
# Device test for the Sound page of mfruitos-settings: the sound on a Pi,
# with the owner at its screen, something to hear it on (headphones in the
# jack, a screen with speakers on HDMI) and, if there is one, a Bluetooth
# speaker that is paired already. Over SSH, as the person logged in to the
# mFruit OS desktop on the Pi:
#
#   tests/device/sound.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-settings 0.5 or
# later): sudo on the Pi asks for the password of that user; type it when
# asked.
#
# The test opens Settings at its Sound page on the Pi's screen, with its
# debug messages on, and asks the owner to choose each output, to move the
# volume and to mute. It checks each change with the sound server (wpctl) on
# the Pi, plays a short voice on each output, and reads what the app did from
# the journal.
#
# The session is saved in build/out/device/; it has the names of the sound
# devices.
set -eu

usage='usage: tests/device/sound.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/sound-$stamp.log
unit=mfruit-settings-sound-test
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

yes_or_no() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) return 0 ;;
	*) return 1 ;;
	esac
}

ask() { if yes_or_no "$1"; then say "PASS: $2"; else say "FAIL: not $2"; fi; }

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

# The sound server's word: the output in use, and its volume ("Volume: 0.40",
# with "[MUTED]").
output() { ssh "$host" wpctl inspect @DEFAULT_AUDIO_SINK@ 2>/dev/null | sed -n 's/.*node\.name = "\(.*\)"/\1/p'; }
volume() { ssh "$host" wpctl get-volume @DEFAULT_AUDIO_SINK@ 2>/dev/null; }
# What the app says is in use: "Headphones 40% (3)".
shown() { app_log | sed -n 's/.*sound: output \(.*\), input .*/\1/p' | tail -n 1; }

sound_state() {
	echo "-- $1" >>"$log"
	ssh "$host" 'LC_ALL=C.UTF-8 wpctl status; wpctl status -n; wpctl inspect @DEFAULT_AUDIO_SINK@' >>"$log" 2>&1 || true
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
0.[1-4] | 0.[1-4][!0-9]*)
	say "FAIL: mfruitos-settings $version has no Sound page: install 0.5 or later"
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
sound_state "at the start"

say "== Settings at its Sound page"
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings; systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings sound" 2>&1 | tee -a "$log"
sleep 4
# shellcheck disable=SC2029
if [ "$(ssh "$host" "systemctl --user is-active $unit")" = active ]; then
	say "PASS: Settings is running"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi
expect "showing sound" "Settings opens at the Sound page"
say "INFO: in use: $(shown)"
ask "Do the names under Output say what they are (the screen, Headphones, a speaker)?" "the outputs have clear names"

say "== Choosing an output"
while yes_or_no "Is there an output to try (another one)? It should have speakers or headphones on it."; do
	before=$(output)
	wait_for_owner "On the Pi: tap that output."
	after=$(output)
	say "INFO: in use: $(shown), $after"
	if [ "$before" = "$after" ]; then
		if yes_or_no "Was it the one with the checkmark already?"; then
			say "SKIP: it was in use already"
		else
			say "FAIL: the sound server still uses $before"
		fi
	else
		say "PASS: the sound server uses the output chosen"
	fi
	sound_state "with that output"
	echo "A voice says \"front center\" on it now."
	ssh "$host" pw-play /usr/share/sounds/alsa/Front_Center.wav 2>&1 | tee -a "$log"
	ask "Did you hear it there?" "sound plays on $(shown)"
done

say "== The volume"
wait_for_owner "On the Pi: move the volume to about a quarter."
say "INFO: $(volume); Settings shows $(shown)"
case $(volume) in
*0.[12]* | *0.3*) say "PASS: the sound server has the volume at about a quarter" ;;
*) say "FAIL: the volume is not about a quarter" ;;
esac
wait_for_owner "On the Pi: turn Mute on."
case $(volume) in
*MUTED*) say "PASS: the sound server has the output muted" ;;
*) say "FAIL: the output is not muted" ;;
esac
wait_for_owner "On the Pi: move the volume to about a half."
case $(volume) in
*MUTED*) say "FAIL: moving the volume did not bring the sound back" ;;
*) say "PASS: moving the volume brings the sound back: $(volume)" ;;
esac
ask "Open Control Centre: does its volume show the same?" "Control Centre shows the same volume"

say "== The app's log"
app_log >>"$log"
say "INFO: $(app_log | wc -l) lines, saved with the session"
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

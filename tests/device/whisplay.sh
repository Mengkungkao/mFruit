#!/bin/sh
# Device test for the Whisplay HAT Plus: its driver and PiSugar's own demo, on
# a Pi that has the HAT on. Over SSH, as the person logged in to the mFruit OS
# desktop on the Pi:
#
#   tests/device/whisplay.sh <user>@<address> [<.deb>...]
#
# The .deb files, if given, are installed first and the Pi is restarted: sudo
# on the Pi asks for the password of that user; type it when asked. Log in to
# the desktop again after the restart. Put the HAT on while the Pi is off.
#
# The names it looks for are in hardware/profiles/whisplay-hat-plus/hat.conf.
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/whisplay.sh <user>@<address> [<.deb>...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
profile=$top/hardware/profiles/whisplay-hat-plus/hat.conf
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/whisplay-$stamp.log
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) say "PASS: the owner says yes: $1" ;;
	*) say "FAIL: the owner says no: $1" ;;
	esac
}

pi() { ssh -o IPQoS=none -o ConnectTimeout=10 "$host" "$@"; }

# check <what> <command on the Pi>
check() {
	if out=$(pi "$2" 2>&1); then
		say "PASS: $1${out:+: $out}"
	else
		say "FAIL: $1${out:+: $out}"
	fi
}

# The value of $2 in section $1 of the profile.
fact() {
	sed -n "/^\[$1\]/,/^\[/s/^$2=//p" "$profile"
}

if [ $# -gt 0 ]; then
	say "== Installing $*"
	pi 'mkdir -p whisplay-test'
	scp -q -o IPQoS=none "$@" "$host:whisplay-test/"
	names=
	for deb in "$@"; do names="$names ./whisplay-test/$(basename "$deb")"; done
	ssh -t -o IPQoS=none "$host" "sudo apt-get install -y $names && sync && sudo systemctl reboot" 2>&1 | tee -a "$log" || :
	say "The Pi restarts."
	sleep 20
	tries=0
	until pi true 2>/dev/null; do
		tries=$((tries + 1))
		if [ "$tries" -ge 30 ]; then
			say "FAIL: the Pi does not answer after the restart"
			exit 1
		fi
		sleep 5
	done
fi

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
pi 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r
	dpkg-query -W "mfruitos-whisplay*" mfruitos-boot-config mfruitos-session' | tee -a "$log"

say "== The HAT"
output=$(fact Display Output)
size=$(fact Display Width)x$(fact Display Height)
backlight=$(fact Display Backlight)
touch=$(fact Touch Name)
card=$(fact Sound Card)
check "the EEPROM says it is the $(fact Hat Product)" \
	"tr -d '\\0' </proc/device-tree/hat/product | grep -Fx '$(fact Hat Product)'"
if ! pi 'test -e /proc/device-tree/hat/product'; then
	say "The Pi sees no HAT, so the rest would test nothing. Shut it down, take the power off,"
	say "press the HAT onto all 40 pins, start the Pi and run this again without the .deb files."
	exit 1
fi
check "config.txt has no second overlay line" \
	"! grep -n '^[[:space:]]*dtoverlay=whisplay-plus' /boot/firmware/config.txt"
# sbin: it is not in the path of a command over SSH.
check "the modules for this kernel" "/usr/sbin/modinfo -F filename st7701p_pisugar snd-soc-whisplay-soundcard"
check "the screen is $size" "cat /sys/class/drm/card*-$output/modes | grep -Fx '$size'"
check "the brightness can be set" "cat /sys/class/backlight/$backlight/max_brightness"
check "the touch controller" "grep -F 'Name=\"$touch\"' /proc/bus/input/devices"
check "the sound card" "aplay -l | grep -F '$card'"
check "the sound card in PipeWire" "pactl list cards | grep -i -m 1 whisplay"
check "the button" "grep -F 'Name=\"whisplay-button\"' /proc/bus/input/devices"
check "the light" "ls -d /sys/class/leds/whisplay:red /sys/class/leds/whisplay:green /sys/class/leds/whisplay:blue"
check "mfruitos-light runs" "systemctl is-active mfruitos-light"
check "it has no warning of its own in the log" "! journalctl -b -u mfruitos-light -p warning --no-pager -q | grep ."
pi 'journalctl -k -b --no-pager | grep -iE "st7701|goodix|whisplay|es8389|unknown dtparam" | tail -n 30' | tee -a "$log" || :

say "== PiSugar's demo"
echo "On the HAT's own screen: open Whisplay Hat+ Demo from the home screen."
ask "Does the demo fill the HAT's screen, upright and with the right colours?"
ask "Do the touch points follow your finger in all four corners?"
ask "Do you hear the tone?"
ask "Does the microphone's level move when you speak while it records?"
ask "Do the motion sensor's and the compass's numbers change when you turn it?"
ask "Does Quit bring the desktop back?"

say "== The button"
echo "At the desktop, with nothing playing. The button is the HAT's own, on its side."
ask "Press it: does the screen go dark? Press again: is the lock screen there?"
ask "Log in again, and hold it for 3 seconds: does the screen dim, with only Log Out, Restart and Shut Down?"
ask "Press it once more: is the desktop back, and not locked?"
ask "Hold it again and tap beside the three buttons: is the desktop back?"
ask "Hold it again and tap Shut Down: does it ask first, and does Cancel bring the desktop back?"
ask "At the lock screen, hold it for 3 seconds: does nothing open?"

say "== The light"
ask "Is the light off now?"
ask "Open Settings, Sound, and speak to the microphone's meter, or record: is it orange, and off afterwards?"
ask "Copy a large file to a USB drive: is it steady blue, and off a few seconds after?"
ask "With a camera connected, open it in an app: is it green? (Without a camera, answer y and say so in the notes.)"
echo "For the next one, type five wrong passwords at the lock screen. Then log in."
ask "Does it blink red, is there a notification that says why, and does it stop when you close that?"

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

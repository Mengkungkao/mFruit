#!/bin/sh
# Device test for mfruitos-hardware: the board, and a real USB serial device
# such as an ESP32, on a Pi. Over SSH, as the person logged in to the mFruit OS
# desktop on the Pi's screen:
#
#   tests/device/hardware.sh <user>@<address> [<.deb>]
#
# The .deb, if given, is installed first: sudo on the Pi asks for the password
# of that user; type it when asked. Otherwise mfruitos-hardware must be
# installed already.
#
# It compares the pins with GPIO Zero's, then asks you to plug the device in
# and to say whether the notification names the port that udev gave it.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/hardware.sh <user>@<address> [<.deb>]'
host=${1:?$usage}
deb=${2:-}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/hardware-$stamp.log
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

pause() {
	printf '%s, then press Enter. ' "$1"
	read -r _ </dev/tty
}

# The USB serial ports, one a line: as the service has them, as udev does.
service_ports() {
	ssh "$host" 'busctl --user --json=short get-property org.mfruitos.Hardware1 /org/mfruitos/Hardware1 \
		org.mfruitos.Hardware1.Serial Devices' |
		python3 -c 'import json, sys
for device in json.load(sys.stdin)["data"]: print(device["port"]["data"])'
}
udev_ports() {
	# shellcheck disable=SC2016 # expands on the Pi
	ssh "$host" 'for link in /dev/serial/by-path/*; do [ -e "$link" ] && readlink -f "$link"; done | sort -u'
}

compare() {
	ours=$(service_ports)
	theirs=$(udev_ports)
	if [ "$ours" = "$theirs" ]; then
		say "PASS: $1: the service and udev have the same ports: ${ours:-none}"
	else
		say "FAIL: $1: the service has '$ours', udev '$theirs'"
	fi
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
ssh "$host" 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r' |
	tee -a "$log"

if [ -n "$deb" ]; then
	say "== Installing $deb"
	scp -q "$deb" "$host:$(basename "$deb")"
	ssh -t "$host" "sudo apt-get install -y ./$(basename "$deb")" 2>&1 | tee -a "$log"
	# As the next login would.
	ssh "$host" 'systemctl --user daemon-reload; systemctl --user restart mfruitos-hardware.service'
fi

if ssh "$host" 'systemctl --user is-active --quiet mfruitos-hardware.service'; then
	say "PASS: mfruitos-hardware runs in the session"
else
	say "FAIL: mfruitos-hardware does not run: log out and in on the Pi's screen and run this again"
	exit 1
fi

say "== The board"
# shellcheck disable=SC2016 # expands on the Pi
ssh "$host" 'python3 -W ignore -' <<'EOF' | tee -a "$log"
import json
import subprocess


def busctl(*arguments):
    out = subprocess.run(["busctl", "--user", "--json=short", *arguments], capture_output=True, text=True, check=True)
    return json.loads(out.stdout)["data"]


board = ("org.mfruitos.Hardware1", "/org/mfruitos/Hardware1", "org.mfruitos.Hardware1.Board")
model = open("/proc/device-tree/model").read().strip("\0")
print("PASS" if busctl("get-property", *board, "Model") == model else "FAIL", "the model is", model, sep=": ")
from gpiozero import pi_info
theirs = {number: pin.name for number, pin in pi_info().headers["J8"].pins.items()}
ours = {pin["pin"]["data"]: pin["name"]["data"] for pin in busctl("call", *board, "GetHeader")[0]}
print("PASS" if ours == theirs else "FAIL", f"{len(ours)} pins, named as GPIO Zero names them", sep=": ")
interfaces = busctl("call", *board, "GetInterfaces")[0]
print("The interfaces:", {name: one["on"]["data"] for name, one in interfaces.items()})
EOF
if ssh "$host" 'id -nG' | tr ' ' '\n' | grep -qx dialout; then
	say "PASS: $host is in the group dialout"
else
	say "FAIL: $host is not in the group dialout, which may use serial ports"
fi

say "== The device"
pause "Unplug the ESP32 (or Arduino) if it is plugged in, and wait five seconds"
compare "unplugged"
before=$(service_ports)
pause "Plug it in and watch the Pi's screen"
compare "plugged in"
if [ "$(service_ports)" = "$before" ]; then
	say "FAIL: no new port"
fi
ask "Did a notification name the port $(service_ports | tr '\n' ' ')?"

# shellcheck disable=SC2016 # expands on the Pi
ssh "$host" 'journalctl --user-unit=mfruitos-hardware.service -b --no-pager -o short-monotonic | tail -n 20' |
	tee -a "$log"

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

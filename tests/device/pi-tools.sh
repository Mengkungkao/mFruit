#!/bin/sh
# Device test for the Raspberry Pi tools on mFruit OS and platform/pi/raspi.py,
# on a Pi converted with tests/device/convert-pi.sh, over SSH:
#
#   tests/device/pi-tools.sh <user>@<address> <profile> [vnc]
#
# <profile> is a folder under hardware/profiles/, such as raspberry-pi-4.
# Add "vnc" to also turn VNC off and on, which needs a desktop.
#
#  1. tests/conversion/check.sh --device: raspi-config, rpi-eeprom, vcgencmd
#     and rpicam-apps run, and their updates come from the Raspberry Pi archive.
#  2. tests/conversion/raspi-tools.sh: raspi.py turns each setting to another
#     value and back through raspi-config.
#  3. I2C, SPI, the serial port and camera detection on, restart, and check
#     they work: the device nodes the profile lists, the firmware's setting,
#     and Bluetooth still there.
#  4. Put them back as they were, restart, and check raspi.py reads them so.
#
# The Pi restarts twice. sudo on the Pi asks for the password of that user:
# type it when asked. The session is saved in build/out/device/.

# The commands in single quotes run on the Pi, and expand $ there.
# shellcheck disable=SC2016
set -eu

usage='usage: tests/device/pi-tools.sh <user>@<address> <profile> [vnc]'
host=${1:?$usage}
profile=${2:?$usage}
vnc=${3:-}
top=$(cd "$(dirname "$0")/../.." && pwd)
interfaces=$top/hardware/profiles/$profile/interfaces.env
if [ ! -f "$interfaces" ]; then
	echo "pi-tools.sh: $interfaces does not exist" >&2
	exit 2
fi
log=$top/build/out/device/pi-tools-$(date +%Y%m%d-%H%M%S).log
mkdir -p "$(dirname "$log")"
dir=mfruitos-pi-tools

run() {
	echo "\$ $*" | tee -a "$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

wait_for_ssh() {
	for _ in $(seq 1 60); do
		if ssh -o ConnectTimeout=5 -o BatchMode=yes "$host" true 2>/dev/null; then
			return 0
		fi
		sleep 5
	done
	echo "pi-tools.sh: $host did not come back after 5 minutes" >&2
	exit 1
}

restart() {
	run 'sudo reboot' || true
	sleep 20
	wait_for_ssh
}

# $dir is a fixed name, the same on both sides.
# shellcheck disable=SC2029
ssh "$host" "rm -rf $dir && mkdir $dir"
scp -q "$top/platform/pi/raspi.py" "$top/tests/conversion/check.sh" \
	"$top/tests/conversion/raspi-tools.sh" "$top/tests/device/pi-interfaces.sh" \
	"$interfaces" "$host:$dir/"

echo "== The Pi" | tee -a "$log"
run 'cat /proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

echo "== 1. The Raspberry Pi tools" | tee -a "$log"
run "sudo sh $dir/check.sh --device"

echo "== 2. raspi.py through raspi-config" | tee -a "$log"
run "sudo sh $dir/raspi-tools.sh $dir/raspi.py i2c spi serial camera ssh wifi-country hostname boot $vnc"

echo "== 3. I2C, SPI, the serial port and the camera on" | tee -a "$log"
run "sh $dir/pi-interfaces.sh save $dir && sudo sh $dir/pi-interfaces.sh on $dir"
restart
run "sudo sh $dir/pi-interfaces.sh check $dir"

echo "== 4. Back as they were" | tee -a "$log"
run "sudo sh $dir/pi-interfaces.sh restore $dir"
restart
run "sh $dir/pi-interfaces.sh compare $dir"

echo "Saved the session in $log"
if grep -q '^FAIL:' "$log"; then
	echo "pi-tools.sh: some checks failed: see FAIL lines above" >&2
	exit 1
fi
echo "pi-tools.sh: all checks passed"

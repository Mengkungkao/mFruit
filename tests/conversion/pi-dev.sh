#!/bin/sh
# mfruitos-pi-dev on mFruit OS: install it with apt as a user would, check
# that every package it brings is there and where it came from, run the
# examples against stand-ins for the hardware with run-examples.py, then
# remove it. The conversion test runs it in its container, as root, after
# the conversion:
#
#   sh pi-dev.sh <folder with run-examples.py>
set -eu

here=${1:?usage: pi-dev.sh <folder with run-examples.py>}
examples=/usr/share/doc/mfruitos/examples
status=0

pass() { echo "PASS: $*"; }
fail() {
	echo "FAIL: $*"
	status=1
}

installed() {
	[ "$(dpkg-query -W -f '${db:Status-Status}' "$1" 2>/dev/null)" = installed ]
}

# The installed version of $1 is one that archive.raspberrypi.com has.
from_raspberry_pi() {
	version=$(dpkg-query -W -f '${Version}' "$1")
	apt-cache madison "$1" | awk -F'|' -v v="$version" '
		{ gsub(/ /, "", $2) }
		$2 == v && $3 ~ /archive\.raspberrypi\.com/ { found = 1 }
		END { exit !found }'
}

echo "== Install mfruitos-pi-dev with apt"
if ! apt-get install -y -q mfruitos-pi-dev >/tmp/pi-dev-install.log 2>&1; then
	cat /tmp/pi-dev-install.log
	echo "FAIL: apt-get install mfruitos-pi-dev"
	exit 1
fi
pass "apt-get install mfruitos-pi-dev set up $(grep -c '^Setting up ' /tmp/pi-dev-install.log) packages"

for package in python3 python3-venv python3-gpiozero python3-lgpio python3-picamera2 \
	libcamera-tools i2c-tools git thonny python3-smbus2 python3-bme280 rpicam-apps-core; do
	if installed "$package"; then
		pass "$package is installed"
	else
		fail "$package is not installed"
	fi
done

echo "== The camera and GPIO libraries come from the Raspberry Pi archive"
libcamera=$(dpkg-query -W -f '${Depends}' python3-libcamera | grep -o 'libcamera0\.[0-9]*' | head -n 1)
for package in python3-picamera2 python3-libcamera "$libcamera" libcamera-ipa libcamera-tools \
	python3-gpiozero python3-lgpio rpicam-apps-core; do
	if from_raspberry_pi "$package"; then
		pass "$package $(dpkg-query -W -f '${Version}' "$package") is from archive.raspberrypi.com"
	else
		fail "$package $(dpkg-query -W -f '${Version}' "$package") is not from archive.raspberrypi.com"
	fi
done

echo "== Python imports them from the packages, not from pip"
for module in picamera2 libcamera gpiozero lgpio smbus2 bme280; do
	file=$(python3 -c "import $module; print($module.__file__)" 2>&1) || {
		fail "python3 cannot import $module: $file"
		continue
	}
	if owner=$(dpkg -S "$file" 2>/dev/null); then
		pass "$module is $file, from ${owner%%:*}"
	else
		fail "$module is $file, which no package installed"
	fi
done

echo "== The tools run"
# Raspberry Pi's libcamera-tools has qcam, libcamerify and
# libcamera-bug-report, not libcamera's cam. qcam and Thonny need a desktop,
# so for them only the command is checked.
for command in 'i2cdetect -V' 'libcamerify -h' 'rpicam-still --version' 'git --version' \
	'python3 -c "import thonny"' 'python3 -m venv /tmp/pi-dev-venv'; do
	if out=$(sh -c "$command" 2>&1); then
		pass "$command: $(echo "$out" | tail -n 1)"
	else
		fail "$command: $out"
	fi
done
for command in qcam libcamera-bug-report thonny; do
	if command -v "$command" >/dev/null; then
		pass "$command is $(command -v "$command")"
	else
		fail "no $command command"
	fi
done

echo "== The examples"
for file in README.md blink_led.py button.py i2c_sensor_bme280.py camera_snapshot.py; do
	if [ -f "$examples/$file" ]; then
		pass "$examples/$file"
	else
		fail "$examples/$file is missing"
	fi
done
user=$(id -nu 1000)
if runuser -u "$user" -- python3 "$here/run-examples.py" "$examples"; then
	pass "the examples run, unchanged, as $user"
else
	fail "an example failed: see the FAIL lines above"
fi

echo "== Removing mfruitos-pi-dev"
apt-get remove -y -q mfruitos-pi-dev >/dev/null
if [ -e "$examples" ]; then
	fail "$examples is still there"
else
	pass "the examples are gone"
fi
if installed python3-gpiozero && installed python3-picamera2; then
	pass "GPIO Zero and Picamera2 stay installed"
else
	fail "removing mfruitos-pi-dev removed GPIO Zero or Picamera2"
fi

exit $status

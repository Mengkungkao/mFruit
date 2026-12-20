#!/bin/sh
# Device test for mfruitos-pi-dev: run its four examples, unchanged, on a Pi
# with real parts, over SSH. Run it from a computer next to the Pi: it asks
# you to watch the LED and to press the button.
#
#   tests/device/pi-dev.sh <user>@<address> <profile> [<.deb>...]
#
# <profile> is a folder under hardware/profiles/, such as raspberry-pi-4.
# The .deb files, if given, are installed first: mfruitos-pi-dev, and
# mfruitos-venv, which it depends on, until the archive has it. Otherwise
# mfruitos-pi-dev must be installed already. sudo on the Pi asks for the
# password of that user: type it when asked.
#
# Wire the parts with the Pi switched off, as the examples' README says:
#   - an LED and a 330 ohm resistor from GPIO17 (pin 11) to ground (pin 9)
#   - a push button from GPIO2 (pin 3) to ground (pin 14)
#   - a BME280 board: Vin to 3.3V (pin 17), Gnd to pin 6, SDA to GPIO2
#     (pin 3), SCL to GPIO3 (pin 5)
#   - a Raspberry Pi camera in the camera connector
# Take off any HAT that uses GPIO17, GPIO2 or GPIO3: blink_led.py drives
# GPIO17 as an output.
#
#  1. The package, the user's groups, and I2C on (if it is off, it is turned
#     on and the Pi restarts).
#  2. The examples are copied to ~/mfruitos-examples, as the README says.
#  3. i2c_sensor_bme280.py: three readings in the sensor's range.
#  4. blink_led.py: you say whether the LED blinked.
#  5. camera_snapshot.py: demo.jpg is a JPEG picture. It is copied to
#     build/out/device/ for you to look at.
#  6. button.py, last: it takes GPIO2 from I2C. You press the button.
#  7. Whether I2C still answers, then a restart, and I2C answers again.
#
# The session is saved in build/out/device/.

# The commands in single quotes run on the Pi, and expand $ there.
# shellcheck disable=SC2016
set -eu

usage='usage: tests/device/pi-dev.sh <user>@<address> <profile> [<.deb>...]'
host=${1:?$usage}
profile=${2:?$usage}
shift 2
top=$(cd "$(dirname "$0")/../.." && pwd)
interfaces=$top/hardware/profiles/$profile/interfaces.env
if [ ! -f "$interfaces" ]; then
	echo "pi-dev.sh: $interfaces does not exist" >&2
	exit 2
fi
# shellcheck source=hardware/profiles/raspberry-pi-4/interfaces.env
. "$interfaces"
bus=${i2c_node#/dev/i2c-}
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/pi-dev-$stamp.log
mkdir -p "$(dirname "$log")"
dir=mfruitos-examples

say() { echo "$*" | tee -a "$log"; }
pass() { say "PASS: $*"; }
fail() { say "FAIL: $*"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

# Output only, for checks: no terminal, so no carriage returns.
out() {
	echo "\$ $*" >>"$log"
	# Callers expand $dir and $example here on purpose: fixed names, the
	# same on both sides.
	# shellcheck disable=SC2029
	ssh "$host" "$@" 2>&1 | tee -a "$log"
}

ask() {
	printf '%s [y/n] ' "$1"
	read -r answer </dev/tty
	echo "$1 [y/n] $answer" >>"$log"
	[ "$answer" = y ]
}

wait_for_ssh() {
	for _ in $(seq 1 60); do
		if ssh -o ConnectTimeout=5 -o BatchMode=yes "$host" true 2>/dev/null; then
			return 0
		fi
		sleep 5
	done
	echo "pi-dev.sh: $host did not come back after 5 minutes" >&2
	exit 1
}

restart() {
	run 'sudo reboot' || true
	sleep 20
	wait_for_ssh
}

# The addresses that answer on the header's I2C bus, from i2cdetect's table.
i2c_addresses() {
	# $bus comes from the profile; the rest runs on the Pi.
	# shellcheck disable=SC2029
	ssh "$host" "i2cdetect -y $bus" | awk 'NR > 1 { for (i = 2; i <= NF; i++) if ($i ~ /^[0-9a-f][0-9a-f]$/) print $i }'
}

if [ "$bus" != 1 ]; then
	echo "pi-dev.sh: the profile's I2C bus is $i2c_node; the tutorials' code uses bus 1" >&2
	exit 2
fi

say "== The Pi"
run 'cat /proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

say "== 1. The package, the groups and I2C"
if [ "$#" -gt 0 ]; then
	names=
	for deb in "$@"; do
		scp -q "$deb" "$host:$(basename "$deb")"
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
fi
if out 'dpkg-query -W -f "\${Version}\n" mfruitos-pi-dev'; then
	pass "mfruitos-pi-dev is installed"
else
	fail "mfruitos-pi-dev is not installed"
	exit 1
fi
for group in gpio i2c video; do
	if out 'id -nG' | tr ' ' '\n' | grep -qx "$group"; then
		pass "the user is in the group $group"
	else
		fail "the user is not in the group $group"
	fi
done
if [ "$(out 'raspi-config nonint get_i2c' | tr -d '\r')" != 0 ]; then
	say "I2C is off: turning it on with raspi-config, then restarting the Pi"
	run 'sudo raspi-config nonint do_i2c 0'
	restart
fi
if [ "$(out 'raspi-config nonint get_i2c' | tr -d '\r')" = 0 ]; then
	pass "I2C is on"
else
	fail "I2C is still off"
fi

say "== 2. Copy the examples, as the README says"
out "rm -rf $dir && cp -r /usr/share/doc/mfruitos/examples ~/$dir && ls ~/$dir"

say "== 3. i2c_sensor_bme280.py"
addresses=$(i2c_addresses | tr '\n' ' ')
say "Answering on I2C bus $bus: $addresses"
example=i2c_sensor_bme280.py
case " $addresses " in
	*" 77 "*) ;;
	*" 76 "*)
		say "The BME280 is at 0x76: changing the address line to 0x76, as the tutorial says"
		out "sed -i 's/^address = 0x77/address = 0x76/' $dir/$example"
		;;
	*) fail "no BME280 at 0x76 or 0x77" ;;
esac
# With a terminal, Python prints each line as it goes; without one, timeout
# would stop it before it prints anything.
readings=$(run "cd $dir && timeout 6 python3 $example" | tr -d '\r' || true)
if echo "$readings" | awk '
	NF == 3 && $1 >= 0 && $1 <= 100 && $2 >= 300 && $2 <= 1100 && $3 >= -40 && $3 <= 85 { n++ }
	END { exit !(n >= 3) }'; then
	pass "$example printed three readings in the BME280's range"
else
	fail "$example did not print three readings in the BME280's range"
fi

say "== 4. blink_led.py"
say "Watch the LED on GPIO17: it should blink on and off, a second each, for 6 seconds."
run "cd $dir && timeout 6 python3 blink_led.py" || true
if ask "Did the LED blink 3 times?"; then
	pass "blink_led.py blinked the LED"
else
	fail "blink_led.py did not blink the LED"
fi

say "== 5. camera_snapshot.py"
if out 'rpicam-hello --list-cameras' | grep -q '^0 : '; then
	pass "rpicam-hello lists a camera"
else
	fail "rpicam-hello lists no camera"
fi
out "cd $dir && rm -f demo.jpg && python3 camera_snapshot.py | tail -n 3"
picture=$(out "cd $dir && python3 -c 'from PIL import Image; i = Image.open(\"demo.jpg\"); print(i.format, *i.size)'" || true)
if echo "$picture" | grep -Eq '^JPEG [0-9]{3,} [0-9]{3,}'; then
	pass "camera_snapshot.py saved demo.jpg: $picture"
	scp -q "$host:$dir/demo.jpg" "$top/build/out/device/pi-dev-$stamp-demo.jpg"
	say "Look at the picture: build/out/device/pi-dev-$stamp-demo.jpg"
else
	fail "camera_snapshot.py saved no JPEG: $picture"
fi

say "== 6. button.py"
say "In the next 12 seconds, press the button on GPIO2, hold it for 2 seconds and let go, twice."
presses=$(run "cd $dir && timeout 12 python3 button.py" || true)
if echo "$presses" | grep -q Pressed && echo "$presses" | grep -q Released; then
	pass "button.py printed Pressed and Released"
else
	fail "button.py did not print both Pressed and Released"
fi

say "== 7. I2C after button.py, and after a restart"
addresses=$(i2c_addresses | tr '\n' ' ')
case " $addresses " in
	*" 76 "* | *" 77 "*) say "After button.py the BME280 still answers on I2C: $addresses" ;;
	*) say "After button.py the BME280 no longer answers on I2C, as the README says: $addresses" ;;
esac
restart
addresses=$(i2c_addresses | tr '\n' ' ')
case " $addresses " in
	*" 76 "* | *" 77 "*) pass "after the restart the BME280 answers again: $addresses" ;;
	*) fail "after the restart the BME280 does not answer: $addresses" ;;
esac

say "Saved the session in $log"
if grep -q '^FAIL:' "$log"; then
	echo "pi-dev.sh: some checks failed: see FAIL lines above" >&2
	exit 1
fi
echo "pi-dev.sh: all checks passed"

#!/bin/sh
# Device test for mfruitos-gpio: GPIO & Sensors with a real LED and a real I2C
# sensor on a Pi, with the owner there. Over SSH, as the person logged in to the
# mFruit OS desktop on the Pi's screen:
#
#   tests/device/gpio.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-gpio): sudo on the Pi
# asks for the password of that user; type it when asked. Thonny must be
# installed.
#
# It needs an LED, a resistor of about 330 ohms, a sensor (BME280, BMP280,
# SHT31, AHT20, BH1750 or MPU6050) and jumper wires. It says where each goes. It asks
# what you see, and reads from the journal and from the kernel what happened.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/gpio.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/gpio-$stamp.log
unit=mfruit-gpio-test
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

# What a command on the Pi prints.
on_pi() {
	# shellcheck disable=SC2029 # expands here on purpose
	ssh -o ConnectTimeout=10 -o IPQoS=none "$host" "$@" 2>/dev/null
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

# The log of the app that this run opened. Not with --user: a Pi that keeps its
# journal in memory has no journal of the person's own.
app_log() { on_pi "journalctl --no-pager -o cat --since=@$began _SYSTEMD_USER_UNIT=$unit.service"; }

# Whether the app's log has a line: <pattern> <what it means>.
check_log() {
	if app_log | grep -qE "$1"; then
		say "PASS: $2"
	else
		say "FAIL: not $2"
		app_log | tail -n 20 | cut -c1-300 | tee -a "$log"
	fi
}

# Who has GPIO17 now, as the kernel says; nothing when nobody has.
user_of_17() {
	on_pi 'python3 -' <<'EOF'
import glob
import gpiod
for path in glob.glob("/dev/gpiochip*"):
    with gpiod.Chip(path) as chip:
        for line in range(chip.get_info().num_lines):
            info = chip.get_line_info(line)
            if info.name == "GPIO17" and info.used:
                print(info.consumer or "kernel")
EOF
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
on_pi 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r' | tee -a "$log"

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -q -o IPQoS=none "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	# The Pi may be switched off without shutting down.
	ssh -t -o IPQoS=none "$host" "sudo apt-get install -y$names && sync" 2>&1 | tee -a "$log"
fi

for need in mfruitos-gpio:0.5 mfruitos-hardware:0.1 python3-gpiozero:2.0 thonny:4.0; do
	package=${need%:*}
	version=$(on_pi "dpkg-query -W -f '\${Version}' $package") || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
if on_pi "pgrep -u $person -x labwc" >/dev/null; then
	say "PASS: $person is logged in to the desktop"
else
	say "FAIL: $person is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi

say "== The wires"
wait_for_owner "Shut down the Pi before you change wires, if anything is on the header already.
  LED:    pin 11 (GPIO17) - resistor - long leg of the LED; short leg - pin 14 (GND)
  Sensor: VIN or VCC - pin 1 (3V3), never 5V; GND - pin 9; SDA - pin 3; SCL - pin 5
Connect both, and check them again."

began=$(on_pi "date +%s")
on_pi "systemctl --user stop $unit; systemctl --user reset-failed $unit; pkill -u $person -x mfruit-gpio
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.gpio.debug=true mfruit-gpio" || true
run_id=$(on_pi "systemctl --user show -P InvocationID $unit") || run_id=
if [ -z "$run_id" ]; then
	say "FAIL: GPIO & Sensors did not start"
	exit 1
fi
sleep 5
check_log '"event": "ready"' "the helper has the pins"
ask "Is GPIO & Sensors on the screen, with 40 pins, and GPIO2 and GPIO3 in use?" "the header shows"

say "== The LED"
wait_for_owner "Choose GPIO17 (pin 11), then Output, and turn On on."
check_log '"gpio": 17, "as": "output", "on": true' "the app switched GPIO17 on"
ask "Is the LED on?" "the LED is on"
wait_for_owner "Turn Blink on."
ask "Does the LED blink, and the pin on the screen with it?" "the LED blinks"
wait_for_owner "Choose PWM, and move the slider."
ask "Does the LED get brighter and darker with the slider?" "PWM dims the LED"

say "== Its program"
wait_for_owner "Choose Output, turn Blink on, and choose Open in Thonny. Do not start the program yet."
if [ -z "$(user_of_17)" ]; then
	say "PASS: nobody has GPIO17: the program can"
else
	say "FAIL: $(user_of_17) still has GPIO17"
fi
wait_for_owner "In Thonny, start the program (the green button), and change nothing in it."
ask "Does the LED blink again?" "the program blinks the LED, unchanged"
if [ -n "$(user_of_17)" ]; then
	say "PASS: the program has GPIO17"
else
	say "FAIL: nobody has GPIO17 while the program should run"
fi
ask "Does GPIO & Sensors say that another program uses the pin?" "the app shows that the pin is in use"
wait_for_owner "Stop the program (the red button). The LED may stay on: Thonny ends the program at once."

say "== The sensor"
wait_for_owner "In GPIO & Sensors choose Sensors, and then Scan. Choose nothing yet."
check_log '"event": "found"' "the bus was scanned"
ask "Is your sensor in the list, with no numbers yet?" "a scan only lists"
wait_for_owner "Choose your sensor, and then Numbers."
check_log '"event": "reading"' "the sensor is read"
app_log | grep -E '"event": "(found|sensor|reading)"' | cut -c1-260 | awk '!seen[substr($0, 1, 60)]++' | tee -a "$log"
ask "Do the numbers look right, and change when you breathe on the sensor (cover it for light, turn it for a gyro)?" "the readings are real"
wait_for_owner "Choose Graph, at the top."
ask "Does the graph of each number move on, with the newest at the right?" "the graphs run"
wait_for_owner "Choose Stop, count to five, and choose Start."
ask "Did the numbers and graphs hold still, and go on after Start?" "Stop and Start"
wait_for_owner "Choose Restart."
ask "Did the graphs begin again, empty?" "Restart"
if app_log | grep -q '"calibrates": true'; then
	wait_for_owner "Choose 3D, at the top."
	ask "Turn the sensor by hand, slowly. Does the board on the screen turn the same way, and smoothly?" "the board in 3D turns with the sensor"
	ask "Drag on the board, and scroll. Do you look at it from other sides, nearer and further, and does Reset View go back?" "the 3D view is looked round"
	wait_for_owner "Choose XY, and tilt the sensor in a circle."
	ask "Does the dot draw a line as you tilt, smoothly?" "XY draws"
	wait_for_owner "Choose Numbers. Lay the sensor flat, with its chip up, choose Calibrate, and do not touch it for three seconds."
	check_log '"event": "calibrated"' "the sensor is calibrated"
	ask "Do Accel X and Y and all of Gyro say about 0 now, and Accel Z about 1?" "it says zero at rest"
fi
wait_for_owner "Choose Control, at the top: choose a value you can change by hand, a number a little above what it is now, and GPIO17. Turn the rule on."
check_log '"event": "rule"' "the rule has the pin"
ask "Does the LED go on when the value passes the number, and off when it goes back?" "the sensor controls the LED"
wait_for_owner "Turn the rule off."
wait_for_owner "Choose Code, at the top, then Open in Thonny, and start the program, unchanged."
ask "Does it print the same kind of numbers?" "the sensor's program runs, unchanged"

say "== Closing it"
wait_for_owner "Stop the program in Thonny. In GPIO & Sensors, turn GPIO17 on once more, and then close the window."
ask "Did the LED go off with the window?" "the LED goes off with the window"
if on_pi "pgrep -u $person -f mfruit-gpio/helper.py" >/dev/null; then
	say "FAIL: the helper still runs"
else
	say "PASS: the helper ended"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

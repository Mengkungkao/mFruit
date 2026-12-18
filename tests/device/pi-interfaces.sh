#!/bin/sh
# Runs on the Pi for tests/device/pi-tools.sh, from the folder it copies over
# (raspi.py, interfaces.env from the board's hardware profile, and the state
# saved between steps).
#
#   pi-interfaces.sh save <dir>      save raspi.py status and the Bluetooth devices
#   pi-interfaces.sh on <dir>        as root: I2C, SPI, serial port, camera on
#   pi-interfaces.sh check <dir>     after a restart: they work
#   pi-interfaces.sh restore <dir>   as root: put them back as saved
#   pi-interfaces.sh compare <dir>   raspi.py reads every setting as saved
set -u

step=${1:?usage: pi-interfaces.sh save|on|check|restore|compare <dir>}
dir=${2:?usage: pi-interfaces.sh save|on|check|restore|compare <dir>}
failures=0

pass() {
	echo "PASS: $*"
}

fail() {
	echo "FAIL: $*"
	failures=$((failures + 1))
}

py() {
	python3 "$dir/raspi.py" "$@"
}

case $step in
	save)
		py status >"$dir/saved" || exit 1
		ls /sys/class/bluetooth >"$dir/bluetooth-before" 2>/dev/null || true
		cat "$dir/saved"
		;;
	on)
		py i2c on && py spi on && py serial port && py camera on || exit 1
		;;
	check)
		# shellcheck source=hardware/profiles/raspberry-pi-4/interfaces.env
		. "$dir/interfaces.env"
		if [ -e "$i2c_node" ]; then
			pass "I2C: $i2c_node is there"
		else
			fail "I2C: no $i2c_node"
		fi
		found=
		for node in $spi_nodes; do
			[ -e "$node" ] && found="$found $node"
		done
		if [ -n "$found" ]; then
			pass "SPI:$found"
		else
			fail "SPI: none of $spi_nodes"
		fi
		if [ -e "$serial_node" ]; then
			pass "serial port: $serial_node -> $(readlink -f "$serial_node")"
		else
			fail "serial port: no $serial_node"
		fi
		if vcgencmd get_config camera_auto_detect | grep -qx 'camera_auto_detect=1'; then
			pass 'the firmware read camera_auto_detect=1'
		else
			fail "the firmware has $(vcgencmd get_config camera_auto_detect)"
		fi
		# Turning the serial port on must not take Bluetooth away.
		before=$(cat "$dir/bluetooth-before")
		now=$(ls /sys/class/bluetooth 2>/dev/null)
		if [ -z "$before" ]; then
			echo "SKIP: there was no Bluetooth device before"
		elif [ "$now" = "$before" ]; then
			pass "Bluetooth is still there: $now"
		else
			fail "Bluetooth was $before, is now ${now:-gone}"
		fi
		;;
	restore)
		while IFS='=' read -r name value; do
			case $name in
				i2c | spi | serial | camera) py "$name" "$value" || failures=$((failures + 1)) ;;
			esac
		done <"$dir/saved"
		;;
	compare)
		py status >"$dir/after"
		if diff "$dir/saved" "$dir/after"; then
			pass 'every setting is as it was'
		else
			fail 'some settings are not as they were'
		fi
		;;
	*)
		echo "pi-interfaces.sh: no step $step" >&2
		exit 2
		;;
esac

[ "$failures" -eq 0 ]

#!/bin/sh
# Drive platform/pi/raspi.py against the real raspi-config: turn each setting
# to another value and back, and check what raspi.py reads back, what it says
# and the files raspi-config changes. Every setting is put back as it was at
# the end, also when a check fails. Run it as root:
#
#   raspi-tools.sh <raspi.py> [setting...]
#
# The settings are raspi.py's names; without any, all but vnc, which on
# Raspberry Pi OS Lite would install a VNC server. tests/conversion/inside.sh
# runs it in the Raspberry Pi OS Lite container, and tests/device/pi-tools.sh
# on a Pi. Only a restart shows whether I2C, SPI, the serial port and the
# camera then work: pi-tools.sh does that.
set -u

raspi=${1:?usage: raspi-tools.sh <raspi.py> [setting...]}
shift
settings=${*:-i2c spi serial camera ssh wifi-country hostname boot}
config=/boot/firmware/config.txt
cmdline=/boot/firmware/cmdline.txt

failures=0
work=$(mktemp -d)

pass() {
	echo "PASS: $*"
}

fail() {
	echo "FAIL: $*"
	failures=$((failures + 1))
}

py() {
	python3 "$raspi" "$@"
}

# Put back every setting from the status saved at the start.
restore() {
	while IFS='=' read -r name value; do
		case " $settings " in *" $name "*) ;; *) continue ;; esac
		if [ "$name" = wifi-country ] && [ "$value" = none ]; then
			# raspi-config can set a Wi-Fi country but not take it away, so
			# take its option back out of cmdline.txt here.
			sed -i 's/ *cfg80211\.ieee80211_regdom=[^ ]*//' "$cmdline"
			continue
		fi
		[ "$(py "$name")" = "$value" ] || py "$name" "$value" >/dev/null
	done <"$work/before"
}
trap 'restore; rm -rf "$work"' EXIT
trap 'exit 1' INT TERM

# change <setting> <value> [restart]: raspi.py changes it, reads it back, and
# its message says to restart when the third argument is "restart".
change() {
	if ! py "$1" "$2" >"$work/out" 2>&1; then
		fail "$1 $2: $(cat "$work/out")"
		return 1
	fi
	got=$(py "$1")
	if [ "$got" != "$2" ]; then
		fail "$1 $2: raspi.py reads back $got"
		return 1
	fi
	if [ "${3:-}" = restart ] && ! grep -q 'Restart the computer' "$work/out"; then
		fail "$1 $2: the message does not say to restart: $(cat "$work/out")"
		return 1
	fi
	pass "$1 $2: $(cat "$work/out")"
}

# has <description> <command>...: pass if the command succeeds.
has() {
	description=$1
	shift
	if "$@"; then
		pass "  $description"
	else
		fail "  $description"
	fi
}

# shellcheck disable=SC2317 # has() calls it
ssh_is() {
	if [ "$1" = on ]; then
		systemctl -q is-enabled ssh
	else
		! systemctl -q is-enabled ssh
	fi
}

other() {
	if [ "$1" = on ]; then echo off; else echo on; fi
}

py status >"$work/before" || {
	echo "raspi-tools.sh: raspi.py status failed:"
	cat "$work/before"
	exit 1
}
echo "== Settings before"
cat "$work/before"

for setting in $settings; do
	before=$(sed -n "s/^$setting=//p" "$work/before")
	echo "== $setting (was $before)"
	case $setting in
		i2c)
			change i2c on restart &&
				has 'config.txt has dtparam=i2c_arm=on' grep -qx 'dtparam=i2c_arm=on' "$config" &&
				has '/etc/modules loads i2c-dev' grep -qx 'i2c[-_]dev' /etc/modules
			change i2c off restart &&
				has 'config.txt has dtparam=i2c_arm=off' grep -qx 'dtparam=i2c_arm=off' "$config"
			;;
		spi)
			change spi on restart &&
				has 'config.txt has dtparam=spi=on' grep -qx 'dtparam=spi=on' "$config"
			change spi off restart &&
				has 'config.txt has dtparam=spi=off' grep -qx 'dtparam=spi=off' "$config"
			;;
		serial)
			change serial console restart &&
				has 'cmdline.txt has a console on serial0' grep -q 'console=serial0,' "$cmdline"
			change serial port restart &&
				has 'cmdline.txt has no console on serial0' sh -c "! grep -q 'console=serial0,' '$cmdline'"
			if grep -q 'Bluetooth' "$work/out"; then
				pass '  the message warns about Bluetooth'
			else
				fail '  the message does not warn about Bluetooth'
			fi
			change serial off restart
			;;
		camera)
			change camera "$(other "$before")" restart &&
				has 'config.txt has camera_auto_detect' grep -qx "camera_auto_detect=[01]" "$config"
			change camera "$before" restart
			;;
		ssh)
			change ssh "$(other "$before")" &&
				has "systemctl agrees" ssh_is "$(other "$before")"
			change ssh "$before" &&
				has "systemctl agrees" ssh_is "$before"
			;;
		vnc)
			change vnc "$(other "$before")"
			change vnc "$before"
			;;
		wifi-country)
			for code in NZ GB; do
				[ "$code" = "$before" ] && continue
				change wifi-country "$code" &&
					has "cmdline.txt sets the regulatory domain to $code" \
						grep -q "cfg80211.ieee80211_regdom=$code" "$cmdline"
				break
			done
			;;
		hostname)
			change hostname mfruitos-test restart &&
				has '/etc/hostname has the new name' grep -qx mfruitos-test /etc/hostname
			;;
		boot)
			change boot console-autologin restart &&
				has 'tty1 logs in automatically' \
					test -e /etc/systemd/system/getty@tty1.service.d/autologin.conf
			change boot console restart &&
				has 'tty1 asks for a login' \
					test ! -e /etc/systemd/system/getty@tty1.service.d/autologin.conf
			if [ -e /etc/init.d/lightdm ]; then
				change boot desktop restart
			elif py boot desktop >"$work/out" 2>&1; then
				fail 'boot desktop worked without a desktop installed'
			elif grep -q LightDM "$work/out"; then
				pass "boot desktop without a desktop installed: $(cat "$work/out")"
			else
				fail "boot desktop: the error does not say what is missing: $(cat "$work/out")"
			fi
			;;
		*)
			fail "raspi-tools.sh does not know $setting"
			;;
	esac
done

echo "== Putting the settings back"
restore
py status >"$work/after" 2>&1
for setting in $settings; do
	grep "^$setting=" "$work/before"
done >"$work/before-tested"
for setting in $settings; do
	grep "^$setting=" "$work/after"
done >"$work/after-tested"
if diff "$work/before-tested" "$work/after-tested"; then
	pass 'every setting is as it was'
else
	fail 'some settings are not as they were'
fi

echo
if [ "$failures" -eq 0 ]; then
	echo "All checks passed."
	exit 0
fi
echo "$failures checks failed."
exit 1

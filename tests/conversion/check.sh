#!/bin/sh
# Check a system that followed docs/convert.md. Run it as root on that system:
# tests/conversion/inside.sh does in CI, and tests/device/convert-pi.sh does on
# a Raspberry Pi, with --device.
#
#   check.sh [--device] [--before <directory>]
#
# --device      also check what needs the hardware: vcgencmd talks to the
#               firmware, rpi-eeprom-update reads the bootloader, rpicam-hello
#               looks for cameras, and pinout reads the board through gpiozero.
# --before DIR  DIR holds packages (dpkg-query -W) and upgrade
#               (apt-get -s full-upgrade) from before the conversion. Then the
#               check also fails if the conversion changed any package other
#               than mfruitos-*, or changed what an upgrade would do.
set -u

device=0
before=
while [ $# -gt 0 ]; do
	case $1 in
		--device) device=1 ;;
		--before)
			before=$2
			shift
			;;
		*)
			echo "usage: check.sh [--device] [--before <directory>]" >&2
			exit 2
			;;
	esac
	shift
done

failures=0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

pass() {
	echo "PASS: $*"
}

fail() {
	echo "FAIL: $*"
	failures=$((failures + 1))
}

# check <description> <command>...: pass if the command succeeds.
check() {
	description=$1
	shift
	if "$@" >"$work/output" 2>&1; then
		pass "$description"
	else
		fail "$description"
		sed 's/^/      /' "$work/output"
	fi
}

# from_raspberry_pi <package>: the version apt would install comes from the
# Raspberry Pi archive.
# shellcheck disable=SC2317 # check() calls it
from_raspberry_pi() {
	candidate=$(apt-cache policy "$1" | sed -n 's/^  Candidate: //p')
	if [ -z "$candidate" ] || [ "$candidate" = "(none)" ]; then
		echo "apt has no version of $1 to install"
		return 1
	fi
	# "<package> | <version> | <source>", with the fields padded to line up.
	if ! apt-cache madison "$1" | awk -F'|' -v version="$candidate" '
		{ gsub(/ /, "", $2) }
		$2 == version && $3 ~ /archive\.raspberrypi\.com/ { found = 1 }
		END { exit !found }'; then
		echo "$1 $candidate does not come from archive.raspberrypi.com:"
		apt-cache madison "$1"
		return 1
	fi
}

field() {
	# shellcheck source=/dev/null
	(. "$1" && eval "printf '%s\n' \"\${$2:-}\"")
}

# shellcheck disable=SC2317 # check() calls it
equals() {
	[ "$1" = "$2" ] || {
		echo "got \"$1\", expected \"$2\""
		return 1
	}
}

echo "== Identity"
check 'os-release NAME is mFruit OS' equals "$(field /etc/os-release NAME)" "mFruit OS"
check 'os-release ID is mfruitos' equals "$(field /etc/os-release ID)" mfruitos
check 'os-release ID_LIKE is debian' equals "$(field /etc/os-release ID_LIKE)" debian
check 'os-release VERSION_CODENAME is trixie' equals "$(field /etc/os-release VERSION_CODENAME)" trixie
check "Debian's os-release is kept as /etc/os-release.debian" \
	equals "$(field /etc/os-release.debian ID)" debian
check '/etc/issue names mFruit OS' grep -q '^mFruit OS ' /etc/issue
check "Debian's issue is kept as /etc/issue.debian" grep -q '^Debian ' /etc/issue.debian
check 'the login message starts with mFruit OS' \
	sh -c 'run-parts /etc/update-motd.d | head -n 1 | grep -q "^mFruit OS "'
check 'the logo is in the hicolor theme' \
	test -s /usr/share/icons/hicolor/scalable/apps/mfruitos-logo.svg
for package in mfruitos-minimal mfruitos-keyring mfruitos-archive mfruitos-branding; do
	check "$package is installed" \
		sh -c "dpkg-query -W -f '\${Status}' $package | grep -q 'install ok installed'"
done

echo "== APT"
check 'apt-get update shows no errors or warnings' \
	apt-get update -o APT::Update::Error-Mode=any
check 'mfruitos-* packages are pinned to 1001' \
	sh -c 'apt-cache policy mfruitos-branding | grep -Eq "^ +\*\*\* [^ ]+ 1001$"'
apt-cache policy >"$work/policy" 2>&1
sed -n '/^Pinned packages:/,$p' "$work/policy" | sed 1d >"$work/pinned"
check 'no package other than mfruitos-* is pinned' \
	sh -c "! grep -v '^ *mfruitos-[a-z0-9.+-]* -> ' '$work/pinned'"
apt-get -s -o Debug::NoLocking=1 full-upgrade >"$work/upgrade" 2>&1
check 'a full upgrade would remove nothing' sh -c "! grep '^Remv ' '$work/upgrade'"
# "Inst <package> [<installed version>] (<new version> ...": a downgrade if the
# new version is lower.
grep '^Inst [^ ]* \[' "$work/upgrade" | while read -r _ package installed new _; do
	installed=${installed#[}
	installed=${installed%]}
	new=${new#(}
	if dpkg --compare-versions "$new" lt "$installed"; then
		echo "$package $installed -> $new"
	fi
done >"$work/downgrades"
check 'a full upgrade would downgrade nothing' sh -c "! grep . '$work/downgrades'"

if [ -n "$before" ]; then
	dpkg-query -W -f '${Package} ${Version}\n' | grep -v '^mfruitos-' >"$work/packages"
	check 'packages other than mfruitos-* are as they were' \
		diff "$before/packages" "$work/packages"
	grep -E '^(Inst|Remv) ' "$before/upgrade" | sort >"$work/upgrade-before"
	grep -E '^(Inst|Remv) ' "$work/upgrade" | sort >"$work/upgrade-after"
	check 'a full upgrade would do what it did before the conversion' \
		diff "$work/upgrade-before" "$work/upgrade-after"
fi

echo "== Raspberry Pi tools"
check 'raspi-config runs' sh -c 'raspi-config nonint get_hostname | grep -q .'
# The settings platform/pi/raspi.py reads.
for function in get_i2c get_spi get_serial_hw get_serial_cons get_camera get_ssh get_vnc \
	get_boot_cli get_autologin; do
	check "raspi-config nonint $function prints 0 or 1" \
		sh -c "raspi-config nonint $function | grep -qx '[01]'"
done
check 'gpiozero imports' python3 -c 'import gpiozero'
check 'vcgencmd is installed' sh -c 'command -v vcgencmd'
check 'rpi-eeprom is installed' sh -c 'command -v rpi-eeprom-update'
check 'rpicam-apps runs' rpicam-hello --version
# Firmware, kernel, bootloader images and the tools update with apt, from the
# Raspberry Pi archive: mFruit OS pins nothing of theirs.
for package in raspi-firmware linux-image-rpi-v8 linux-image-rpi-2712 rpi-eeprom raspi-config \
	raspi-utils rpicam-apps-lite; do
	check "$package updates from the Raspberry Pi archive" from_raspberry_pi "$package"
done
if [ "$device" = 1 ]; then
	check 'vcgencmd version' vcgencmd version
	check 'vcgencmd measure_temp' vcgencmd measure_temp
	check 'vcgencmd get_throttled' vcgencmd get_throttled
	check 'rpi-eeprom-update reads the bootloader' sh -c 'rpi-eeprom-update | grep -q "^BOOTLOADER:"'
	check 'rpicam-hello looks for cameras' \
		sh -c 'rpicam-hello --list-cameras 2>&1 | grep -Eq "Available cameras|No cameras available"'
	check 'pinout reads the board' sh -c 'pinout | grep -q "Raspberry Pi"'
fi

echo
if [ "$failures" -eq 0 ]; then
	echo "All checks passed."
	exit 0
fi
echo "$failures checks failed."
exit 1

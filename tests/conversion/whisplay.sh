#!/bin/sh
# mfruitos-whisplay-drivers on mFruit OS: install it with apt, check that DKMS
# built both modules for every kernel that Raspberry Pi OS has, and what it
# puts on the boot partition, then remove it. There is no HAT here: that is
# tests/device/whisplay.sh. The conversion test runs it in its container, as
# root, with Raspberry Pi OS's stock files in /boot/firmware.
set -eu

status=0
boot=/boot/firmware
pass() { echo "PASS: $*"; }
fail() {
	echo "FAIL: $*"
	status=1
}

# It comes with the drivers and has settings of its own there: it goes first.
apt-get install -y -q mfruitos-boot-config >/dev/null
before=$(sha256sum <"$boot/config.txt")
if ! apt-get install -y -q mfruitos-whisplay-demo >/tmp/whisplay-install.log 2>&1; then
	cat /tmp/whisplay-install.log
	cat /var/lib/dkms/whisplay-plus/*/build/make.log 2>/dev/null || :
	echo "FAIL: apt-get install mfruitos-whisplay-demo"
	exit 1
fi

kernels=0
for build in /lib/modules/*/build; do
	kernel=$(basename "$(dirname "$build")")
	# Newer headers can come without their kernel: DKMS lists no modules there.
	if [ ! -e "$build" ] || [ ! -s "/lib/modules/$kernel/modules.dep" ]; then
		continue
	fi
	kernels=$((kernels + 1))
	for module in st7701p_pisugar snd-soc-whisplay-soundcard; do
		case $(modinfo -k "$kernel" -F vermagic "$module" 2>&1) in
			"$kernel "*) pass "$module is built for $kernel" ;;
			*) fail "$module is not built for $kernel" ;;
		esac
	done
	if modinfo -k "$kernel" -F alias st7701p_pisugar | grep -q 'pisugar,st7701p-480x640'; then
		pass "$kernel loads the screen's module for the overlay's node"
	else
		fail "$kernel would not load the screen's module by itself"
	fi
done
if [ "$kernels" -ge 2 ]; then pass "$kernels kernels"; else fail "only $kernels kernels have their headers"; fi

if cmp -s /usr/share/mfruitos-whisplay-drivers/whisplay-plus.dtbo "$boot/overlays/whisplay-plus.dtbo"; then
	pass "the overlay is on the boot partition"
else
	fail "the overlay is not on the boot partition"
fi
if grep -q '^include mfruitos-whisplay.txt' "$boot/config.txt"; then
	pass "config.txt includes the HAT's settings"
else
	fail "config.txt does not include the HAT's settings"
fi
if (cd /usr/lib/mfruitos-whisplay-demo && python3 -B -c 'import demo.whisplay_hat_plus_demo.main, gpiod'); then
	pass "the demo finds what it imports"
else
	fail "the demo does not start"
fi

apt-get purge -y -q mfruitos-whisplay-demo mfruitos-whisplay-drivers >/dev/null
if [ "$(sha256sum <"$boot/config.txt")" = "$before" ] && [ ! -e "$boot/mfruitos-whisplay.txt" ] &&
	[ ! -e "$boot/overlays/whisplay-plus.dtbo" ]; then
	pass "removing it gives the boot files back"
else
	fail "something stayed on the boot partition"
fi
if find /lib/modules /var/lib/dkms -name '*whisplay*' -o -name 'st7701p_pisugar*' | grep .; then
	fail "modules stayed"
else
	pass "the modules are gone"
fi
exit $status

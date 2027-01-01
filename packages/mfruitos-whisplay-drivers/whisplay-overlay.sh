#!/bin/sh
# Put the Whisplay HAT Plus's device tree overlay on the boot partition, and
# take it off again. postinst runs "install" and prerm runs "remove".
#
#   whisplay-overlay [--boot DIR] [--data DIR] install|remove
#
# The firmware looks for the overlay that the HAT's EEPROM names only in
# /boot/firmware/overlays. That is FAT, where dpkg cannot put files itself.
# The options exist for the tests; the defaults are the real paths.
set -eu

boot=/boot/firmware
data=/usr/share/mfruitos-whisplay-drivers
action=
name=whisplay-plus.dtbo

usage() {
	echo "usage: whisplay-overlay [--boot DIR] [--data DIR] install|remove" >&2
	exit 2
}

while [ $# -gt 0 ]; do
	case $1 in
		--boot | --data)
			[ $# -ge 2 ] || usage
			if [ "$1" = --boot ]; then boot=$2; else data=$2; fi
			shift 2
			;;
		install | remove)
			action=$1
			shift
			;;
		*) usage ;;
	esac
done
[ -n "$action" ] || usage

target=$boot/overlays/$name
tmp=
trap 'if [ -n "$tmp" ]; then rm -f "$tmp"; fi' EXIT
trap 'exit 1' HUP INT TERM

if [ ! -e "$boot/config.txt" ]; then
	echo "mfruitos-whisplay-drivers: no $boot/config.txt (no Raspberry Pi boot partition mounted);" \
		"overlay not changed"
	exit 0
fi

case $action in
	install)
		if ! cmp -s "$data/$name" "$target"; then
			mkdir -p "$boot/overlays"
			# Flushed, then renamed: some people switch off at the power.
			tmp=$(mktemp "$boot/overlays/.$name.XXXXXX")
			cat "$data/$name" >"$tmp"
			chmod 0644 "$tmp" 2>/dev/null || :
			sync
			mv -f "$tmp" "$target"
			tmp=
			sync
		fi
		# PiSugar's install.sh adds this line, and the EEPROM loads the overlay
		# already. The line is the user's, so it stays, with a warning.
		if grep -q -E '^[[:space:]]*dtoverlay=whisplay-plus' "$boot/config.txt"; then
			echo "mfruitos-whisplay-drivers: warning: $boot/config.txt has a line dtoverlay=whisplay-plus." \
				"The HAT loads that overlay itself: take the line out, or the screen stays black." >&2
		fi
		;;
	remove)
		if cmp -s "$data/$name" "$target"; then
			rm -f "$target"
			sync
		elif [ -e "$target" ]; then
			echo "mfruitos-whisplay-drivers: keeping $target: it is not this package's"
		fi
		;;
esac

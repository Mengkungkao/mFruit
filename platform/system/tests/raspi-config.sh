#!/bin/sh
# A stand-in for raspi-config, for the tests: `raspi-config nonint
# <function> [value]` reads and changes files in state/ beside it instead
# of the system. A get_* function prints its file (0 for on, 1 for off, as
# raspi-config does); a do_* function writes its value there. Each call is
# noted in calls, after the SUDO_USER it ran with ("-" for none).
#
# A test makes a function fail with state/fail-<function> (its text goes to
# standard error, and the exit status is 1), succeed without changing
# anything with state/ignore-<function>, print what it holds with
# state/print-<function>, and take as many seconds as it holds with
# state/slow-<function>, noting when it starts and ends in order.
# do_change_timezone links $MFRUITOS_SYSTEM_ROOT/etc/localtime to the zone,
# as tzdata does; do_autologin writes the drop-in of getty@tty1.service there,
# for SUDO_USER, or takes it away, as raspi-config does.
set -eu
here=$(dirname "$0")
state=$here/state
printf '%s %s\n' "${SUDO_USER:--}" "$*" >>"$here/calls"
if [ "${1:-}" != nonint ] || [ $# -lt 2 ]; then
	echo "raspi-config stand-in: expected nonint <function> [value], not $*" >&2
	exit 9
fi
function=$2
shift 2
if [ -e "$state/slow-$function" ]; then
	echo "start $function" >>"$here/order"
	sleep "$(cat "$state/slow-$function")"
	echo "end $function" >>"$here/order"
fi
if [ -e "$state/fail-$function" ]; then
	cat "$state/fail-$function" >&2
	exit 1
fi
if [ -e "$state/print-$function" ]; then
	cat "$state/print-$function"
	exit 0
fi
[ -e "$state/ignore-$function" ] && exit 0
case $function in
get_wifi_country)
	# Nothing, and 1, when no country is set.
	[ -s "$state/wifi_country" ] || exit 1
	cat "$state/wifi_country"
	;;
get_*)
	cat "$state/${function#get_}"
	;;
do_change_timezone)
	root=${MFRUITOS_SYSTEM_ROOT:?}
	[ -f "$root/usr/share/zoneinfo/$1" ] || exit 1
	echo "$1" >"$root/etc/timezone"
	ln -sfn "/usr/share/zoneinfo/$1" "$root/etc/localtime"
	;;
do_autologin)
	if [ -z "${SUDO_USER:-}" ]; then
		echo "Can't configure autologin: USER unset" >&2
		exit 0
	fi
	dropin="${MFRUITOS_SYSTEM_ROOT:?}/etc/systemd/system/getty@tty1.service.d"
	if [ "$1" -eq 1 ] || [ "$1" -eq 3 ]; then
		mkdir -p "$dropin"
		# shellcheck disable=SC2016
		printf '[Service]\nExecStart=\nExecStart=-/sbin/agetty --autologin %s --noclear %%I $TERM\n' \
			"$SUDO_USER" >"$dropin/autologin.conf"
	elif [ -f "$dropin/autologin.conf" ]; then
		rm -f "$dropin/autologin.conf"
		rmdir --ignore-fail-on-non-empty "$dropin"
	fi
	# The real one also looks for LightDM's configuration, and goes on.
	echo "sed: can't read /etc/lightdm/lightdm.conf: No such file or directory" >&2
	;;
do_*)
	echo "$1" >"$state/${function#do_}"
	;;
*)
	echo "raspi-config stand-in: no function $function" >&2
	exit 1
	;;
esac

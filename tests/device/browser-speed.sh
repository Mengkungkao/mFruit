#!/bin/sh
# Compares WebKitGTK, for mFruit OS's own browser, with Chromium on a Pi: how
# soon a page is there, how smoothly it scrolls, how fast its code runs, and
# what that costs. Over SSH, while the person at the Pi is logged in, with the
# screen on and not locked, and with Chromium closed:
#
#   tests/device/browser-speed.sh <user>@<address> [<browser> ...]
#
# About a minute: a page covers the screen four times, and then it is gone.
# The Pi needs the packages chromium and gir1.2-webkit-6.0. It asks for no
# password and leaves nothing on the Pi. The numbers are saved in
# build/out/device/.
set -eu

host=${1:?usage: tests/device/browser-speed.sh <user>@<address> [<browser> ...]}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
log=$top/build/out/device/browser-speed-$(date +%Y%m%d-%H%M%S).log
mkdir -p "$(dirname "$log")"

pi() { ssh -o IPQoS=none -o ConnectTimeout=10 "$host" "$@"; }

# shellcheck disable=SC2016 # expands on the Pi
pi 'missing=
	for package in chromium gir1.2-webkit-6.0 python3-gi; do
		dpkg-query -W "$package" >/dev/null 2>&1 || missing="$missing $package"
	done
	[ -z "$missing" ] || { echo "The Pi does not have:$missing" >&2; exit 1; }
	if pgrep -u "$(id -u)" -x chromium >/dev/null; then
		echo "Close Chromium on the Pi first" >&2
		exit 1
	fi
	session=$(loginctl show-user "$(id -u)" -p Display --value)
	if [ "$(loginctl show-session "$session" -p LockedHint --value)" = yes ]; then
		echo "Unlock the Pi first" >&2
		exit 1
	fi'

folder=$(pi 'mktemp -d')
# shellcheck disable=SC2064 # the folder's name is known now
trap "ssh -o IPQoS=none '$host' rm -r '$folder'" EXIT
scp -q -o IPQoS=none "$top/tests/device/browser-speed/measure.py" \
	"$top/tests/device/browser-speed/page.html" \
	"$top/tests/device/browser-speed/window.py" "$host:$folder/"

# shellcheck disable=SC2016 # expands on the Pi
pi 'tr -d "\0" </proc/device-tree/model; echo; uname -r
	dpkg-query -W labwc chromium libwebkitgtk-6.0-4 libgtk-4-1 libgl1-mesa-dri
	vcgencmd measure_temp' | tee "$log"
status=0
# -B: nothing is left beside it.
pi "python3 -B $folder/measure.py $*" >"$log.part" 2>&1 || status=$?
tee -a "$log" <"$log.part"
rm "$log.part"
pi 'vcgencmd measure_temp; vcgencmd get_throttled' | tee -a "$log"
echo "Saved in $log"
exit "$status"

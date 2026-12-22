#!/bin/sh
# The part of tests/device/gallery.sh that runs on the Pi, as the user whose
# screen it draws on. It runs the installed Gallery:
#
#   1. --bench SECONDS: scroll through every section without stopping, in light
#      and then in dark, and print a BENCH line for each.
#   2. --shots DIR: a picture of every section in light and in dark.
#
#   sh gallery-pi.sh SECONDS DIR
#
# On a Wayland desktop of this user (labwc on Raspberry Pi OS) it draws in a
# window there. With no desktop running it draws on the whole screen with
# Qt's eglfs, which needs the user in the video and render groups.
set -eu

seconds=${1:?usage: gallery-pi.sh SECONDS DIR}
dir=${2:?usage: gallery-pi.sh SECONDS DIR}
mkdir -p "$dir"

runtime=${XDG_RUNTIME_DIR:-/run/user/$(id -u)}
socket=
for candidate in "$runtime"/wayland-*; do
	case $candidate in
	*.lock) ;;
	*) if [ -S "$candidate" ]; then
		socket=$(basename "$candidate")
		break
	fi ;;
	esac
done

export XDG_RUNTIME_DIR="$runtime" QSG_INFO=1
if [ -n "$socket" ]; then
	echo "INFO: drawing on the Wayland desktop at $runtime/$socket"
	export QT_QPA_PLATFORM=wayland WAYLAND_DISPLAY="$socket"
	if command -v wlr-randr >/dev/null 2>&1; then
		wlr-randr | sed 's/^/INFO: wlr-randr: /' || true
	fi
else
	echo "INFO: no Wayland desktop: drawing on the screen with eglfs"
	export QT_QPA_PLATFORM=eglfs QT_QPA_EGLFS_INTEGRATION=eglfs_kms
fi

echo "INFO: model $(tr -d '\0' </proc/device-tree/model)"
echo "INFO: mfruitos-theme $(dpkg-query -W -f '${Version}' mfruitos-theme)"
echo "INFO: Qt $(dpkg-query -W -f '${Version}' libqt6core6t64 2>/dev/null || dpkg-query -W -f '${Version}' libqt6core6)"
vcgencmd measure_temp 2>/dev/null | sed 's/^/INFO: before: /' || true
vcgencmd get_throttled 2>/dev/null | sed 's/^/INFO: before: /' || true

# The bench first, so it has the machine to itself.
mfruit-gallery --bench "$seconds" --fps 2>&1 || echo "FAIL: mfruit-gallery --bench exited with $?"
vcgencmd measure_temp 2>/dev/null | sed 's/^/INFO: after: /' || true
vcgencmd get_throttled 2>/dev/null | sed 's/^/INFO: after: /' || true

mfruit-gallery --shots "$dir" 2>&1 || echo "FAIL: mfruit-gallery --shots exited with $?"
sync

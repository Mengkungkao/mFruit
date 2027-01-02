#!/bin/sh
# Runs a program with a screen, a message bus and a runtime folder of its own:
# weston without a display. Nothing of the desktop that it runs on is seen or
# touched. Exits with 77 (skipped) when weston or dbus-run-session is missing.
set -eu

for needed in weston dbus-run-session; do
	if ! command -v "$needed" >/dev/null; then
		echo "$needed is not installed: skipped"
		exit 77
	fi
done
XDG_RUNTIME_DIR=$(mktemp -d)
export XDG_RUNTIME_DIR
unset DISPLAY WAYLAND_DISPLAY DBUS_SESSION_BUS_ADDRESS XDG_CURRENT_DESKTOP DESKTOP_SESSION
weston --backend=headless --socket=test --width=1920 --height=1080 --no-config --idle-time=0 \
	>"$XDG_RUNTIME_DIR/weston.log" 2>&1 &
weston=$!
trap 'kill "$weston" 2>/dev/null || true; wait "$weston" 2>/dev/null || true; rm -rf "$XDG_RUNTIME_DIR"' EXIT
tries=100
while [ ! -S "$XDG_RUNTIME_DIR/test" ]; do
	tries=$((tries - 1))
	if [ "$tries" = 0 ] || ! kill -0 "$weston" 2>/dev/null; then
		cat "$XDG_RUNTIME_DIR/weston.log"
		exit 1
	fi
	sleep 0.1
done
# Drawn by the processor, as a build has no graphics chip, and with no look of
# the desktop around it.
code=0
WAYLAND_DISPLAY=test GDK_BACKEND=wayland LIBGL_ALWAYS_SOFTWARE=1 GIO_USE_VFS=local \
	GTK_A11Y=none ADW_DISABLE_PORTAL=1 dbus-run-session -- "$@" || code=$?
exit "$code"

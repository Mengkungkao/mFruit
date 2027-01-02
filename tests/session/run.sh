#!/bin/sh
# Session test: the mFruit OS desktop packages installed with apt on stock
# Raspberry Pi OS Lite, in a container made from the official image (the
# conversion test's), so labwc, cage, greetd and Qt are the versions a
# Raspberry Pi gets. tests/session/inside.sh installs them and runs
# tests/test_session_dpkg.py and tests/test_greeter.py: the login screen in
# cage, and the session in labwc with the shell, on a screen with no display
# (wlroots' headless backend); and tests/test_system_dpkg.py, mfruitos-system
# on a system bus with the real polkit and raspi-config. Pictures go to
# build/out/session-test/.
#
#   make packages && tests/session/run.sh
#
# Runs on an arm64 Linux machine with Docker, and sudo to loop-mount the image
# (CI has both). A container has no Raspberry Pi hardware and no systemd:
# tests/device/session.sh checks the same on a real Pi.
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
work=$top/build/out/session-test

for package in mfruitos-theme mfruitos-desktop-theme mfruitos-shell mfruitos-session \
	mfruitos-greeter mfruitos-desktop mfruitos-core mfruitos-system mfruitos-settings \
	mfruitos-store mfruitos-processing mfruitos-hardware mfruitos-gpio \
	mfruitos-apps mfruitos-keyring mfruitos-lock mfruitos-mdeveloper mfruitos-browser; do
	if ! ls "$top/build/out/$package"/*.deb >/dev/null 2>&1; then
		echo "run.sh: build/out/$package/ has no .deb file: run make packages first" >&2
		exit 1
	fi
done

rm -rf "$work"
mkdir -p "$work"
tag=$("$top/tests/conversion/raspios-image.sh")

echo "== Session test"
docker run --rm -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
	-v "$top":/src:ro -v "$work":/out "$tag" sh /src/tests/session/inside.sh

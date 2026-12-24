#!/bin/sh
# Device test for mfruitos-core: org.mfruitos.Core1 on a Pi, with the real
# systemd user manager. Over SSH, as the person logged in to the mFruit OS
# desktop on the Pi's screen:
#
#   tests/device/core.sh <user>@<address> [<.deb>]
#
# The .deb, if given, is installed first: sudo on the Pi asks for the
# password of that user; type it when asked. Otherwise mfruitos-core must be
# installed already.
#
# busctl --user lists the apps; D-Bus starts mfruitos-core through systemd;
# Launch starts the file manager as a transient systemd service with the
# session's environment, and the test asks whether its window is on the
# screen. Then a new mfruitos-core still sees it running, closing it takes
# it out of Running, and a setting is kept and forgotten.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/core.sh <user>@<address> [<.deb>]'
host=${1:?$usage}
deb=${2:-}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/core-$stamp.log
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

if [ -n "$deb" ]; then
	say "== Installing $deb"
	scp -q "$deb" "$host:$(basename "$deb")"
	run "sudo apt-get install -y ./$(basename "$deb")"
fi

# shellcheck disable=SC2016 # expands on the Pi
if ! version=$(ssh "$host" 'dpkg-query -W -f "\${Version}" mfruitos-core' 2>/dev/null); then
	say "FAIL: mfruitos-core is not installed"
	exit 1
fi
say "PASS: mfruitos-core $version is installed"
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi

dir=$(ssh "$host" mktemp -d)
scp -q "$top/tests/device/core-pi.sh" "$host:$dir/"

say "== Listing the apps and starting the file manager"
# $dir expands here on purpose: the folder mktemp made on the Pi.
# shellcheck disable=SC2029
ssh "$host" "sh $dir/core-pi.sh start" 2>&1 | tee -a "$log" || true

printf 'Is the file manager (PCManFM) open on the Pi'"'"'s screen? [y/N] '
read -r answer </dev/tty
case $answer in
y | Y | yes) say "PASS: the owner sees the file manager's window" ;;
*) say "FAIL: the owner does not see the file manager's window" ;;
esac

say "== A new mfruitos-core, closing the app, settings"
# shellcheck disable=SC2029
ssh "$host" "sh $dir/core-pi.sh finish; rm -rf $dir" 2>&1 | tee -a "$log" || true

# shellcheck disable=SC2016 # expands on the Pi
run 'journalctl --user-unit=mfruitos-core.service -b --no-pager -o short-monotonic | tail -n 20'

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

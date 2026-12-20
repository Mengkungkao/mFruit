#!/bin/sh
# Device test for mfruitos-venv: run tests/conversion/venv-user.sh on a Pi,
# over SSH, as the SSH user. It needs no parts, but the Pi needs internet
# access for "pip install requests".
#
#   tests/device/venv.sh <user>@<address> [<.deb>...]
#
# The .deb files, if given, are installed first: mfruitos-venv and
# mfruitos-pi-dev, which brings GPIO Zero and Picamera2. sudo on the Pi asks
# for the password of that user: type it when asked. Otherwise both must be
# installed already.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/venv.sh <user>@<address> [<.deb>...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/venv-$stamp.log
mkdir -p "$(dirname "$log")"
status=0

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'cat /proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

if [ "$#" -gt 0 ]; then
	say "== Installing $*"
	names=
	for deb in "$@"; do
		scp -q "$deb" "$host:$(basename "$deb")"
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
fi

say "== The packages"
for package in mfruitos-venv python3-gpiozero python3-picamera2; do
	# shellcheck disable=SC2029 # $package expands here on purpose
	if version=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null); then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package is not installed"
		status=1
	fi
done
if [ "$status" != 0 ]; then
	exit 1
fi

say "== As $host, in login shells"
dir=$(ssh "$host" mktemp -d)
scp -q "$top/tests/conversion/venv-user.sh" "$top/tests/conversion/make-wheel.py" "$host:$dir/"
# $dir expands here on purpose: the name mktemp gave on the Pi. Whether
# the checks passed is read from the FAIL lines.
# shellcheck disable=SC2029
ssh "$host" "sh $dir/venv-user.sh $dir" 2>&1 | tee -a "$log" || true
# shellcheck disable=SC2029
ssh "$host" "rm -rf $dir"

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

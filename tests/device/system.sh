#!/bin/sh
# Device test for mfruitos-system: org.mfruitos.System1 on a Pi, with the
# real system bus, polkit and raspi-config. Over SSH, as an administrator
# (in the group sudo) who is also logged in to the mFruit OS desktop on the
# Pi's screen:
#
#   tests/device/system.sh <user>@<address> [<.deb>]
#
# The .deb, if given, is installed first. sudo on the Pi, and polkit, ask
# for that user's password a few times: type it when asked.
#
# Over SSH the administrator is not at the screen, so polkit asks for their
# password before the time zone changes. From their session at the screen
# (a process of their systemd user manager) it changes with no password, and
# I2C goes over and back with the real raspi-config, with RestartNeeded
# following. A user who is not an administrator, made for the test and
# removed after, gets a password prompt for an administrator. The time zone
# and I2C are put back as they were.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/system.sh <user>@<address> [<.deb>]'
host=${1:?$usage}
deb=${2:-}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/system-$stamp.log
person=mfruit-test-person
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

# Whether the terminal showed polkit's prompt for <action> since line <n> of
# the log.
prompted() {
	tail -n +"$2" "$log" | grep -q "AUTHENTICATING FOR org.mfruitos.system1.$1"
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
if ! version=$(ssh "$host" 'dpkg-query -W -f "\${Version}" mfruitos-system' 2>/dev/null); then
	say "FAIL: mfruitos-system is not installed"
	exit 1
fi
say "PASS: mfruitos-system $version is installed"
if ssh "$host" 'id -nG | tr " " "\n" | grep -qx sudo'; then
	say "PASS: $host is an administrator (in the group sudo)"
else
	say "FAIL: $host is not in the group sudo: use an administrator's account"
	exit 1
fi
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi

dir=$(ssh "$host" mktemp -d)
scp -q "$top/tests/device/system-pi.sh" "$host:$dir/"
# The user made for the test reads the script and the saved settings.
# shellcheck disable=SC2029 # $dir expands here on purpose: the Pi's folder
ssh "$host" "chmod 755 $dir"

say "== Reading the settings"
# shellcheck disable=SC2029
ssh "$host" "sh $dir/system-pi.sh read $dir" 2>&1 | tee -a "$log" || true

say "== An administrator over SSH: polkit asks for their password"
say "Type your password when polkit asks for it."
from=$(($(wc -l <"$log") + 1))
run "sh $dir/system-pi.sh over-ssh $dir" || true
if prompted set-timezone "$from"; then
	say "PASS: polkit asked for a password over SSH"
else
	say "FAIL: polkit did not ask for a password over SSH"
fi

say "== An administrator at the screen: no password"
# Not interactive: had polkit wanted a password, the call fails.
# shellcheck disable=SC2029
ssh "$host" "sh $dir/system-pi.sh at-screen $dir" 2>&1 | tee -a "$log" || true

say "== Someone who is not an administrator: polkit asks for an administrator's password"
say "sudo asks for your password to add $person, then polkit asks for an administrator's: type yours."
from=$(($(wc -l <"$log") + 1))
# runuser keeps the terminal, so pkttyagent asks there.
run "sudo sh -c 'useradd --no-create-home --shell /usr/sbin/nologin $person &&
	runuser -u $person -- sh $dir/system-pi.sh as-person $dir;
	userdel $person'" || true
if prompted set-timezone "$from"; then
	say "PASS: polkit asked $person for a password"
else
	say "FAIL: polkit did not ask $person for a password"
fi
if tail -n +"$from" "$log" | grep -q "Authenticating as: .*($person)"; then
	say "FAIL: polkit let $person authenticate as themselves"
fi
# shellcheck disable=SC2029
if ssh "$host" "id $person" >/dev/null 2>&1; then
	say "FAIL: $person is still there: sudo userdel $person"
fi

say "== Putting the time zone back"
# shellcheck disable=SC2029
ssh "$host" "sh $dir/system-pi.sh restore $dir; rm -rf $dir" 2>&1 | tee -a "$log" || true

# What mfruitos-system wrote: each change, and who asked for it.
run 'journalctl -u mfruitos-system.service -b --no-pager -o short-monotonic | tail -n 20' || true

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

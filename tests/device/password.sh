#!/bin/sh
# Device test for the password prompt: the shell as polkit's authentication
# agent, on a Pi's screen, with the owner at it. Over SSH, as an
# administrator (in the group sudo) who is logged in to the mFruit OS desktop
# on the Pi:
#
#   tests/device/password.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-shell 0.21,
# mfruitos-system 0.5 and mfruitos-settings 0.13 or later): sudo on the Pi
# asks for the password of that user; type it when asked. The new shell starts
# with the next login, so log out and in again after installing.
#
# First, in the owner's own session, pkcheck asks polkit for something that
# needs a password and does nothing with the answer: Cancel, a wrong password,
# the right one, the on-screen keyboard, and an app that goes while it asks.
# Then an account made for the test, which is not an administrator, logs in at
# the screen and changes the time zone in Settings with the owner's password.
# At the end the account and its home folder are removed, and the time zone is
# put back.
#
# The session is saved in build/out/device/. No password is in it but the
# test account's, which goes with the account.
set -eu

usage='usage: tests/device/password.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/password-$stamp.log
person=mfruit-test-person
action=org.freedesktop.systemd1.reload-daemon
made=
zone=
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) say "PASS: $2" ;;
	*) say "FAIL: not $2" ;;
	esac
}

wait_for_owner() {
	printf '%s\nPress Return here when done. ' "$1"
	read -r _ </dev/tty
}

# What a user's shell has logged about passwords since a time.
shell_log() {
	# shellcheck disable=SC2029 # expands here on purpose
	ssh "$host" "journalctl _UID=\$(id -u $1) -b --no-pager -o cat --since '$2'" 2>/dev/null | grep 'password: ' || true
}

# In seconds: the test changes the time zone, and with it what a clock time means.
now() { ssh "$host" 'date +@%s'; }

current_zone() { ssh "$host" 'readlink /etc/localtime' | sed 's|.*/zoneinfo/||'; }

# Asks polkit for the action, as an app of the owner's desktop: 0 allowed, 1
# not, 3 the prompt was put away.
check() {
	status=0
	# shellcheck disable=SC2016,SC2029 # $$ expands on the Pi, $action here
	ssh "$host" "systemd-run --user --quiet --collect --wait --pipe --expand-environment=no \
		sh -c 'pkcheck --action-id $action --process \$\$ --allow-user-interaction'" >>"$log" 2>&1 || status=$?
}

expect_status() {
	if [ "$status" = "$1" ]; then
		say "PASS: $2"
	else
		say "FAIL: $2: pkcheck ended with $status, not $1"
	fi
}

clean_up() {
	trap - EXIT INT TERM
	[ -n "$made" ] || return 0
	say "== Removing $person and putting the time zone back"
	say "Type your password if sudo asks for it."
	# shellcheck disable=SC2029
	run "sudo sh -c 'loginctl terminate-user $person 2>/dev/null; sleep 2; userdel --remove $person;
		timedatectl set-timezone $zone; sync'" || true
	# shellcheck disable=SC2029
	if ssh "$host" "id $person" >/dev/null 2>&1; then
		say "FAIL: $person is still there: on the Pi, sudo userdel --remove $person"
	else
		say "PASS: $person is gone"
	fi
}
trap clean_up EXIT
trap 'exit 1' INT TERM

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -q "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names && sync"
	wait_for_owner "On the Pi, log out and log in again as yourself, for the new shell."
fi

for wanted in mfruitos-shell:0.21 mfruitos-system:0.5 mfruitos-settings:0.13; do
	package=${wanted%:*}
	# shellcheck disable=SC2029
	version=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null || true)
	# shellcheck disable=SC2029
	if [ -n "$version" ] && ssh "$host" "dpkg --compare-versions $version ge ${wanted#*:}"; then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package ${wanted#*:} or later is not installed (${version:-none})"
		exit 1
	fi
done
if ssh "$host" 'id -nG | tr " " "\n" | grep -qx sudo'; then
	say "PASS: $host is an administrator (in the group sudo)"
else
	say "FAIL: $host is not in the group sudo: use an administrator's account"
	exit 1
fi
# shellcheck disable=SC2016 # expands on the Pi
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
owner=$(ssh "$host" id -un)
if shell_log "$owner" today | grep -q 'polkit asks here for session'; then
	say "PASS: the shell is polkit's agent"
else
	say "FAIL: the shell is not polkit's agent: log out and in again, for the new shell"
	shell_log "$owner" today | tail -n 5 | tee -a "$log"
	exit 1
fi

say "== The prompt, on the owner's desktop"
echo "On the Pi, a prompt asks for your password. Press Escape."
check
expect_status 3 "Escape puts the prompt away"
ask "Did the screen dim, with a box in the middle that asked for your password and showed your name?" \
	"the prompt shows"
echo "It asks again. This time click Cancel."
check
expect_status 3 "Cancel puts the prompt away"
echo "It asks again. Type a wrong password and press Return; then the right one."
check
expect_status 0 "the right password is let in after a wrong one"
ask "Did it say the first one did not work, and let you type again?" "a wrong password can be typed again"

say "== With the on-screen keyboard"
echo "It asks again. Open the on-screen keyboard with its button in the status bar, look where the"
echo "box is, then press Cancel."
check
expect_status 3 "Cancel puts the prompt away with the keyboard up"
ask "Was the box in full sight above the on-screen keyboard?" "the prompt makes room for the keyboard"

say "== An app that goes while it asks"
# shellcheck disable=SC2016,SC2029
ssh "$host" "systemd-run --user --quiet --collect --expand-environment=no --unit=mfruit-password-device-test \
	sh -c 'pkcheck --action-id $action --process \$\$ --allow-user-interaction'" >>"$log" 2>&1 || true
echo "A prompt is up on the Pi. Do not touch it: in a few seconds it should go by itself."
sleep 6
ssh "$host" systemctl --user stop mfruit-password-device-test 2>/dev/null || true
sleep 1
ask "Did the prompt go away by itself?" "the prompt goes with the app that asked"

say "== Someone who is not an administrator"
# shellcheck disable=SC2029
if ssh "$host" "id $person" >/dev/null 2>&1; then
	say "FAIL: there is a $person on the Pi already, which this test did not make: remove it first"
	exit 1
fi
zone=$(current_zone)
secret=$(tr -dc 'a-km-z2-9' </dev/urandom | head -c 10)
made=yes
say "Type your password if sudo asks for it."
# The groups that the first user of Raspberry Pi OS has, but for the
# administrators' (sudo, adm).
run "sudo sh -c 'useradd --create-home --shell /bin/bash --comment \"Test Person\" \
	--groups audio,video,render,input,plugdev,users $person && echo $person:$secret | chpasswd'"
cat <<END

On the Pi:
  1. Log out, and log in as Test Person ($person) with the password  $secret
  2. Open Settings, Date & Time, Time Zone, and choose another zone.
     A prompt asks for an administrator's password. Press Cancel.
  3. Choose another zone again. Type a wrong password, then yours.
Stay logged in until this says so.
END
since=$(now)
wait_for_owner ""
said=$(shell_log "$person" "$since")
echo "$said" >>"$log"
if echo "$said" | grep -q 'password: not given for org.mfruitos.system1.set-timezone'; then
	say "PASS: Cancel refuses"
else
	say "FAIL: the shell did not log a prompt that was put away"
fi
if echo "$said" | grep -q 'password: given for org.mfruitos.system1.set-timezone'; then
	say "PASS: an administrator's password is let in"
else
	say "FAIL: the shell did not log a password that was let in"
fi
new=$(current_zone)
if [ "$new" != "$zone" ]; then
	say "PASS: the time zone changed from $zone to $new"
else
	say "FAIL: the time zone is still $zone"
fi
ask "Did the prompt show your name, not Test Person's?" "the prompt wants an administrator's password"
ask "After Cancel, did Settings say nothing, and keep the old zone?" "Cancel is quiet in Settings"
wait_for_owner "On the Pi, log out, and log in as yourself again."

clean_up
if [ "$(current_zone)" = "$zone" ]; then
	say "PASS: the time zone is $zone again"
else
	say "FAIL: the time zone is $(current_zone), and was $zone"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

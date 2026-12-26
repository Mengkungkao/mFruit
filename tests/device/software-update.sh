#!/bin/sh
# Device test for the Software Update page of mfruitos-settings, with the
# owner at the Pi's screen. Over SSH, as the person logged in to the mFruit OS
# desktop on the Pi:
#
#   tests/device/software-update.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-settings 0.10, or
# later; it brings packagekit): sudo on the Pi asks for the password of that
# user; type it when asked.
#
# IT INSTALLS EVERY UPDATE THERE IS, as "sudo apt full-upgrade" would, with
# the owner's word on the page, and restarts the Pi if they need it. Leave the
# Pi's power on until it is done. While mfruitos-settings and the packages it
# needs are not in the published archive, look at what the page says it would
# remove before saying yes.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/software-update.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/software-update-$stamp.log
unit=mfruit-settings-software-update-test
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

# What a command on the Pi prints, without a terminal.
on_pi() {
	# shellcheck disable=SC2029 # expands here on purpose
	ssh -o ConnectTimeout=5 "$host" "$@" 2>/dev/null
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

app_log() { on_pi "journalctl --user-unit=$unit --boot --no-pager -o short-monotonic"; }

# How many packages apt would install or update now.
waiting() { on_pi "apt-get -s full-upgrade | grep -c '^Inst '" || true; }

desktop_runs() { on_pi "pgrep -u $person -x labwc" >/dev/null; }

open_page() {
	on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
		systemd-run --user --quiet --collect --unit=$unit \
		--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings software-update" || true
	sleep 4
	if [ "$(on_pi "systemctl --user is-active $unit")" = active ]; then
		say "PASS: Settings is running"
	else
		say "FAIL: Settings is not running"
		app_log | tail -n 20 | tee -a "$log"
		exit 1
	fi
}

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
	run "sudo apt-get install -y$names"
	# The Pi may be switched off without shutting down.
	on_pi sync
fi

for need in mfruitos-settings:0.10 packagekit:1.3; do
	package=${need%:*}
	version=$(on_pi "dpkg-query -W -f '\${Version}' $package") || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
if desktop_runs; then
	say "PASS: $person is logged in to the desktop"
else
	say "FAIL: $person is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
on_pi 'df -h / | tail -n 1' | tee -a "$log"

say "== Looking for updates"
boot=$(on_pi cat /proc/sys/kernel/random/boot_id)
open_page
tries=0
until app_log | grep -qE 'updates: (SoftwareUpdates::UpToDate|[0-9]+ to install)'; do
	tries=$((tries + 1))
	if [ $tries -ge 40 ]; then
		say "FAIL: it is still looking after 2 minutes"
		app_log | tail -n 20 | tee -a "$log"
		exit 1
	fi
	sleep 3
done
found=$(app_log | sed -n 's/.*updates: \([0-9]*\) to install, \([0-9]*\) to remove.*/\1 \2/p' | tail -n 1)
count=${found% *}
say "INFO: the page found ${count:-0} to install and ${found#* } to remove; apt counts $(waiting)"

if [ -z "$found" ]; then
	ask "Does the page say that mFruit OS is up to date?" "up to date"
	say "INFO: there was nothing to install, so installing is not tested"
else
	ask "Does the page say $count updates, with a list and the size of the download?" "the updates are listed"
	wait_for_owner "Read what it would remove, if anything. If that is not fine, stop this test with Ctrl+C.
Otherwise tap Update Now. When the bar moves, close Settings, wait a moment, and come back here."
	open_page
	ask "Did the page come back with the installation still going (or just finished)?" "it is picked up again"
	say "Waiting for the installation (up to 40 minutes). Leave the Pi's power on."
	tries=0
	until app_log | grep -qE 'updates: (installed|SoftwareUpdates::UpToDate)'; do
		tries=$((tries + 1))
		if [ $tries -ge 240 ]; then
			say "FAIL: it is still installing"
			exit 1
		fi
		sleep 10
	done
	sleep 5
	on_pi sync
	left=$(waiting)
	if [ "${left:-1}" = 0 ]; then say "PASS: apt has nothing left to update"; else say "FAIL: apt counts $left still to update"; fi
	if on_pi 'dpkg --audit' | tee -a "$log" | grep -q .; then
		say "FAIL: some packages are not installed properly"
	else
		say "PASS: every package is installed properly"
	fi
	if on_pi "ls /run/user/\$(id -u)/mfruit-settings-restart-for-updates" >/dev/null; then
		wait_for_owner "Save what is open on the Pi. Then tap Restart Now at the bottom of the page, and Restart."
		say "Waiting for the Pi to come back (up to 4 minutes)."
		tries=0
		while [ $tries -lt 48 ]; do
			now=$(on_pi cat /proc/sys/kernel/random/boot_id) || now=
			[ -n "$now" ] && [ "$now" != "$boot" ] && break
			tries=$((tries + 1))
			sleep 5
		done
		if [ $tries -lt 48 ]; then say "PASS: the Pi restarted"; else say "FAIL: the Pi did not come back"; exit 1; fi
		run 'uname -r'
		wait_for_owner "Log in on the Pi's screen, if it asks."
		if desktop_runs; then say "PASS: the desktop runs"; else say "FAIL: the desktop does not run"; fi
		open_page
		sleep 5
		ask "Does the page say that mFruit OS is up to date, with no bar at the bottom?" "up to date after the restart"
	else
		say "INFO: nothing that was installed needs a restart"
	fi
fi

if app_log | tee -a "$log" | grep -qE '\.qml:[0-9]+'; then
	say "FAIL: QML warnings in the log"
else
	say "PASS: no QML warnings"
fi
on_pi "journalctl --boot --unit=packagekit --no-pager | tail -n 30" >>"$log" || true
on_pi "systemctl --user stop $unit" || true
on_pi sync

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

#!/bin/sh
# Device test for mfruitos-store: mFruit Store on a Pi's screen, with the owner
# there. Over SSH, as the person logged in to the mFruit OS desktop on the Pi:
#
#   tests/device/mfruit-store.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-store,
# mfruitos-core and mfruitos-system 0.12 or later): sudo on the Pi asks for the
# password of that user; type it when asked. The Pi needs the internet.
#
# It asks the owner to install VLC in mFruit Store while something else has
# apt's lock for a minute, to open it, and to remove it. VLC must not be installed
# before. What came along with it stays, as mFruit Store clears nothing out:
# "sudo apt autoremove" shows it, and removes it. Leave the Pi's power on.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/mfruit-store.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/mfruit-store-$stamp.log
unit=mfruit-store-test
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

# The log of mFruit Store that this run opened, and of systemd about it. The
# unit has the same name each time, so its log has the earlier runs too.
app_log() { on_pi "journalctl --boot --no-pager -o short-monotonic _SYSTEMD_INVOCATION_ID=$run_id + USER_INVOCATION_ID=$run_id"; }

# Waits until mFruit Store's log has a line: <pattern> <seconds> <what it means>.
wait_for_log() {
	tries=0
	until app_log | grep -qE "$1"; do
		tries=$((tries + 1))
		if [ $((tries * 3)) -ge "$2" ]; then
			say "FAIL: not after $2 seconds: $3"
			app_log | tail -n 30 | tee -a "$log"
			return 1
		fi
		sleep 3
	done
	say "PASS: $3"
}

installed() { [ "$(on_pi "dpkg-query -W -f '\${db:Status-Status}' $1")" = installed ]; }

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

for need in mfruitos-store:0.1 mfruitos-core:0.1 mfruitos-system:0.12 packagekit:1.3; do
	package=${need%:*}
	version=$(on_pi "dpkg-query -W -f '\${Version}' $package") || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
if on_pi "pgrep -u $person -x labwc" >/dev/null; then
	say "PASS: $person is logged in to the desktop"
else
	say "FAIL: $person is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
# For a transaction that is not there: PackageKit itself would say so.
if on_pi "busctl --system call org.freedesktop.PackageKit /1_none org.freedesktop.PackageKit.Transaction \
	SetHints as 1 background=false 2>&1" | grep -q 'Access denied'; then
	say "PASS: only root may give PackageKit hints"
else
	say "FAIL: $person may give PackageKit hints, by which a program can become root"
	exit 1
fi
if installed vlc; then
	say "FAIL: VLC is installed already: this test installs it. Remove it, and run this again"
	exit 1
fi
on_pi 'df -h / | tail -n 1' | tee -a "$log"

say "== The list"
on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-store
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv='QT_LOGGING_RULES=mfruit.store.debug=true;mfruit.packagekit.debug=true' mfruit-store" || true
run_id=$(on_pi "systemctl --user show -P InvocationID $unit") || run_id=
if [ -z "$run_id" ]; then
	say "FAIL: mFruit Store did not start"
	exit 1
fi
wait_for_log 'catalogue: [0-9]{4,} apps' 300 "mFruit Store has a list of over a thousand apps" || exit 1
app_log | grep -oE 'catalogue: .*' | tail -n 1 | tee -a "$log"
ask "Is mFruit Store on the screen, with the apps that are installed at the top, most with their icons?" "the list shows"
wait_for_owner "Type vlc in mFruit Store, and open VLC. Do NOT tap Install yet: the next step says when."
wait_for_log 'package: vlc .*Available version' 60 "VLC's page knows its version" || exit 1
app_log | grep -oE 'package: vlc .*Available version.*' | tail -n 1 | tee -a "$log"

say "== Waiting for another installation, and installing"
on_pi 'cat >mfruit-hold-lock.py' <<'EOF'
# Holds the lock that apt and dpkg have while they install, for a minute.
import fcntl
import time

with open("/var/lib/dpkg/lock-frontend", "a") as lock:
    fcntl.lockf(lock, fcntl.LOCK_EX)
    time.sleep(60)
EOF
if installed vlc || app_log | grep -qE 'package: vlc SoftwarePackage::(Preparing|Downloading|Installing)'; then
	say "FAIL: Install was tapped already, before there was anything to wait for. Remove VLC, and run this again"
	exit 1
fi
say "Something else takes apt's lock for a minute: type the Pi's password if it asks."
run 'sudo setsid --fork python3 ./mfruit-hold-lock.py </dev/null >/dev/null 2>&1; sleep 1; rm mfruit-hold-lock.py'
wait_for_owner "Tap Install now, at once."
wait_for_log 'package: vlc SoftwarePackage::Waiting' 30 "it waits for the lock" || exit 1
ask "Did the page say \"Waiting for another update to finish\"?" "it says that it waits"
ask "Did it install without asking for a password?" "no password was wanted"
wait_for_log 'package: vlc .*Installed version' 900 "it went on by itself and installed VLC" || exit 1
on_pi sync
if installed vlc; then say "PASS: dpkg has VLC installed"; else say "FAIL: dpkg does not have VLC installed"; fi

say "== Opening it"
wait_for_owner "Tap Open. When VLC is there, play something if you like, and close it."
ask "Did VLC open?" "VLC opens from mFruit Store"
ask "Is VLC on the home screen too?" "VLC is on the home screen"

say "== Removing it"
wait_for_owner "Go back to mFruit Store. At the bottom of VLC's page tap Remove VLC, and then Remove."
tries=0
while installed vlc; do
	tries=$((tries + 1))
	if [ $tries -ge 40 ]; then
		say "FAIL: VLC is still installed after 2 minutes"
		break
	fi
	sleep 3
done
installed vlc || say "PASS: dpkg has VLC removed"
ask "Did it ask before it removed VLC?" "it asks first"
ask "Is VLC gone from the home screen, and does its page have Install again?" "VLC is gone"

say "== What stays"
for package in mfruitos-shell mfruitos-session mfruitos-system mfruitos-store; do
	if installed "$package"; then say "PASS: $package is still installed"; else say "FAIL: $package is gone"; fi
done
wait_for_owner "Look for Chromium in mFruit Store, and open its page."
ask "Does it say \"Comes with mFruit OS\", with no Remove?" "what the desktop needs cannot be removed"
if on_pi 'dpkg --audit' | tee -a "$log" | grep -q .; then
	say "FAIL: some packages are not installed properly"
else
	say "PASS: every package is installed properly"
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

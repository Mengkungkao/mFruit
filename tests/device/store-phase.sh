#!/bin/sh
# Phase check of the App Store prompt, on a real Raspberry Pi 4B: install,
# open, update, roll back and remove the sample app Hello, and install, open,
# update and remove a Debian package (Galculator), all from mFruit Store. Over
# SSH, as the person logged in to the mFruit OS desktop on the Pi:
#
#   tests/device/store-phase.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-store 0.12 and
# mfruitos-apps 0.5 or later): sudo on the Pi asks for the password of that
# user; type it when asked. The Pi needs the internet. It takes about 10
# minutes. Leave the Pi's power on. It uses no pins and no board.
#
# For something to update, the script puts an older version of each there:
# Hello 0.9, from this repository, and the same Galculator with a lower
# version number. mFruit Store then has to bring the newest again. A Debian
# package has no version before to go back to: the archive has only one.
#
# Hello and Galculator must not be installed before, and are gone afterwards;
# only the folder with Hello's data stays, as it does for every app.
#
# The result goes into docs/testing/store.md. The session is saved in
# build/out/device/.
set -eu

usage='usage: tests/device/store-phase.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/store-phase-$stamp.log
unit=mfruit-store-phase-test
hello=org.mfruitos.Hello
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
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

# The version that is there, or nothing; "?" when the Pi does not answer.
version_of() {
	case $1 in
	hello) found=$(on_pi mfruit-app list) && echo "$found" | sed -n "s/^$hello  *\([^ ]*\) .*/\1/p" || echo '?' ;;
	*)
		# shellcheck disable=SC2016 # dpkg-query expands them
		found=$(on_pi "dpkg-query -W -f '\${db:Status-Status} \${Version}' $1 || true") || found='installed ?'
		echo "$found" | sed -n 's/^installed //p'
		;;
	esac
}

# Waits up to 5 minutes until the version of <hello or a package> is <version,
# or nothing>: <words>.
wait_for_version() {
	tries=0
	until [ "$(version_of "$1")" = "$2" ]; do
		tries=$((tries + 1))
		if [ $tries -ge 100 ]; then
			say "FAIL: not after 5 minutes: $3 (there is: $(version_of "$1"))"
			return 1
		fi
		sleep 3
	done
	say "PASS: $3"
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

for need in mfruitos-store:0.12 mfruitos-apps:0.5 mfruitos-system:0.12 packagekit:1.3; do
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
for app in hello galculator; do
	if [ -n "$(version_of $app)" ]; then
		say "FAIL: $app is installed already: this test installs it. Remove it in mFruit Store, and run this again"
		exit 1
	fi
done

on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-store
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv='QT_LOGGING_RULES=mfruit.store.debug=true;mfruit.packagekit.debug=true' mfruit-store" || true
run_id=$(on_pi "systemctl --user show -P InvocationID $unit") || run_id=
if [ -z "$run_id" ]; then
	say "FAIL: mFruit Store did not start"
	exit 1
fi
wait_for_log 'catalogue: [0-9]{4,} apps' 300 "mFruit Store has its list" || exit 1
newest=$(on_pi mfruit-app available --json | python3 -c '
import json, sys
print(next(a["version"] for a in json.load(sys.stdin)["apps"] if a["id"] == sys.argv[1]))' "$hello") || newest=
if [ -z "$newest" ]; then
	say "FAIL: Hello is not in the catalogue, or the Pi has no internet"
	exit 1
fi

debian=$(on_pi apt-cache policy galculator | sed -n 's/^ *Candidate: //p')
if [ -z "$debian" ]; then
	say "FAIL: the Pi's package lists do not have Galculator: run sudo apt update there"
	exit 1
fi

say "== 1. The sample app: install and open"
wait_for_owner "In mFruit Store on the Pi, look for Hello, open its page, and tap Install."
wait_for_version hello "$newest" "Hello $newest is installed" || exit 1
wait_for_owner "Tap Open. When Hello is there, close it again."
ask "Did Hello open?" "Hello opens from mFruit Store"

say "== 2. The sample app: remove"
wait_for_owner "At the bottom of Hello's page tap Remove Hello, and then Remove."
wait_for_version hello "" "Hello is removed" || exit 1

say "== 3. The sample app: update"
"$top/platform/apps/example/pack.sh" "$work" 0.9
on_pi 'cat >hello-0.9.mfruitapp' <"$work/hello-0.9.mfruitapp"
on_pi 'mfruit-app install --yes hello-0.9.mfruitapp; rm hello-0.9.mfruitapp' >>"$log" || true
wait_for_version hello 0.9 "an older Hello, 0.9, is there" || exit 1
wait_for_owner "Go back from Hello's page, and open it again. Tap Update."
wait_for_version hello "$newest" "Hello is updated to $newest" || exit 1

say "== 4. The sample app: go back"
wait_for_owner "At the bottom of Hello's page tap Go Back to Version 0.9, and then Go Back."
wait_for_version hello 0.9 "Hello is at 0.9 again" || exit 1
ask "Did it ask before it went back, and does the page offer Update now?" "it asks first, and offers the newer one"
wait_for_owner "Tap Open. When Hello is there, close it again."
ask "Did Hello open?" "the version before opens"
wait_for_owner "Tap Remove Hello, and then Remove."
wait_for_version hello "" "Hello is removed again" || exit 1

say "== 5. A Debian package: install and open"
wait_for_owner "Look for Galculator in mFruit Store, open its page, and tap Install."
wait_for_version galculator "$debian" "Galculator $debian is installed" || exit 1
wait_for_owner "Tap Open. When Galculator is there, close it again."
ask "Did Galculator open?" "Galculator opens from mFruit Store"

say "== 6. A Debian package: update"
say "The script puts the same Galculator there with a lower version number: type the Pi's password if it asks."
# shellcheck disable=SC2016 # expands on the Pi
run 'set -e; d=$(mktemp -d); cd "$d"; apt-get download -q galculator; dpkg-deb -R galculator_*.deb old
	sed -i "s/^Version: .*/Version: 0~mfruit-phase-test/" old/DEBIAN/control
	dpkg-deb --root-owner-group -b old old.deb >/dev/null; sudo dpkg -i old.deb; cd; rm -r "$d"'
wait_for_version galculator 0~mfruit-phase-test "an older Galculator is there" || exit 1
wait_for_owner "In mFruit Store open Updates, check for updates, and tap Update beside Galculator."
wait_for_version galculator "$debian" "Galculator is updated to $debian" || exit 1

say "== 7. A Debian package: remove"
wait_for_owner "Open Galculator's page, tap Remove Galculator, and then Remove."
wait_for_version galculator "" "Galculator is removed" || exit 1

say "== After it"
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
on_pi "systemctl --user stop $unit" || true
on_pi sync

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

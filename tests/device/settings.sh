#!/bin/sh
# Device test for mfruitos-settings: the Settings app on a Pi's screen, with
# the owner at it. Over SSH, as the person logged in to the mFruit OS
# desktop on the Pi:
#
#   tests/device/settings.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-theme 0.9 or later
# and mfruitos-settings): sudo on the Pi asks for the password of that user;
# type it when asked. Otherwise mfruitos-settings must be installed already.
#
# The test starts Settings on the Pi's screen with its debug messages on,
# asks the owner to search and open pages with the keyboard and the mouse, to
# make the window narrow and wide and, on a touch screen, to swipe back, and
# reads what the app did, and how long each page took to show, from the
# journal. The owner answers whether it looked right. The screen must be wide
# enough for the list and a page side by side, as one of 1920 by 1080 is.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/settings.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/settings-$stamp.log
unit=mfruit-settings-device-test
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

# What the app has logged since it started.
app_log() {
	# shellcheck disable=SC2029 # $unit expands here on purpose
	ssh "$host" "journalctl --user-unit=$unit -b --no-pager -o cat" 2>/dev/null
}

expect() {
	if app_log | grep -qF "$1"; then
		say "PASS: $2"
	else
		say "FAIL: $2: the app did not log \"$1\""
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
fi

# shellcheck disable=SC2016 # expands on the Pi
if ! version=$(ssh "$host" 'dpkg-query -W -f "\${Version}" mfruitos-settings' 2>/dev/null); then
	say "FAIL: mfruitos-settings is not installed"
	exit 1
fi
say "PASS: mfruitos-settings $version is installed"
# shellcheck disable=SC2016 # expands on the Pi
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
# --list needs no screen.
if ssh "$host" mfruit-settings --list | grep -q '^raspberry-pi/i2c	I2C$'; then
	say "PASS: mfruit-settings --list over SSH"
else
	say "FAIL: mfruit-settings --list over SSH"
fi

say "== On the home screen"
ask "Is Settings (a grey gear) in the Settings folder on the Pi's home screen?" \
	"the home screen has Settings"

say "== Settings on the screen"
# In the systemd user manager, which has the session's Wayland display, as
# an app from the home screen gets.
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings; systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings" 2>&1 | tee -a "$log"
sleep 3
# shellcheck disable=SC2029
if [ "$(ssh "$host" "systemctl --user is-active $unit")" = active ]; then
	say "PASS: Settings is running"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi
ask "Is the Settings window open, with the list of pages and a search field on the left, and General beside it?" \
	"the list and a page show side by side"
expect "window: " "it chose a size for the screen"
ask "Is it a window in the middle of the screen, with the dock in sight under it? (On a small screen it fills it.)" \
	"Settings opens as a window"

say "== One window"
wait_for_owner "On the Pi: press Super+D for the home screen, and open Settings from there."
expect 'window: opened again, at ""' "opened again, it is the same Settings"
ask "Did the same window come back?" "the window comes back from the home screen"
ssh "$host" mfruit-settings about 2>&1 | tee -a "$log"
sleep 1
expect "showing about" "opened again at a page, it goes there"
# shellcheck disable=SC2016 # expands on the Pi
open=$(ssh "$host" 'pgrep -u "$(id -u)" -xc mfruit-settings' || true)
if [ "$open" = 1 ]; then
	say "PASS: there is one Settings"
else
	say "FAIL: $open Settings are running"
fi

wait_for_owner "On the Pi, with the keyboard: press Ctrl+F, type i2c and press Return."
expect 'search "i2c": 1 found: raspberry-pi/i2c' "search finds I2C as it is typed"
expect "showing raspberry-pi at i2c" "Return opens the Raspberry Pi page at I2C"
ask "Did the Raspberry Pi page show beside the list, with I2C picked out?" "search opens a page at a setting"

wait_for_owner "On the Pi: clear the search field (its x), then click every page in the list, one after another."
for page in wifi bluetooth general appearance display lock-screen sound raspberry-pi; do
	expect "showing $page" "a click shows $page"
done
ask "Did each page show at once in the place of the one before, smoothly, its row marked in the list?" \
	"one click from page to page"
say "== How long the pages took to show"
app_log | grep -oE "showed [a-z-]+ after [0-9]+ ms" | tee -a "$log"

wait_for_owner "On the Pi: click General, then About in it, then < General at the top, and the same with Software Update, Storage and Date & Time."
for page in about software-update storage datetime; do
	expect "showing $page" "General opens $page"
done
ask "Did each page open in the same place, with < General to go back to the short list?" \
	"the pages in General open over it"
ask "Did Storage open at once, with a coloured bar, and fill in the sizes after a moment?" \
	"Storage counts what uses the space"

wait_for_owner "Click Sound. Then drag the window's right edge to the left until it is narrow."
ask "Is it one column now, still with Sound's page, and < Settings at its top left?" "narrow, the page stays"
wait_for_owner "Click < Settings, then click Display."
expect "showing the list" "the back button goes to the list"
ask "Did Sound slide out to the right, and Display slide in from there?" "narrow, pages slide in and out"
wait_for_owner "Drag the right edge back to make the window wide."
ask "Is the list on the left again, with Display beside it?" "wide again, the page stays"

wait_for_owner "Type something that is not a setting, such as xyzzy, look at the window, then clear the field."
expect 'search "xyzzy": 0 found' "search finds nothing for nonsense"
ask 'Did it say No Results for “xyzzy”?' "an empty search says so"

printf 'Does the Pi have a touch screen? [y/N] '
read -r touch </dev/tty
case $touch in
y | Y | yes)
	wait_for_owner "Make the window narrow, go to the list, tap Display, then swipe from the window's left edge to the right."
	expect "showing display" "a tap opens a page"
	ask "Did the page follow your finger and go back to the list?" "a swipe from the edge goes back"
	;;
*) say "SKIP: no touch screen, so no swipe" ;;
esac

say "== The app's log"
app_log | tail -n 30 | tee -a "$log"
# shellcheck disable=SC2029
ssh "$host" "systemctl --user stop $unit" 2>/dev/null || true
if app_log | grep -E '\.qml:[0-9]+' | tee -a "$log" | grep -q .; then
	say "FAIL: QML warnings in the app's log"
else
	say "PASS: no QML warnings"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

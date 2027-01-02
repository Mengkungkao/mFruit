#!/bin/sh
# Device test for the Display page of mfruitos-settings: the screen of a Pi,
# with the owner at it. Over SSH, as the person logged in to the mFruit OS
# desktop on the Pi:
#
#   tests/device/display.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-settings 0.6 and
# mfruitos-session 0.10, or later): sudo on the Pi asks for the password of
# that user; type it when asked.
#
# The test opens Settings at its Display page on the Pi's screen, with its
# debug messages on. It asks the owner to change the scale, to try a
# resolution and leave the question alone until the screen goes back, to keep
# one, to try a rotation and go back, and then to log out and in, after which
# the screen must be as it was kept. It reads what the compositor (labwc) says
# of the screen from the app's messages in the journal, and what is kept from
# ~/.config/mfruitos/displays.conf. At the end the owner puts the screen back.
#
# If the screen ever stays black: wait 20 seconds. If that does not help,
# over SSH: rm ~/.config/mfruitos/displays.conf, and restart the Pi.
#
# The session is saved in build/out/device/; it has the names of the screens.
set -eu

usage='usage: tests/device/display.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/display-$stamp.log
unit=mfruit-settings-display-test
service=mfruitos-displays.service
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

yes_or_no() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) return 0 ;;
	*) return 1 ;;
	esac
}

ask() { if yes_or_no "$1"; then say "PASS: $2"; else say "FAIL: not $2"; fi; }

wait_for_owner() {
	printf '%s\nPress Return here when done. ' "$1"
	read -r _ </dev/tty
}

# What the app has logged since this test began.
app_log() {
	# shellcheck disable=SC2029 # $unit and $since expand here on purpose
	ssh "$host" "journalctl --user-unit=$unit --since=@$since --no-pager -o short-iso-precise" 2>/dev/null
}

# How often the app has logged "$1".
count() { app_log | grep -cF "$1" || true; }

# Waits up to $3 seconds for the app to have logged "$1" more than $2 times.
wait_for_more() {
	tries=$3
	while [ "$tries" -gt 0 ]; do
		[ "$(count "$1")" -gt "$2" ] && return 0
		sleep 1
		tries=$((tries - 1))
	done
	return 1
}

# The screens as labwc has them, one line each:
# "HDMI-A-1 1920 × 1080 60 Hz 100% Standard".
screens() {
	app_log | sed -n 's/.*mfruit\.settings: display: \([^ ]* [0-9]* × [0-9]* .*\)/\1/p' |
		awk '{ last[$1] = $0 } END { for (name in last) print last[name] }' | sort
}

kept() { ssh "$host" 'cat ~/.config/mfruitos/displays.conf' 2>/dev/null || true; }

is_active() {
	# shellcheck disable=SC2029 # $1 expands here on purpose
	[ "$(ssh "$host" "systemctl --user is-active $1" 2>/dev/null)" = active ]
}

desktop() {
	# shellcheck disable=SC2016 # expands on the Pi
	ssh "$host" 'pgrep -u "$(id -u)" -x labwc' 2>/dev/null || true
}

open_settings() {
	# shellcheck disable=SC2029 # $unit expands here on purpose
	ssh "$host" "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
		systemd-run --user --quiet --collect --unit=$unit \
		--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings display" 2>&1 | tee -a "$log"
	sleep 4
	if is_active "$unit"; then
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
since=$(ssh "$host" date +%s)

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -q "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
	# run has the exit status of tee, not of apt.
	for deb in "$@"; do
		package=$(dpkg-deb -f "$deb" Package)
		wanted=$(dpkg-deb -f "$deb" Version)
		# shellcheck disable=SC2029 # $package expands here on purpose
		installed=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null) || installed=no
		if [ "$installed" != "$wanted" ]; then
			say "FAIL: $package $wanted did not install (the Pi has: $installed); apt says why above"
			exit 1
		fi
	done
	# The Pi may be switched off without shutting down.
	ssh "$host" sync
	say "PASS: installed"
fi

for need in mfruitos-settings:0.6 mfruitos-session:0.10; do
	package=${need%:*}
	# shellcheck disable=SC2029 # $package expands here on purpose
	version=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null) || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "INFO: $package $version"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
labwc=$(desktop)
if [ -n "$labwc" ]; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
if [ -n "$(kept)" ]; then
	say "INFO: kept from before:"
	kept | tee -a "$log"
fi

say "== Settings at its Display page"
open_settings
start=$(screens)
say "INFO: labwc has: $start"
if [ -z "$start" ]; then
	say "FAIL: the app sees no screen"
	exit 1
fi
ask "Is there a group for each screen, by its name, with Resolution, Refresh Rate, Scale and Rotation as they are?" \
	"the page shows the screens as they are"

say "== The scale"
saved=$(count "display: saved in")
wait_for_owner "On the Pi: tap Scale and choose 125%."
if screens | grep -qF " 125% "; then say "PASS: labwc has the scale at 125%"; else say "FAIL: labwc has: $(screens)"; fi
if wait_for_more "display: saved in" "$saved" 5; then say "PASS: it is kept at once"; else say "FAIL: it was not kept"; fi
if is_active "$service"; then
	say "PASS: kanshi runs with what is kept ($service)"
else
	say "FAIL: $service does not run"
	# shellcheck disable=SC2029 # $service expands here on purpose
	ssh "$host" "systemctl --user status --no-pager $service" 2>&1 | tee -a "$log" || true
fi
ask "Is everything a little larger, with the status bar, the dock and Settings in their places?" \
	"the desktop is right at 125%"

say "== A resolution nobody keeps"
before=$(screens)
file=$(kept)
asked=$(count "display: asking about resolution")
back=$(count "display: back to how it was")
wait_for_owner "On the Pi: tap Resolution and choose another, such as 1024 × 768. When it asks whether to keep it, touch nothing: come back here at once."
if [ "$(count "display: asking about resolution")" -gt "$asked" ]; then
	say "PASS: it asked whether to keep the resolution"
else
	say "FAIL: it did not ask whether to keep the resolution"
fi
echo "Waiting up to 30 seconds for the screen to go back by itself."
if wait_for_more "display: back to how it was" "$back" 30 && [ "$(screens)" = "$before" ]; then
	say "PASS: with no answer the screen went back by itself"
else
	say "FAIL: the screen did not go back: labwc has $(screens)"
fi
if [ "$(kept)" = "$file" ]; then say "PASS: nothing of it was kept"; else say "FAIL: it was kept unasked"; fi
ask "Did the picture change, count down, and come back as it was?" "the owner saw it go back"

say "== A resolution that is kept"
saved=$(count "display: saved in")
wait_for_owner "On the Pi: choose that resolution again, and click Keep."
if [ "$(screens)" != "$before" ]; then say "PASS: labwc has: $(screens)"; else say "FAIL: the resolution is the same"; fi
if wait_for_more "display: saved in" "$saved" 5; then say "PASS: it is kept"; else say "FAIL: it was not kept"; fi
ask "Does the desktop fit the screen, with the status bar, the dock and Settings in their places?" \
	"the desktop is right at that resolution"

say "== A rotation, and Go Back"
before=$(screens)
file=$(kept)
back=$(count "display: back to how it was")
wait_for_owner "On the Pi: tap Rotation and choose 180°. The picture turns upside down: click Go Back, or press Escape."
if [ "$(count "display: asking about rotation")" -gt 0 ]; then
	say "PASS: it asked whether to keep the rotation"
else
	say "FAIL: it did not ask whether to keep the rotation"
fi
if wait_for_more "display: back to how it was" "$back" 5 && [ "$(screens)" = "$before" ] && [ "$(kept)" = "$file" ]; then
	say "PASS: Go Back turned the screen back, and nothing was kept"
else
	say "FAIL: labwc has $(screens)"
fi

say "== The next login"
before=$(screens)
say "INFO: kept:"
kept | tee -a "$log"
ssh "$host" sync
echo "The login screen has the screen's own resolution: that is as it should be."
wait_for_owner "On the Pi: log out (Control Centre, Power, Log Out) and log in again."
again=$(desktop)
if [ -n "$again" ] && [ "$again" != "$labwc" ]; then
	say "PASS: logged in again"
else
	say "FAIL: not logged in again"
fi
open_settings
if [ "$(screens)" = "$before" ]; then
	say "PASS: the screen is as it was kept: $(screens)"
else
	say "FAIL: the screen is not as it was kept: $(screens), not $before"
fi
# shellcheck disable=SC2029 # $service expands here on purpose
ssh "$host" "systemctl --user status --no-pager $service; journalctl --user-unit=$service --since=@$since --no-pager" \
	>>"$log" 2>&1 || true

say "== Putting it back"
wait_for_owner "On the Pi: choose the resolution marked Recommended and click Keep, then the scale you like (it was: $start)."
say "INFO: labwc has: $(screens)"
if [ "$(screens)" = "$start" ]; then
	say "PASS: the screen is as it was before the test"
else
	yes_or_no "Is the screen as you want it?" || say "FAIL: the screen is not as the owner wants it"
fi
ssh "$host" sync

say "== The app's log"
app_log >>"$log"
say "INFO: $(app_log | wc -l) lines, saved with the session"
# shellcheck disable=SC2029 # $unit expands here on purpose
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

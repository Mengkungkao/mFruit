#!/bin/sh
# Device test for the Date & Time page of mfruitos-settings: the clock of a
# Pi, with the owner at its screen. Over SSH, as the person logged in to the
# mFruit OS desktop on the Pi, who is an administrator (in the group sudo):
#
#   tests/device/datetime.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-system 0.2,
# mfruitos-shell 0.19 and mfruitos-settings 0.8, or later): sudo on the Pi
# asks for the password of that user; type it when asked. The shell is
# started again then: apps that are open stay open.
#
# The test opens Settings at its Date & Time page on the Pi's screen, with its
# debug messages on, and asks the owner to choose another time zone, 12 and
# 24 hours, and the time by hand, then to let the clock set itself again. What
# was chosen is read with timedatectl and from GNOME's settings (dconf). No
# administrator's password may be asked for: the owner is at the screen. At
# the end all of it is put back as it was.
#
# The clock of the Pi is an hour wrong for a moment. The session is saved in
# build/out/device/.
set -eu

usage='usage: tests/device/datetime.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/datetime-$stamp.log
unit=mfruit-settings-datetime-test
shell=mfruit-shell.service
system='org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Settings'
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

# What the app has logged since this test began. By the monotonic clock: the
# other one is changed on the way.
app_log() {
	# shellcheck disable=SC2029 # $unit expands here on purpose
	ssh "$host" "journalctl --user-unit=$unit --boot --no-pager -o short-monotonic" 2>/dev/null
}

# Not from systemd-timedated, which gives the time zone it read when it
# started until it exits, half a minute after it was last asked.
zone() { ssh "$host" "readlink /etc/localtime | sed 's,.*/zoneinfo/,,'" 2>/dev/null; }

# A property of systemd-timedated: NTP, NTPSynchronized.
timedated() {
	# shellcheck disable=SC2029 # $1 expands here on purpose
	ssh "$host" "timedatectl show --property=$1 --value" 2>/dev/null
}

clock_format() { ssh "$host" 'dconf read /org/gnome/desktop/interface/clock-format' 2>/dev/null || true; }

# check <what it is> <what it must be> <words>
check() {
	if [ "$1" = "$2" ]; then say "PASS: $3"; else say "FAIL: not $3: it is ${1:-nothing}, not $2"; fi
}

is_active() {
	# shellcheck disable=SC2029 # $1 expands here on purpose
	[ "$(ssh "$host" "systemctl --user is-active $1" 2>/dev/null)" = active ]
}

# How many minutes the Pi's clock is ahead of this computer's.
ahead() { echo $((($(ssh "$host" date +%s) - $(date +%s) + 30) / 60)); }

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r; ls /sys/class/rtc'

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -q "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
	# The Pi may be switched off without shutting down.
	ssh "$host" sync
fi

for need in mfruitos-system:0.2 mfruitos-shell:0.19 mfruitos-settings:0.8; do
	package=${need%:*}
	# shellcheck disable=SC2029 # $package expands here on purpose
	version=$(ssh "$host" "dpkg-query -W -f '\${Version}' $package" 2>/dev/null) || version=
	if [ -n "$version" ] && dpkg --compare-versions "$version" ge "${need#*:}"; then
		say "PASS: $package $version is installed"
	else
		say "FAIL: $package ${need#*:} or later is needed (the Pi has: ${version:-none})"
		exit 1
	fi
done
# shellcheck disable=SC2016 # expands on the Pi
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null 2>&1; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi

say "== As it is now"
was_zone=$(zone)
was_ntp=$(timedated NTP)
was_format=$(clock_format)
say "INFO: $was_zone, network time $was_ntp (set: $(timedated NTPSynchronized)), format ${was_format:-the region\'s}"

if [ $# -gt 0 ]; then
	say "== The new shell"
	run "systemctl --user restart $shell"
	sleep 6
	if is_active "$shell"; then say "PASS: the shell runs"; else say "FAIL: the shell does not run"; fi
fi

say "== Settings at its Date & Time page"
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings datetime" 2>&1 | tee -a "$log"
sleep 4
if is_active "$unit"; then
	say "PASS: Settings is running"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi
ask "Does the page show the right date and time, large, and the time zone you are in?" "the page shows the time"

say "== The time zone"
wait_for_owner "On the Pi: tap Time Zone, type india and choose Kolkata. Watch the clock in the status bar."
check "$(zone)" Asia/Kolkata "the time zone is Kolkata's"
ask "Did the status bar's clock change at once, with no password asked for?" "the status bar follows the time zone"

say "== 12 and 24 hours"
wait_for_owner "Turn 24-Hour Time on, or off if it was on."
after=$(clock_format)
case $after in
"'12h'" | "'24h'") say "PASS: the format chosen is $after" ;;
*) say "FAIL: the format is ${after:-not set}" ;;
esac
ask "Did the status bar's clock change with it, at once?" "the status bar follows the format"

say "== By hand"
wait_for_owner "Turn Set Automatically off."
check "$(timedated NTP)" no "the clock no longer sets itself"
ask "Does the page say a time set by hand is lost when the Pi is switched off? (A Pi 4 has no clock of its own.)" \
	"the page warns that the time is lost"
wait_for_owner "Tap Time, put the hour one later with the button above it, and tap Set."
minutes=$(ahead)
if [ "$minutes" -ge 57 ] && [ "$minutes" -le 61 ]; then
	say "PASS: the Pi's clock is an hour ahead ($minutes minutes)"
else
	say "FAIL: the Pi's clock is $minutes minutes ahead, not an hour"
fi
ask "Did the status bar's clock go an hour on, at once?" "the status bar follows the clock"

say "== From the network again"
wait_for_owner "Turn Set Automatically on, and wait until the page says Set from the network (up to a minute)."
check "$(timedated NTP)" yes "the clock sets itself"
check "$(timedated NTPSynchronized)" yes "the network's time was taken"
minutes=$(ahead)
check "$minutes" 0 "the Pi's clock is right again"

say "== Putting it back"
wait_for_owner "Tap Time Zone and choose your own again ($was_zone)."
check "$(zone)" "$was_zone" "the time zone is as it was"
if [ -n "$was_format" ]; then
	# shellcheck disable=SC2029 # expands here on purpose
	ssh "$host" "dconf write /org/gnome/desktop/interface/clock-format \"$was_format\""
else
	ssh "$host" 'dconf reset /org/gnome/desktop/interface/clock-format'
fi
if [ "$was_ntp" = no ]; then
	run "busctl --system call $system Set sv networkTime b false" || true
fi
ssh "$host" sync

say "== The logs"
app_log >>"$log"
# shellcheck disable=SC2029 # $shell expands here on purpose
shell_log() { ssh "$host" "journalctl --user-unit=$shell --boot --no-pager -o short-monotonic | tail -n 200" 2>/dev/null; }
shell_log >>"$log"
run 'journalctl -u mfruitos-system.service --boot --no-pager -o short-monotonic | tail -n 20' || true
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user stop $unit" 2>/dev/null || true
if { app_log; shell_log; } | grep -E '\.qml:[0-9]+' | grep -q .; then
	say "FAIL: QML warnings in the logs"
else
	say "PASS: no QML warnings"
fi

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

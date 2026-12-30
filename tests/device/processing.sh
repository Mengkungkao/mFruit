#!/bin/sh
# Device test for mfruitos-processing: Processing on a Pi's screen, with the
# owner there. Over SSH, as the person logged in to the mFruit OS desktop on
# the Pi:
#
#   tests/device/processing.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first: sudo on the Pi asks for the
# password of that user; type it when asked.
#
# It compares what Processing found with the Pi's own files, measures what
# Processing itself takes while it is looked at and while it is minimised, and
# asks the owner to quit the file manager in it, and to force one to quit that
# hangs (this script stops it). Close the file manager before.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/processing.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/processing-$stamp.log
unit=mfruit-processing-test
mkdir -p "$(dirname "$log")"

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -o IPQoS=none -t "$host" "$@" 2>&1 | tee -a "$log"
}

# What a command on the Pi prints, without a terminal.
on_pi() {
	# shellcheck disable=SC2029 # expands here on purpose
	ssh -o IPQoS=none -o ConnectTimeout=10 "$host" "$@" 2>/dev/null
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

app_log() { on_pi "journalctl --boot --no-pager -o short-monotonic _SYSTEMD_INVOCATION_ID=$run_id + USER_INVOCATION_ID=$run_id"; }

# Waits until Processing's log has a line: <pattern> <seconds> <what it means>.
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

# What Processing takes of one core, in percent, over 30 seconds.
cost() {
	# shellcheck disable=SC2016 # expands on the Pi
	on_pi 'pid=$(pgrep -u "$(id -u)" -x mfruit-processi) || exit 1
		used() { sed "s/.*) //" "/proc/$pid/stat" | cut -d" " -f12,13 | tr " " "+"; }
		before=$(($(used))); sleep 30; after=$(($(used)))
		echo $(((after - before) * 100 / 30 / $(getconf CLK_TCK)))'
}

file_manager() { on_pi "pgrep -u $person -x pcmanfm" >/dev/null; }

open_file_manager() {
	on_pi 'busctl --user call org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps Launch s pcmanfm.desktop' >/dev/null
	sleep 4
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
run 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r'

if [ $# -gt 0 ]; then
	say "== Installing $*"
	scp -o IPQoS=none -q "$@" "$host:"
	names=
	for deb in "$@"; do
		names="$names ./$(basename "$deb")"
	done
	run "sudo apt-get install -y$names"
	# The Pi may be switched off without shutting down.
	on_pi sync
fi

version=$(on_pi "dpkg-query -W -f '\${Version}' mfruitos-processing") || version=
if [ -z "$version" ]; then
	say "FAIL: mfruitos-processing is not installed"
	exit 1
fi
say "PASS: mfruitos-processing $version is installed"
if ! on_pi "pgrep -u $person -x labwc" >/dev/null; then
	say "FAIL: $person is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
if file_manager; then
	say "FAIL: the file manager is open: this test opens and ends it. Close it, and run this again"
	exit 1
fi

say "== What is running"
open_file_manager
on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-processi
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.processing.debug=true mfruit-processing" || true
run_id=$(on_pi "systemctl --user show -P InvocationID $unit") || run_id=
if [ -z "$run_id" ]; then
	say "FAIL: Processing did not start"
	exit 1
fi
wait_for_log 'windows: listed by the compositor' 15 "it knows which windows are open" || exit 1
wait_for_log 'list: .*PCMan File Manager' 15 "the file manager is among the apps" || exit 1
app_log | grep -oE 'list: .*' | tail -n 1 | tee -a "$log"
ask "Is Processing on the screen, with four figures at the top and a line for each app that is open, with its icon?" "the apps are listed"
say "The Pi says: $(on_pi "free -m | awk '/^Mem/ {print \$3 \" MB in use of \" \$2}'"), $(on_pi 'cat /sys/class/thermal/thermal_zone0/temp') thousandths of a degree"
ask "Are Memory and Temperature about that?" "the figures are the Pi's"
ask "Click Everything: are the services there, with names you can understand, and System or You beside them?" "the services are listed"
ask "Type wi in the search field: is Wi-Fi found? Clear the field and click Apps again." "the search finds a service"
ask "Click Memory above the list, twice: do the lines change their order?" "a heading orders the list"
ask "Move the pointer over a line at the top: does the figure say what it was then?" "the lines can be read"

say "== What it takes itself"
say "Leave the Pi alone for a minute."
visible=$(cost) || visible=100
say "While it is looked at: $visible% of one core"
if [ "$visible" -le 10 ]; then say "PASS: at most 10% of one core"; else say "FAIL: more than 10% of one core"; fi
wait_for_owner "Minimise Processing with the first button at the right of its title bar."
wait_for_log 'resting' 10 "it stops looking while it is minimised" || true
resting=$(cost) || resting=100
say "While it is minimised: $resting% of one core"
if [ "$resting" -le 1 ]; then say "PASS: it rests"; else say "FAIL: it does not rest"; fi

say "== Quit"
wait_for_owner "Open Processing again from the dock, click the file manager's line and then Quit."
wait_for_log 'quit pcmanfm\.desktop with [1-9][0-9]* windows' 10 "it asked the file manager's window to close" || true
sleep 3
if file_manager; then say "FAIL: the file manager still runs"; else say "PASS: the file manager has ended"; fi
ask "Did its line go away by itself, and the details too?" "what ended leaves the list"

say "== Force Quit"
open_file_manager
on_pi "pkill -STOP -u $person -x pcmanfm" || true
say "The file manager is open again, and hangs: this script stopped it."
wait_for_owner "Go to Processing, click the file manager's line and then Quit. Wait a few seconds."
if file_manager; then say "PASS: it hangs, so Quit alone does not end it"; else say "FAIL: it ended, and did not hang"; fi
wait_for_owner "Click Force Quit, and Force Quit again in the question."
sleep 2
if file_manager; then say "FAIL: the file manager still runs"; else say "PASS: Force Quit ended it"; fi
file_manager && on_pi "pkill -KILL -u $person -x pcmanfm"

ask "Click a service of the system in Everything, such as Wi-Fi: does it say that it cannot be quit here?" "the system's services are safe"
session=$(on_pi "dpkg-query -W -f '\${Version}' mfruitos-session") || session=0
if dpkg --compare-versions "$session" ge 0.13; then
	ask "Close Processing and press Ctrl+Shift+Esc: does it open?" "the shortcut opens it"
else
	say "SKIP: Ctrl+Shift+Esc needs mfruitos-session 0.13 (the Pi has $session)"
fi

if app_log | tee -a "$log" | grep -qE '\.qml:[0-9]+'; then
	say "FAIL: QML warnings in the log"
else
	say "PASS: no QML warnings"
fi
on_pi "systemctl --user stop $unit" || true

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

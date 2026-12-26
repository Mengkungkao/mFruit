#!/bin/sh
# Device test for the About page of mfruitos-settings: what it says of the Pi,
# and changing its name, with the owner at its screen. Over SSH, as the person
# logged in to the mFruit OS desktop on the Pi, who is an administrator (in the
# group sudo):
#
#   tests/device/about.sh <user>@<address> [<.deb> ...]
#
# Give the Pi's IP address, not its name: the test changes the name for a
# moment. The .deb files, if given, are installed first (mfruitos-system 0.4
# and mfruitos-settings 0.11, or later): sudo on the Pi asks for the password
# of that user; type it when asked.
#
# The test compares what mfruitos-system says of the power supply and heat with
# Raspberry Pi's own vcgencmd, opens Settings at its About page on the Pi's
# screen, with its debug messages on, and asks the owner to compare it with what
# the Pi says over SSH, to give the Pi another name and to give it the old one
# back. The Pi is not restarted.
#
# The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/about.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
person=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/about-$stamp.log
unit=mfruit-settings-about-test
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

# check <what it is> <what it must be> <words>
check() {
	if [ "$1" = "$2" ]; then say "PASS: $3"; else say "FAIL: not $3: it is ${1:-nothing}, not $2"; fi
}

name() { on_pi cat /etc/hostname; }

app_log() { on_pi "journalctl --user-unit=$unit --boot --no-pager -o short-monotonic"; }

power() {
	on_pi "busctl --system $1 org.mfruitos.System1 /org/mfruitos/System1 org.mfruitos.System1.Power $2"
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

for need in mfruitos-system:0.4 mfruitos-settings:0.11; do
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

say "== Power and heat"
flags=$(on_pi vcgencmd get_throttled)
flags=${flags#throttled=}
answer=$(power call GetThrottled) || answer=
check "$answer" "u $((flags))" "mfruitos-system gives the firmware's flags, $flags"

say "== What the page must say"
was=$(name)
# shellcheck disable=SC2016 # expands on the Pi
run 'echo "Name         $(cat /etc/hostname)"
	echo "Model        $(tr -d "\0" </proc/device-tree/model)"
	echo "Memory       a little more than $(($(sed -n "s/^MemTotal: *\([0-9]*\) kB/\1/p" /proc/meminfo) / 1024)) MB"
	echo "Version      $(. /etc/os-release; echo "$VERSION")"
	echo "Kernel       $(uname -r)"
	echo "Temperature  about $(($(cat /sys/class/thermal/thermal_zone0/temp) / 1000)) degrees"'
case $((flags & 0xf)):$((flags >> 16 & 0xf)) in
0:0) say "Throttling   None" ;;
0:*) say "Throttling   Earlier, and why" ;;
*) say "Throttling   Now, and why" ;;
esac

on_pi "systemctl --user stop $unit 2>/dev/null; systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings
	systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings about" || true
sleep 4
if [ "$(on_pi "systemctl --user is-active $unit")" = active ]; then
	say "PASS: Settings is running"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi
ask "Does the About page on the Pi's screen say all of that?" "the page says what the Pi says"
ask "Watch the temperature for half a minute: does it change now and then, by a degree or so?" "the temperature is live"

say "== The name"
wait_for_owner "On the Pi: tap Name, type $was-test and tap Save."
check "$(name)" "$was-test" "the new name is in /etc/hostname"
check "$(power get-property RestartNeeded)" 'as 1 "hostname"' "the name waits for a restart"
ask "Did a bar with Restart Now come up, naming the name, with no password asked for?" "the page offers to restart"
wait_for_owner "Do not restart. Tap Name again, type $was and tap Save."
check "$(name)" "$was" "the old name is back"
check "$(power get-property RestartNeeded)" 'as 0' "nothing waits for a restart"
ask "Did the bar go away?" "the page offers no restart"

if app_log | tee -a "$log" | grep -qE '\.qml:[0-9]+'; then
	say "FAIL: QML warnings in the log"
else
	say "PASS: no QML warnings"
fi
run 'journalctl -u mfruitos-system.service --boot --no-pager | tail -n 20' || true
on_pi "systemctl --user stop $unit" || true
on_pi sync

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

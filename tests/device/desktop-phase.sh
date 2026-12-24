#!/bin/sh
# Phase check of milestone 0.2, the desktop, on a real Raspberry Pi: log in,
# start five apps, switch between them and close them, without a terminal;
# the idle desktop takes under 5% of the CPU over 5 minutes; and the shell,
# killed, is back within 3 seconds with the apps still running. Over SSH,
# with a screen, a keyboard and a mouse on the Pi:
#
#   tests/device/desktop-phase.sh <user>@<address>
#
# It takes about 10 minutes, 5 of them hands off. Log in on the Pi's screen
# as <user> first. tests/device/session.sh asks about each part of the
# desktop; this one asks only what the milestone does. It changes nothing on
# the Pi but the shell it kills, which systemd starts again.
#
# The numbers go into docs/testing/desktop.md. Everything is saved in
# build/out/device/desktop-phase-<time>/.
set -eu

usage='usage: tests/device/desktop-phase.sh <user>@<address>'
host=${1:?$usage}
user=${host%@*}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
out=$top/build/out/device/desktop-phase-$stamp
log=$out/desktop-phase.log
mkdir -p "$out"
failed=0
# For how long the desktop is left alone, in seconds: the milestone's 5
# minutes. Shorter only to try the script itself.
idle=${MFRUIT_IDLE_SECONDS:-300}

say() { echo "$*" | tee -a "$log"; }
pass() { say "PASS: $*"; }
fail() {
	say "FAIL: $*"
	failed=1
}

on_pi() {
	echo "\$ $*" >>"$log"
	# shellcheck disable=SC2029 # the arguments are the command to run on the Pi
	ssh "$host" "$@" 2>>"$log"
}

ask() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	echo "$1 -> $answer" >>"$log"
	case $answer in y | Y | yes) return 0 ;; *) return 1 ;; esac
}

# The apps started from the shell: each is a systemd scope named for it. The
# on-screen keyboard is one too, but not an app the person opened.
apps() {
	on_pi "systemctl --user list-units --type=scope --state=running --no-legend 'app-mfruit-*' \
		| awk '{print \$1}' | sed 's/^app-mfruit-//; s/-[0-9a-f]*\.scope\$//'" \
		| { grep -vx squeekboard || true; } | sort
}

say "== The Pi"
# shellcheck disable=SC2016 # expands on the Pi
on_pi 'tr -d "\0" </proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r' | tee -a "$log"
# shellcheck disable=SC2016 # expands on the Pi
on_pi 'dpkg-query -W -f "\${Package} \${Version}\n" mfruitos-desktop mfruitos-desktop-theme mfruitos-greeter \
	mfruitos-session mfruitos-shell mfruitos-theme' | tee -a "$log" || {
	fail "the mFruit OS desktop is not installed (sudo apt install mfruitos-desktop)"
	exit 1
}
if [ "$(on_pi systemctl --user is-active mfruit-shell.service || true)" != active ]; then
	fail "$user is not logged in on the Pi's screen: log in there, and run this again"
	exit 1
fi
# A home folder's age says how fresh the image is.
say "home folder made $(on_pi stat -c %w "/home/$user" | cut -d. -f1)"
if ask "Did you log in on the login screen, without a terminal?"; then
	pass "login"
else
	fail "login"
fi

say "== Five apps"
before=$(apps)
if [ -n "$before" ]; then
	say "already open: $(echo "$before" | tr '\n' ' ')- close them first."
	i=0
	while [ -n "$(apps)" ] && [ $i -lt 90 ]; do
		sleep 2
		i=$((i + 1))
	done
fi
say "Start five different apps, from the dock, the home screen or search, and leave them open."
say "Waiting up to 5 minutes."
i=0
most=
while [ $i -lt 150 ]; do
	now=$(apps | sort -u)
	if [ "$(echo "$now" | grep -c .)" -gt "$(echo "$most" | grep -c .)" ]; then
		most=$now
		say "open: $(echo "$now" | tr '\n' ' ')"
	fi
	if [ "$(echo "$most" | grep -c .)" -ge 5 ]; then
		break
	fi
	sleep 2
	i=$((i + 1))
done
if [ "$(echo "$most" | grep -c .)" -ge 5 ]; then
	pass "five apps run: $(echo "$most" | tr '\n' ' ')"
else
	fail "only $(echo "$most" | grep -c .) app(s) ran at once"
fi
if ask "Switch between them with Alt+Tab, the dock and Super+Tab. Does each come to the front?"; then
	pass "switching between the apps"
else
	fail "switching between the apps"
fi

say "== The shell killed"
opened=$(apps | grep -c . || true)
for signal in TERM KILL; do
	result=$(on_pi sh -s -- "$signal" <<'EOF'
ms() { echo $(($(date +%s%N) / 1000000)); }
pid() { systemctl --user show mfruit-shell.service -p MainPID --value; }
before=$(pid)
since=$(date +%s.%N)
start=$(ms)
kill -s "$1" "$before"
back=-
while [ $(($(ms) - start)) -lt 10000 ]; do
	now=$(pid)
	if [ "$now" != "$before" ] && [ "$now" != 0 ] && [ "$(journalctl _PID="$now" --since "@$since" -o cat --no-pager |
		grep -cE "(background|status bar|dock) on ")" -ge 3 ]; then
		back=$(($(ms) - start))
		break
	fi
	sleep 0.05
done
echo "$back"
EOF
	)
	if [ "${result:--}" != - ] && [ "$result" -lt 3000 ]; then
		pass "after SIG$signal the desktop was back in $result ms"
	else
		fail "after SIG$signal the desktop was not back within 3 s"
	fi
	left=$(apps | grep -c . || true)
	if [ "$left" -eq "$opened" ]; then
		pass "all $opened apps survived"
	else
		fail "$((opened - left)) of $opened apps went with the shell"
	fi
	sleep 2
done
say "Close all five apps. Waiting up to 5 minutes."
i=0
while [ -n "$(apps)" ] && [ $i -lt 150 ]; do
	sleep 2
	i=$((i + 1))
done
if [ -z "$(apps)" ]; then
	pass "all apps closed"
else
	fail "still open: $(apps | tr '\n' ' ')"
fi

say "== Idle"
if ask "Now leave the Pi alone, with the desktop showing and no app open, until this says so. Ready?"; then
	sleep 10
	# One SSH command for all of it: a new login each time would count too.
	on_pi sh -s -- "$idle" "$user" >"$out/idle.txt" <<'EOF' || true
busy() { awk '/^cpu /{t = 0; for (i = 2; i <= 9; i++) t += $i; print t, t - $5 - $6}' /proc/stat; }
each() {
	for pid in $(pgrep -u "$1"); do
		awk '{ name = $0; sub(/^[^(]*\(/, "", name); sub(/\)[^)]*$/, "", name); gsub(/ /, "_", name)
			rest = $0; sub(/.*\) /, "", rest); split(rest, f, " "); print $1, name, f[12] + f[13] }' "/proc/$pid/stat" 2>/dev/null
	done
}
a=$(busy)
each "$2" >"/tmp/desktop-phase.$$"
sleep "$1"
b=$(busy)
echo "$a $b" | awk '{ printf "total %.2f\n", 100 * ($4 - $2) / ($3 - $1) }'
each "$2" | awk -v seconds="$1" -v hz="$(getconf CLK_TCK)" 'NR == FNR { had[$1] = $3; next }
	$1 in had { used = 100 * ($3 - had[$1]) / hz / seconds; if (used >= 0.05) printf "%s %.2f\n", $2, used }' \
	"/tmp/desktop-phase.$$" - | sort -k2 -rn
rm -f "/tmp/desktop-phase.$$"
echo "memory $(free -m | awk '/^Mem:/{print $3}') MB"
echo "throttled $(vcgencmd get_throttled 2>/dev/null | cut -d= -f2)"
EOF
	tee -a "$log" <"$out/idle.txt"
	total=$(awk '$1 == "total" { print $2 }' "$out/idle.txt")
	if [ -n "$total" ] && awk -v t="$total" 'BEGIN { exit !(t < 5) }'; then
		pass "the idle desktop took $total% of the CPU over $idle s (under 5%)"
	else
		fail "the idle desktop took ${total:-an unknown part}% of the CPU over $idle s (5% or more)"
	fi
	[ "$idle" -ge 300 ] || fail "$idle s is not the milestone's 5 minutes"
	say "You can use the Pi again."
else
	fail "the idle desktop was not measured"
fi

say "== Result"
if [ $failed -eq 0 ]; then
	say "PASS: milestone 0.2's phase check"
else
	say "FAIL: see $log"
fi
exit $failed

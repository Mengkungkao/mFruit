#!/bin/sh
# The Pi's part of tests/device/system.sh: run there, over SSH, from the
# folder it copies over (the state saved between steps is kept there too).
#
#   sh system-pi.sh read <dir>        read every setting, save the time zone
#                                     and I2C
#   sh system-pi.sh over-ssh <dir>    change the time zone from this terminal,
#                                     with polkit's agent for a terminal in it
#   sh system-pi.sh at-screen <dir>   as the person at the Pi's screen: put the
#                                     time zone back, turn I2C over and back
#   sh system-pi.sh as-person <dir>   the same change as over-ssh, by whoever
#                                     runs it (system.sh: someone who is not
#                                     an administrator)
#   sh system-pi.sh restore <dir>     as the person at the screen: put the
#                                     time zone back
#
# Prints PASS: and FAIL: lines; system.sh reads them.
set -u

step=${1:?usage: system-pi.sh read|over-ssh|at-screen|as-person|restore <dir>}
dir=${2:?usage: system-pi.sh read|over-ssh|at-screen|as-person|restore <dir>}
name=org.mfruitos.System1
object=/org/mfruitos/System1
settings=org.mfruitos.System1.Settings
power=org.mfruitos.System1.Power

pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; }

# A setting's value, as busctl shows it, without the type and the quotes.
get() {
	value=$(busctl --system call "$name" "$object" "$settings" Get s "$1") || return
	echo "$value" | sed -E 's/^v [a-z] //; s/^"(.*)"$/\1/'
}

restart_needed() {
	busctl --system get-property "$name" "$object" "$power" RestartNeeded
}

# A time zone that is not the one saved.
other_zone() {
	if [ "$(cat "$dir/timezone")" = Pacific/Auckland ]; then
		echo Australia/Sydney
	else
		echo Pacific/Auckland
	fi
}

# Set <name> <type> <value>, from the person's systemd user manager: polkit
# counts it as in their session at the screen. No password may be asked for.
at_screen_set() {
	systemd-run --user --wait --pipe --quiet --expand-environment=no -- \
		busctl --system --allow-interactive-authorization=no call "$name" "$object" "$settings" Set sv "$@"
}

# The time zone changed from this terminal: pkttyagent, polkit's agent for a
# terminal, registered for this shell, which then becomes busctl, so polkit
# finds the agent for busctl's process. Whoever types a password types it
# here.
with_agent_set() {
	zone=$1
	fifo=$(mktemp -u)
	agent=$(mktemp)
	mkfifo "$fifo"
	# pkttyagent asks on the terminal (/dev/tty), and its output must not
	# keep the reply's pipe open. Its pid is kept to stop it afterwards.
	# shellcheck disable=SC2016 # expands in the inner shell
	reply=$(sh -c '
		fifo=$1 agent=$2
		shift 2
		pkttyagent --process $$ --notify-fd 3 3>"$fifo" >/dev/null 2>/dev/tty &
		echo $! >"$agent"
		cat "$fifo" >/dev/null
		exec "$@"
	' sh "$fifo" "$agent" busctl --system --timeout=300 call "$name" "$object" "$settings" Set sv timezone s "$zone" 2>&1)
	status=$?
	kill "$(cat "$agent")" 2>/dev/null
	rm -f "$fifo" "$agent"
	if [ $status -eq 0 ]; then
		pass "Set timezone $zone answered: $reply"
	else
		fail "Set timezone $zone: $reply"
		return
	fi
	now=$(get timezone)
	if [ "$now" = "$zone" ]; then
		pass "the time zone is now $now"
	else
		fail "the time zone is $now, not $zone"
	fi
	if [ "$(readlink /etc/localtime)" = "/usr/share/zoneinfo/$zone" ]; then
		pass "/etc/localtime -> /usr/share/zoneinfo/$zone"
	else
		fail "/etc/localtime -> $(readlink /etc/localtime), not /usr/share/zoneinfo/$zone"
	fi
}

read_settings() {
	if all=$(busctl --system call "$name" "$object" "$settings" GetAll 2>&1); then
		echo "$all"
		case $all in
		*' 0') pass "GetAll read every setting" ;;
		*) fail "GetAll could not read every setting (the errors are at the end)" ;;
		esac
	else
		fail "GetAll: $all"
		return
	fi
	if [ "$(systemctl is-active mfruitos-system.service)" = active ]; then
		pass "D-Bus started mfruitos-system.service"
	else
		fail "mfruitos-system.service is not active: $(systemctl status mfruitos-system.service 2>&1 | head -5)"
	fi
	if ! get timezone >"$dir/timezone" || ! get i2c >"$dir/i2c"; then
		fail "Get: cannot read the time zone or I2C"
		return
	fi
	echo "saved: time zone $(cat "$dir/timezone"), I2C $(cat "$dir/i2c"), RestartNeeded $(restart_needed)"
	# Who polkit will count as at the screen.
	display=$(loginctl show-user "$(id -un)" -p Display --value 2>/dev/null)
	if [ -n "$display" ]; then
		echo "$(id -un)'s session at the screen: $display:" \
			"$(loginctl show-session "$display" -p Type -p Remote -p Active -p Seat | tr '\n' ' ')"
	else
		fail "logind has no session at the screen for $(id -un): log in on the Pi's screen"
	fi
}

at_screen() {
	saved=$(cat "$dir/timezone")
	if reply=$(at_screen_set timezone s "$saved" 2>&1); then
		pass "at the screen, an administrator changes the time zone with no password: $reply"
	else
		fail "at the screen, Set timezone $saved: $reply"
	fi
	now=$(get timezone)
	if [ "$now" = "$saved" ]; then
		pass "the time zone is back to $now"
	else
		fail "the time zone is $now, not $saved"
	fi

	# I2C over and back, with the real raspi-config: needs a restart, then
	# no longer does.
	was=$(cat "$dir/i2c")
	if [ "$was" = true ]; then other=false; else other=true; fi
	if reply=$(at_screen_set i2c b "$other" 2>&1); then
		case $reply in
		'b true') pass "Set i2c $other answered that the Pi needs a restart" ;;
		*) fail "Set i2c $other answered $reply, not b true" ;;
		esac
	else
		fail "Set i2c $other: $reply"
		return
	fi
	if [ "$(get i2c)" = "$other" ]; then
		pass "raspi-config reads I2C as $other"
	else
		fail "raspi-config reads I2C as $(get i2c), not $other"
	fi
	case $(restart_needed) in
	*'"i2c"'*) pass "RestartNeeded has i2c: $(restart_needed)" ;;
	*) fail "RestartNeeded has no i2c: $(restart_needed)" ;;
	esac
	if reply=$(at_screen_set i2c b "$was" 2>&1); then
		pass "Set i2c $was (back) answered: $reply"
	else
		fail "Set i2c $was (back): $reply"
	fi
	if [ "$(get i2c)" = "$was" ]; then
		pass "I2C is back to $was"
	else
		fail "I2C is $(get i2c), not back to $was"
	fi
	case $(restart_needed) in
	*'"i2c"'*) fail "RestartNeeded still has i2c, though I2C is as it started: $(restart_needed)" ;;
	*) pass "RestartNeeded has no i2c once I2C is back: $(restart_needed)" ;;
	esac
}

case $step in
read) read_settings ;;
over-ssh | as-person)
	echo "$(id -un) changes the time zone to $(other_zone):"
	with_agent_set "$(other_zone)"
	;;
at-screen) at_screen ;;
restore)
	saved=$(cat "$dir/timezone")
	if reply=$(at_screen_set timezone s "$saved" 2>&1) && [ "$(get timezone)" = "$saved" ]; then
		pass "the time zone is back to $saved"
	else
		fail "cannot put the time zone back to $saved ($reply): run sudo raspi-config nonint do_change_timezone $saved"
	fi
	;;
*)
	echo "usage: system-pi.sh read|over-ssh|at-screen|as-person|restore <dir>" >&2
	exit 2
	;;
esac

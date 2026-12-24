#!/bin/sh
# The Pi's part of tests/device/core.sh: run there, over SSH, as the person
# logged in to the mFruit OS desktop, with the real systemd user manager.
#
#   sh core-pi.sh start    list the apps, start the file manager
#   sh core-pi.sh finish   restart mfruitos-core, close the file manager,
#                          settings
#
# Prints PASS: and FAIL: lines; core.sh reads them.
set -u

pass() { echo "PASS: $*"; }
fail() { echo "FAIL: $*"; }

call() {
	busctl --user --json=short call org.mfruitos.Core1 /org/mfruitos/Core1 "$@"
}

running() {
	busctl --user --json=short get-property org.mfruitos.Core1 /org/mfruitos/Core1 org.mfruitos.Core1.Apps Running
}

app_units() {
	systemctl --user list-units --no-legend --plain --state=active 'app-mfruit-pcmanfm@*.service' |
		awk '{print $1}'
}

now_ms() {
	echo $(($(date +%s%N) / 1000000))
}

start() {
	began=$(now_ms)
	if apps=$(call org.mfruitos.Core1.Apps List 2>&1); then
		pass "busctl --user call ... Apps List answered in $(($(now_ms) - began)) ms"
	else
		fail "busctl --user call ... Apps List: $apps"
		return
	fi
	for id in pcmanfm.desktop chromium.desktop; do
		case $apps in
		*"\"$id\""*) pass "List has $id" ;;
		*) fail "List has no $id" ;;
		esac
	done
	case $apps in
	*'"pcmanfm-desktop-pref.desktop"'*) fail "List has PCManFM's Desktop Preferences, which mFruit OS hides" ;;
	*) pass "List leaves out what mFruit OS hides" ;;
	esac

	# D-Bus started it through systemd.
	if [ "$(systemctl --user is-active mfruitos-core.service)" = active ]; then
		pass "mfruitos-core.service is active"
	else
		fail "mfruitos-core.service is not active: $(systemctl --user status mfruitos-core.service 2>&1 | head -5)"
	fi
	if journalctl --user-unit=mfruitos-core.service -b --no-pager -o cat 2>/dev/null |
		grep -q 'starting apps as systemd services'; then
		pass "it starts apps as systemd services"
	else
		fail "its log does not say it starts apps as systemd services"
	fi

	began=$(now_ms)
	if ! reply=$(call org.mfruitos.Core1.Apps Launch s pcmanfm 2>&1); then
		fail "Launch pcmanfm: $reply"
		return
	fi
	pid=$(echo "$reply" | sed -n 's/.*"data":\[\([0-9]*\)\].*/\1/p')
	pass "Launch pcmanfm answered in $(($(now_ms) - began)) ms: PID $pid"
	unit=$(app_units)
	if [ -n "$unit" ] && grep -q "app.slice/$unit" "/proc/$pid/cgroup" 2>/dev/null; then
		pass "it runs in its own unit, $unit, in app.slice"
	else
		fail "PID $pid is not in an app-mfruit-pcmanfm@ unit: $(cat "/proc/$pid/cgroup" 2>&1)"
	fi
	if tr '\0' '\n' <"/proc/$pid/environ" 2>/dev/null | grep -q '^WAYLAND_DISPLAY='; then
		pass "it has the session's WAYLAND_DISPLAY, from systemd"
	else
		fail "it has no WAYLAND_DISPLAY"
	fi
	sleep 1
	case $(running) in
	*'"pcmanfm.desktop"'*) pass "Running lists pcmanfm.desktop" ;;
	*) fail "Running does not list pcmanfm.desktop: $(running)" ;;
	esac
}

finish() {
	unit=$(app_units)
	if [ -z "$unit" ]; then
		fail "the file manager's unit is gone"
		return
	fi
	# A new mfruitos-core finds the app that runs from systemd's units.
	systemctl --user stop mfruitos-core.service
	case $(running) in
	*'"pcmanfm.desktop"'*) pass "a new mfruitos-core finds pcmanfm.desktop running" ;;
	*) fail "a new mfruitos-core does not list pcmanfm.desktop: $(running)" ;;
	esac
	systemctl --user stop "$unit"
	sleep 1
	case $(running) in
	*'"data":[]'*) pass "closed, the file manager has left Running" ;;
	*) fail "Running after closing the file manager: $(running)" ;;
	esac

	file=${XDG_CONFIG_HOME:-$HOME/.config}/mfruitos/settings.conf
	if call org.mfruitos.Core1.Settings Set sv device-test.checked s "$(date -Iseconds)" >/dev/null &&
		grep -q '^checked=' "$file" && call org.mfruitos.Core1.Settings Reset s device-test.checked >/dev/null &&
		! grep -q '^checked=' "$file"; then
		pass "a setting is kept in $file and forgotten"
	else
		fail "Set or Reset did not change $file"
	fi
	sync
}

case ${1:-} in
start) start ;;
finish) finish ;;
*)
	echo "usage: core-pi.sh start|finish" >&2
	exit 2
	;;
esac

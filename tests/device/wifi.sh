#!/bin/sh
# Device test for the Wi-Fi page of mfruitos-settings: Wi-Fi on a Pi's
# screen, with the owner at it. Over SSH, as the person logged in to the
# mFruit OS desktop on the Pi:
#
#   tests/device/wifi.sh <user>@<address> [<.deb> ...]
#
# The .deb files, if given, are installed first (mfruitos-theme 0.10 or
# later, mfruitos-settings 0.2 or later and mfruitos-system, for the Wi-Fi
# country): sudo on the Pi asks for the password of that user; type it when
# asked.
#
# The test opens Settings at its Wi-Fi page on the Pi's screen, with its
# debug messages on, and asks the owner to look at the details of the network
# joined and turn its Auto-Join off and on (mfruitos-settings 0.14 or later),
# to turn Wi-Fi off and on, to join a network and to change the Wi-Fi country
# and put it back. It checks each change with NetworkManager (nmcli) and
# mfruitos-system (busctl) on the Pi, and reads what the app did from the
# journal. If this SSH session runs over Wi-Fi it says so first: turning Wi-Fi
# off or joining another network cuts it, and the test waits for the Pi to
# come back.
#
# The session is saved in build/out/device/; it has the names of the Wi-Fi
# networks the Pi joined.
set -eu

usage='usage: tests/device/wifi.sh <user>@<address> [<.deb> ...]'
host=${1:?$usage}
shift
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/wifi-$stamp.log
unit=mfruit-settings-wifi-test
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

yes_or_no() {
	printf '%s [y/N] ' "$1"
	read -r answer </dev/tty
	case $answer in
	y | Y | yes) return 0 ;;
	*) return 1 ;;
	esac
}

wait_for_owner() {
	printf '%s\nPress Return here when done. ' "$1"
	read -r _ </dev/tty
}

# Waits up to two minutes for the Pi to answer over SSH again.
wait_for_pi() {
	i=0
	while ! ssh -o ConnectTimeout=5 "$host" true 2>/dev/null; do
		i=$((i + 1))
		if [ $i -ge 24 ]; then
			say "FAIL: the Pi did not answer over SSH again"
			exit 1
		fi
		sleep 5
	done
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

# NetworkManager's word: the radio, and the Wi-Fi network joined.
radio() { ssh "$host" nmcli -t radio wifi 2>/dev/null; }
joined() { ssh "$host" "nmcli -t -f ACTIVE,SSID device wifi list --rescan no | sed -n 's/^yes://p'" 2>/dev/null; }
# Whether the network joined is joined by itself: yes or no.
auto_join() {
	# shellcheck disable=SC2016 # expands on the Pi
	ssh "$host" 'nmcli -g connection.autoconnect connection show uuid "$(nmcli -t -f UUID,TYPE connection show --active |
		sed -n "s/:802-11-wireless$//p" | head -n 1)"' 2>/dev/null
}
country() {
	ssh "$host" busctl --system call org.mfruitos.System1 /org/mfruitos/System1 \
		org.mfruitos.System1.Settings Get s wifiCountry 2>/dev/null | sed -n 's/^v s "\(.*\)"$/\1/p'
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
say "INFO: mfruitos-settings $version"
case $version in
0.1 | 0.1[!0-9]*)
	say "FAIL: mfruitos-settings $version has no Wi-Fi page: install 0.2 or later"
	exit 1
	;;
esac
# shellcheck disable=SC2016 # expands on the Pi
if ssh "$host" 'pgrep -u "$(id -u)" -x labwc' >/dev/null; then
	say "PASS: $host is logged in to the desktop"
else
	say "FAIL: $host is not logged in to the desktop: log in on the Pi's screen and run this again"
	exit 1
fi
if [ "$(ssh "$host" systemctl is-active NetworkManager)" = active ]; then
	say "PASS: NetworkManager runs"
else
	say "FAIL: NetworkManager does not run"
	exit 1
fi
# shellcheck disable=SC2016 # expands on the Pi
if ssh "$host" 'dpkg-query -W -f "\${Version}" mfruitos-system' >/dev/null 2>&1; then
	has_system=yes
	say "INFO: mfruitos-system is installed: the Wi-Fi country can be changed"
else
	has_system=no
	say "SKIP: mfruitos-system is not installed, so the Wi-Fi country cannot be changed"
fi

# The way this SSH session reaches the Pi.
# shellcheck disable=SC2016 # expands on the Pi
via=$(ssh "$host" 'ip route get "${SSH_CONNECTION%% *}" | sed -n "s/.* dev \([^ ]*\).*/\1/p"' 2>/dev/null || true)
say "INFO: this SSH session reaches the Pi over ${via:-an unknown interface}"
over_wifi=no
case $via in
wl*)
	over_wifi=yes
	say "NOTE: turning Wi-Fi off or joining another network cuts this SSH session; the test waits for it."
	;;
esac
start_radio=$(radio)
start_network=$(joined)
say "INFO: Wi-Fi is $start_radio, joined to ${start_network:-no network}"

say "== Settings at its Wi-Fi page"
# shellcheck disable=SC2029 # $unit expands here on purpose
ssh "$host" "systemctl --user reset-failed $unit 2>/dev/null; pkill -x mfruit-settings; systemd-run --user --quiet --collect --unit=$unit \
	--setenv=QT_LOGGING_RULES=mfruit.settings.debug=true mfruit-settings wifi" 2>&1 | tee -a "$log"
sleep 4
# shellcheck disable=SC2029
if [ "$(ssh "$host" "systemctl --user is-active $unit")" = active ]; then
	say "PASS: Settings is running"
else
	say "FAIL: Settings is not running"
	app_log | tail -n 20 | tee -a "$log"
	exit 1
fi
expect "showing wifi" "Settings opens at the Wi-Fi page"
expect "wifi: NetworkManager runs" "the page reaches NetworkManager"
expect "wifi: device /org/freedesktop/NetworkManager/Devices/" "the page finds the Wi-Fi device"
if [ -n "$start_network" ]; then
	expect "wifi: joined to $start_network" "the page knows the network joined"
	ask "Does the page show $start_network under Wi-Fi, with a checkmark, and the networks in range below?" \
		"the page shows the network joined and the others"
else
	ask "Does the page show the networks in range?" "the page shows the networks in range"
fi

say "== The details of the network joined"
if [ -z "$start_network" ]; then
	say "SKIP: no network is joined"
elif ! ssh "$host" dpkg --compare-versions "$version" ge 0.14; then
	say "SKIP: mfruitos-settings $version has no details of a network: install 0.14 or later"
else
	start_auto_join=$(auto_join)
	say "INFO: Auto-Join is ${start_auto_join:-unknown}"
	ask "Tap the (i) beside $start_network. Do its details open, with Auto-Join, an IP address, a router and Forget This \
Network?" "the (i) opens the network's details"
	wait_for_owner "Turn Auto-Join off there."
	if [ "$(auto_join)" = no ]; then say "PASS: NetworkManager has Auto-Join off"; else
		say "FAIL: Auto-Join is not off in NetworkManager"
	fi
	if [ "$(joined)" = "$start_network" ]; then say "PASS: still joined to $start_network"; else
		say "FAIL: no longer joined to $start_network"
	fi
	wait_for_owner "Turn Auto-Join on again, then tap Done."
	if [ "$(auto_join)" = yes ]; then say "PASS: NetworkManager has Auto-Join on"; else
		say "FAIL: Auto-Join is not on in NetworkManager"
	fi
	# The next step shows that the password was kept: Wi-Fi comes back by itself.
fi

say "== Wi-Fi off and on"
if [ $over_wifi = yes ]; then
	wait_for_owner "On the Pi: tap the Wi-Fi switch to turn Wi-Fi off, wait a few seconds, then turn it on again. \
This SSH session drops meanwhile."
	wait_for_pi
	expect "wifi: turning off" "the switch turns Wi-Fi off"
	expect "wifi: off" "NetworkManager turned Wi-Fi off"
	expect "wifi: turning on" "the switch turns Wi-Fi on again"
else
	wait_for_owner "On the Pi: tap the Wi-Fi switch to turn Wi-Fi off."
	expect "wifi: turning off" "the switch turns Wi-Fi off"
	if [ "$(radio)" = disabled ]; then say "PASS: NetworkManager has Wi-Fi off"; else say "FAIL: Wi-Fi is not off"; fi
	ask "Did the networks go from the page?" "the page shows Wi-Fi off"
	wait_for_owner "Tap the switch again to turn Wi-Fi on."
	expect "wifi: turning on" "the switch turns Wi-Fi on again"
fi
if [ "$(radio)" = enabled ]; then say "PASS: NetworkManager has Wi-Fi on"; else say "FAIL: Wi-Fi is not on"; fi
if [ -n "$start_network" ]; then
	i=0
	while [ "$(joined)" != "$start_network" ] && [ $i -lt 10 ]; do
		i=$((i + 1))
		sleep 3
	done
	if [ "$(joined)" = "$start_network" ]; then say "PASS: $start_network was joined again by itself"; else
		say "FAIL: $start_network was not joined again by itself"
	fi
fi

say "== Joining a network"
if yes_or_no "Join a network from Settings now (a phone's hotspot will do)? It cuts this SSH session if it runs over Wi-Fi."; then
	printf 'Its name, exactly as Settings shows it: '
	read -r target </dev/tty
	if [ $over_wifi = yes ]; then
		wait_for_owner "On the Pi: tap $target and type its password if asked. Once it is joined, tap \
${start_network:-the network you were on} to go back to it (it is known: no password). This SSH session drops meanwhile."
		wait_for_pi
		expect "wifi: joined $target" "Settings joined $target"
		expect "wifi: joined to $target" "the page showed $target as joined"
	else
		wait_for_owner "On the Pi: tap $target and type its password if asked."
		expect "wifi: joined $target" "Settings joined $target"
		if [ "$(joined)" = "$target" ]; then
			say "PASS: NetworkManager is joined to $target"
		else
			say "FAIL: NetworkManager is not joined to $target"
		fi
		ask "Is $target shown under Wi-Fi with a checkmark, and in Known Networks?" "the page shows $target joined"
		if [ -n "$start_network" ] && [ "$start_network" != "$target" ]; then
			wait_for_owner "Tap $start_network to go back to it (it is known: no password)."
		fi
	fi
	if app_log | grep -q "Only an administrator"; then
		say "NOTE: NetworkManager asked for an administrator: polkit has no agent on the desktop yet"
	fi
else
	say "SKIP: no network joined"
fi

say "== The Wi-Fi country"
if [ $has_system = yes ]; then
	before=$(country)
	say "INFO: the Wi-Fi country is ${before:-not set}"
	wait_for_owner "On the Pi: tap Wi-Fi Country, search for another country (New Zealand, or Australia if it is \
New Zealand) and tap it."
	after=$(country)
	if [ -n "$after" ] && [ "$after" != "$before" ]; then
		say "PASS: mfruitos-system has the Wi-Fi country $after"
	else
		say "FAIL: the Wi-Fi country did not change (${after:-not set})"
		app_log | grep -E "system: |Only an administrator" | tail -n 5 | tee -a "$log"
	fi
	if [ -n "$before" ]; then
		wait_for_owner "Put it back: tap Wi-Fi Country and choose the one it was ($before)."
		if [ "$(country)" = "$before" ]; then say "PASS: the Wi-Fi country is $before again"; else
			say "FAIL: the Wi-Fi country is not $before again"
		fi
	fi
	ask "Did the Wi-Fi Country row show the country you chose each time?" "the page shows the country"
else
	say "SKIP: the Wi-Fi country (no mfruitos-system)"
fi

say "== The app's log"
app_log | tail -n 40 | tee -a "$log"
# shellcheck disable=SC2029
ssh "$host" "systemctl --user stop $unit" 2>/dev/null || true
if app_log | grep -E '\.qml:[0-9]+' | tee -a "$log" | grep -q .; then
	say "FAIL: QML warnings in the app's log"
else
	say "PASS: no QML warnings"
fi
say "INFO: Wi-Fi is $(radio), joined to $(joined) (it was $start_radio, ${start_network:-no network})"

if grep -q '^FAIL: ' "$log"; then
	say "Some checks failed. The session is in $log"
	exit 1
fi
say "All checks passed. The session is in $log"

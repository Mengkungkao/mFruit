#!/bin/sh
# Device test for the mFruit OS image (the phase check of milestone 0.1): boot
# a Pi flashed with Raspberry Pi Imager several times and record each boot,
# over SSH. Run it from a computer next to the Pi, after the first boot, with
# SSH turned on in Imager's settings.
#
#   tests/device/image-boot.sh <user>@<address> [<boots>]
#
# <boots> is 5 by default. Each boot it records: the model, os-release and the
# login banner; whether the system is running with no failed unit; the first
# boot service's result and marks; whether cloud-init ran and the switch that
# turns it off after the first boot; vcgencmd get_throttled and the power check's
# log; Ethernet and Wi-Fi with their addresses and the Wi-Fi country; boot time
# from systemd-analyze; what listens on the network (avahi-daemon on 5353 and a
# port of its own, a DHCP client on 68 or 546, and SSH on 22, which Imager
# turned on: nothing else, docs/security/rules.md); and used memory after a
# minute idle. At the first boot it also looks for systemd's line "Failed to
# populate /etc with preset unit settings": the read-only root file system
# keeps systemd from turning on every unit (tests/image/first-boot.sh). Then
# it restarts the Pi with sudo (type the password when asked) and waits for
# SSH. Watch the screen: the splash and the mFruit OS login prompt should show
# every time.
#
# After the last boot it runs apt update and full-upgrade, and lists where
# each mfruitos-* package came from. The summary at the end is a table for
# docs/testing/baseline.md. The session is saved in build/out/device/.

# The commands in single quotes run on the Pi, and expand $ there.
# shellcheck disable=SC2016
set -eu

usage='usage: tests/device/image-boot.sh <user>@<address> [<boots>]'
host=${1:?$usage}
boots=${2:-5}
top=$(cd "$(dirname "$0")/../.." && pwd)
stamp=$(date +%Y%m%d-%H%M%S)
log=$top/build/out/device/image-boot-$stamp.log
mkdir -p "$(dirname "$log")"
rows=

say() { echo "$*" | tee -a "$log"; }

run() {
	echo "\$ $*" >>"$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

# Output only: no terminal, so no carriage returns.
out() {
	echo "\$ $*" >>"$log"
	# shellcheck disable=SC2029 # the commands are meant for the Pi's shell
	ssh "$host" "$@" 2>&1 | tee -a "$log"
}

wait_for_ssh() {
	for _ in $(seq 1 60); do
		if ssh -o ConnectTimeout=5 -o BatchMode=yes "$host" true 2>/dev/null; then
			return 0
		fi
		sleep 5
	done
	say "FAIL: $host did not come back after 5 minutes"
	exit 1
}

record() {
	n=$1
	say "== Boot $n"
	out 'cat /proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -r; cat /etc/issue' >/dev/null
	state=$(out 'systemctl is-system-running --wait' || true)
	failed=$(out 'systemctl --failed --plain --no-legend | wc -l')
	out 'systemctl show mfruitos-firstboot -p Result -p ConditionResult; ls -l /var/lib/mfruitos' >/dev/null
	out 'cloud-init status --long; systemctl show mfruitos-cloud-init-done -p ActiveState -p Result -p ConditionResult; journalctl -b -u mfruitos-cloud-init-done --no-pager -o cat; ls -l /etc/cloud/cloud-init.disabled' >/dev/null || true
	throttled=$(out 'vcgencmd get_throttled' | sed 's/^throttled=//')
	out 'journalctl -b -u mfruitos-power-check --no-pager -o cat' >/dev/null
	out 'ip -br addr; nmcli -t -f DEVICE,TYPE,STATE device; iw reg get | head -3' >/dev/null
	eth=$(out 'nmcli -t -f TYPE,STATE device | grep -c "^ethernet:connected$"' || true)
	wifi=$(out 'nmcli -t -f TYPE,STATE device | grep -c "^wifi:connected$"' || true)
	boot=$(out 'systemd-analyze' | sed -n 's/^Startup finished in .* = \(.*\)$/\1/p' | head -1)
	out 'systemd-analyze blame | head -10' >/dev/null
	listening=$(out 'ss -Htuln | awk "{ print \$1, \$5 }" | sort -u | tr "\n" " "')
	if [ "$n" = 1 ]; then
		out 'journalctl --no-pager -o short-monotonic -g "preset unit settings|Detected first boot"' >/dev/null || true
	fi
	say "Idle for a minute before reading memory"
	sleep 60
	used=$(out 'free -m | awk "/^Mem:/ { print \$3 }"')
	say "boot $n: $state, $failed failed units, startup $boot, used $used MiB, throttled $throttled, ethernet $eth, wifi $wifi"
	say "boot $n: listening on $listening"
	rows="$rows| $n | $boot | $used MiB | $throttled | $state, $failed failed | $eth | $wifi |
"
}

say "Log: $log"
wait_for_ssh
n=1
while :; do
	record "$n"
	[ "$n" -lt "$boots" ] || break
	say "Restarting the Pi: type the password for sudo if asked"
	run 'sudo systemctl reboot' || true
	sleep 30
	wait_for_ssh
	n=$((n + 1))
done

say "== Updates from the mFruit OS archive"
run 'sudo apt update && sudo apt full-upgrade -y'
out 'apt-cache policy $(dpkg-query -W -f "\${Package}\n" "mfruitos-*")' >/dev/null

say "== Summary for docs/testing/baseline.md"
say "| Boot | Startup (systemd-analyze) | Used memory, idle | get_throttled | State | Ethernet up | Wi-Fi up |"
say "|---|---|---|---|---|---|---|"
printf '%s' "$rows" | tee -a "$log"
say "Log: $log"

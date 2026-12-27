#!/bin/sh
# Boots the image's root file system with systemd in a container, twice, and
# checks mfruitos-firstboot at a real boot:
#
#   tests/image/first-boot.sh <Docker image made from the root file system>
#
# First boot: the service runs and succeeds before logins are allowed, the
# update check timer is on and waiting, the welcome mark is there. Second
# boot: the service does not run again and nothing changes; nothing listens on
# the network but avahi-daemon and a DHCP client. check-image.sh runs it. A
# container has no Raspberry Pi hardware and no boot partition (its line in
# fstab is left out), so Raspberry Pi's own first-boot setup only partly runs
# here: that the image reaches a login with and without Imager's settings is
# the device test.
set -eu

tag=${1:?usage: first-boot.sh <docker image>}
name=mfruitos-first-boot-$$
fail() {
	echo "first-boot: FAIL: $*" >&2
	docker exec "$name" systemctl --failed --no-pager >&2 || true
	docker exec "$name" systemctl list-jobs --no-pager >&2 || true
	docker exec "$name" journalctl -b --no-pager -n 80 >&2 || true
	exit 1
}
ok() { echo "check-image: ok: $*"; }
work=$(mktemp -d)
cleanup() {
	docker rm -f "$name" >/dev/null 2>&1 || true
	rm -rf "$work"
}
trap cleanup EXIT

in_box() { docker exec "$name" "$@"; }
prop() { in_box systemctl show -P "$2" "$1"; }

# Waits until systemd has dealt with the unit at this boot: run it, or
# skipped it for its condition.
wait_for() {
	i=0
	while [ $i -lt 180 ]; do
		if [ "$(prop "$1" ConditionTimestampMonotonic 2>/dev/null || echo 0)" != 0 ]; then
			case $(prop "$1" ActiveState) in
				activating | deactivating) ;;
				*) return 0 ;;
			esac
		fi
		sleep 1
		i=$((i + 1))
	done
	fail "systemd did not get to $1 within 3 minutes"
}

# systemd stops on SIGRTMIN+3, as at a shutdown.
docker create --name "$name" --privileged --cgroupns=host --stop-signal=SIGRTMIN+3 \
	-v /sys/fs/cgroup:/sys/fs/cgroup:rw --tmpfs /run --tmpfs /run/lock --tmpfs /tmp \
	"$tag" /usr/lib/systemd/systemd >/dev/null

# The container has the root file system only, so the boot partition's line
# in fstab is left out: otherwise systemd waits for that disk, times out and
# stops in emergency mode. The rest of fstab stays as the image has it.
docker cp "$name:/etc/fstab" "$work/fstab"
awk '$2 != "/boot/firmware"' "$work/fstab" >"$work/fstab.container"
grep -q '/boot/firmware' "$work/fstab" || fail "the image's fstab has no /boot/firmware line"
docker cp "$work/fstab.container" "$name:/etc/fstab"

# First boot.
docker start "$name" >/dev/null
wait_for mfruitos-firstboot.service
[ "$(prop mfruitos-firstboot.service ConditionResult)" = yes ] || fail "first boot: the service was skipped"
[ "$(prop mfruitos-firstboot.service Result)" = success ] || fail "first boot: $(prop mfruitos-firstboot.service Result)"
[ "$(prop mfruitos-firstboot.service ActiveState)" = active ] || fail "first boot: service not active"
done_at=$(prop mfruitos-firstboot.service ExecMainExitTimestampMonotonic)
wait_for systemd-user-sessions.service
sessions_at=$(prop systemd-user-sessions.service ExecMainStartTimestampMonotonic)
[ "$done_at" -le "$sessions_at" ] || fail "logins were allowed ($sessions_at) before first boot finished ($done_at)"
in_box test -e /var/lib/mfruitos/firstboot-done || fail "no /var/lib/mfruitos/firstboot-done"
in_box test -e /var/lib/mfruitos/welcome || fail "no welcome mark"
[ "$(in_box systemctl is-enabled mfruitos-update-check.timer)" = enabled ] || fail "the update timer is not enabled"
[ "$(prop mfruitos-update-check.timer ActiveState)" = active ] || fail "the update timer is not active"
[ "$(prop mfruitos-power-check.service ConditionResult)" = no ] ||
	fail "the power check ran without /dev/vcio"
in_box journalctl -b -u mfruitos-firstboot --no-pager | grep -q 'mfruitos-firstboot: done' ||
	fail "the journal has no 'mfruitos-firstboot: done'"
mark=$(in_box stat -c %Y /var/lib/mfruitos/firstboot-done)
ok "first boot: mfruitos-firstboot ran and finished before logins were allowed; update timer on, welcome waiting; power check skipped (no /dev/vcio)"
echo "check-image: listening sockets at the first boot:"
in_box ss -Htulnp | sed 's/^/  /' || true

# Second boot.
docker stop -t 60 "$name" >/dev/null
docker start "$name" >/dev/null
wait_for mfruitos-firstboot.service
[ "$(prop mfruitos-firstboot.service ConditionResult)" = no ] || fail "second boot: the service ran again"
[ "$(in_box stat -c %Y /var/lib/mfruitos/firstboot-done)" = "$mark" ] || fail "second boot: the done mark changed"
[ "$(in_box systemctl is-enabled mfruitos-update-check.timer)" = enabled ] || fail "second boot: timer not enabled"
wait_for mfruitos-update-check.timer
[ "$(prop mfruitos-update-check.timer ActiveState)" = active ] || fail "second boot: timer not active"
ok "second boot: mfruitos-firstboot skipped, the timer still on"

# docs/security/rules.md: nothing listens on the network unless the person
# turns it on. What may, as Raspberry Pi OS has it: avahi-daemon, which
# answers for <hostname>.local, and a DHCP client waiting for the router's
# answer. SSH is off until Imager's settings or raspi-config turn it on.
# Wait for the boot to finish, but not for ever: in a container a job can
# wait for a device that never comes. The jobs still waiting are listed.
in_box timeout 90 systemctl is-system-running --wait >/dev/null 2>&1 || true
state=$(in_box systemctl is-system-running 2>/dev/null || true)
echo "check-image: system state after the second boot: $state"
if [ "$state" = starting ] || [ "$state" = initializing ]; then
	in_box systemctl list-jobs --no-pager 2>&1 | sed 's/^/  /' || true
fi
in_box ss -Htulnp >"$work/listening" || fail "ss could not list the sockets"
echo "check-image: listening sockets:"
sed 's/^/  /' "$work/listening"
unexpected=$(awk '
	$5 ~ /^(127\.|\[::1\]|\[::ffff:127\.)/ || $5 ~ /%lo:/ { next }
	/users:\(\("avahi-daemon"/ { next }
	$5 ~ /:(68|546)$/ && /users:\(\("(NetworkManager|dhclient|dhcpcd)"/ { next }
	{ print }' "$work/listening")
if [ -n "$unexpected" ]; then
	# What started each listener, and what pulled that in.
	echo "check-image: the sockets systemd listens on:" >&2
	in_box systemctl list-sockets --all --no-pager >&2 || true
	units=$(in_box systemctl list-sockets --all --no-pager --plain --no-legend 2>/dev/null |
		awk '$1 !~ /^(\/|@)/ && $1 !~ /^127\./ && $1 !~ /^\[::1\]/ { print $2, $3 }' || true)
	for pid in $(printf '%s\n' "$unexpected" | grep -o 'pid=[0-9]*' | cut -d= -f2 | sort -u); do
		[ "$pid" = 1 ] && continue
		units="$units $(in_box sed -n 's|^0::.*/||p' "/proc/$pid/cgroup" 2>/dev/null || true)"
	done
	for unit in $(printf '%s\n' "$units" | tr ' ' '\n' | grep -E '\.(service|socket)$' | sort -u); do
		echo "check-image: $unit:" >&2
		in_box systemctl show --no-pager -p Id,UnitFileState,FragmentPath,DropInPaths,WantedBy,RequiredBy,TriggeredBy,Triggers,ActiveEnterTimestampMonotonic "$unit" >&2 || true
		in_box systemctl list-dependencies --reverse --no-pager "$unit" >&2 || true
		in_box journalctl --no-pager -o short-monotonic -u "$unit" >&2 || true
	done
	in_box find /etc/systemd/system /run/systemd/generator /run/systemd/generator.late /run/systemd/system -name '*ssh*' >&2 || true
	fail "listening on the network: $unexpected"
fi
ok "nothing listens on the network but avahi-daemon and the DHCP client"

#!/bin/sh
# Device test: follow docs/convert.md on a Raspberry Pi over SSH, against the
# published archive, and check the result there with
# tests/conversion/check.sh --device.
#
#   tests/device/convert-pi.sh <user>@<address>
#
# The Pi must run a fresh Raspberry Pi OS Lite (64-bit), with SSH on. sudo on
# the Pi asks for the password of that user: type it when asked. apt asks
# before it installs or upgrades: answer y. The whole session is saved in
# build/out/device/.

# The commands in single quotes run on the Pi, and expand $ there.
# shellcheck disable=SC2016
set -eu

host=${1:?usage: tests/device/convert-pi.sh <user>@<address>}
top=$(cd "$(dirname "$0")/../.." && pwd)
log=$top/build/out/device/convert-$(date +%Y%m%d-%H%M%S).log
mkdir -p "$(dirname "$log")"

run() {
	echo "\$ $*" | tee -a "$log"
	ssh -t "$host" "$@" 2>&1 | tee -a "$log"
}

wait_for_ssh() {
	for _ in $(seq 1 60); do
		if ssh -o ConnectTimeout=5 -o BatchMode=yes "$host" true 2>/dev/null; then
			return 0
		fi
		sleep 5
	done
	echo "convert-pi.sh: $host did not come back after 5 minutes" >&2
	exit 1
}

echo "== The Pi as it is" | tee -a "$log"
run 'cat /proc/device-tree/model; echo; . /etc/os-release; echo "$PRETTY_NAME"; uname -a'
scp -q "$top/tests/conversion/check.sh" "$host:mfruitos-check.sh"
python3 "$top/tests/conversion/doc-block.py" "$top/docs/convert.md" bootstrap |
	ssh "$host" 'cat > mfruitos-bootstrap.sh'
python3 "$top/tests/conversion/doc-block.py" "$top/docs/convert.md" check |
	ssh "$host" 'cat > mfruitos-step3.sh'
run 'sudo apt-get update -q && mkdir -p mfruitos-before &&
	dpkg-query -W -f "\${Package} \${Version}\n" | grep -v "^mfruitos-" > mfruitos-before/packages &&
	apt-get -s -o Debug::NoLocking=1 full-upgrade > mfruitos-before/upgrade'

echo "== docs/convert.md, step 2" | tee -a "$log"
run 'sh -ex mfruitos-bootstrap.sh'
run 'sudo reboot' || true
sleep 20
wait_for_ssh

echo "== Checks before upgrading" | tee -a "$log"
run 'run-parts /etc/update-motd.d'
run 'sudo sh mfruitos-check.sh --device --before mfruitos-before'

echo "== docs/convert.md, step 3" | tee -a "$log"
run 'sh -ex mfruitos-step3.sh'

echo "== Checks after upgrading" | tee -a "$log"
run 'sudo sh mfruitos-check.sh --device'

echo "Saved the session in $log"
if grep -q '^FAIL:' "$log"; then
	echo "convert-pi.sh: some checks failed: see FAIL lines above" >&2
	exit 1
fi
echo "convert-pi.sh: all checks passed"

#!/bin/sh
# Device test: which archive key does a Raspberry Pi trust? For the change
# from the test key to the real key (docs/security/keys.md):
#
#   tests/device/archive-key.sh <user>@<address> ready
#       After step b. CI may switch to the real key once every device passes.
#   tests/device/archive-key.sh <user>@<address> done
#       After step d. The device updates with the real key only, and refuses
#       an archive signed with the test key.
#
# It works over SSH as an ordinary user, asks for no password and changes
# nothing on the Pi. The session is saved in build/out/device/.
set -eu

usage='usage: tests/device/archive-key.sh <user>@<address> ready|done'
host=${1:?$usage}
wanted=${2:?$usage}
case $wanted in
ready | done) ;;
*)
	echo "$usage" >&2
	exit 2
	;;
esac

top=$(cd "$(dirname "$0")/../.." && pwd)
real_key=$top/packages/mfruitos-keyring/keys/mfruitos-archive.asc
if [ ! -f "$real_key" ]; then
	echo "archive-key.sh: there is no real key yet: $real_key is missing (docs/security/keys.md)" >&2
	exit 1
fi
fingerprint=$(gpg --batch --with-colons --show-keys "$real_key" 2>/dev/null |
	awk -F: '$1 == "fpr" { print $10; exit }')

log=$top/build/out/device/archive-key-$wanted-$(date +%Y%m%d-%H%M%S).log
mkdir -p "$(dirname "$log")"

# shellcheck disable=SC2016 # expands on the Pi
tar -C "$top/tests" -c device/archive-key-pi.sh fixtures/test-key |
	ssh "$host" 'dir=$(mktemp -d) && trap "rm -rf \"$dir\"" EXIT && tar -x -C "$dir" &&
		tr -d "\0" </proc/device-tree/model && echo && dpkg-query -W mfruitos-keyring &&
		sh "$dir/device/archive-key-pi.sh" '"$wanted $fingerprint"' "$dir/fixtures/test-key"' 2>&1 |
	tee "$log"

echo "The session is in $log"
# The last line shows that the check ran to its end.
if grep -q '^FAIL: ' "$log" || ! grep -qx "Checked: $wanted" "$log"; then
	echo "archive-key.sh: $host is not $wanted" >&2
	exit 1
fi
echo "archive-key.sh: all checks passed: $host is $wanted"

#!/bin/sh
# Which archive key does this system trust? The part of
# tests/device/archive-key.sh that runs on the Pi, as an ordinary user: apt
# works in a temporary folder, and nothing on the system changes.
#
#   archive-key-pi.sh ready|done <fingerprint> <folder>
#
# ready        the system has the real key, so CI may sign with it
# done         the system updates with the real key only, and refuses an
#              archive signed with the test key
# fingerprint  the real primary key's
# folder       tests/fixtures/test-key: the test key's public half, and an
#              archive it signed
#
# MFRUITOS_SOURCES is another APT source than the installed one, for the tests.
set -eu

wanted=$1
real=$2
test_key=$3
sources=${MFRUITOS_SOURCES:-/etc/apt/sources.list.d/mfruitos.sources}
keyring=$(sed -n 's/^Signed-By: *//p' "$sources")

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
GNUPGHOME=$work/gnupg
export GNUPGHOME
mkdir -m 700 "$GNUPGHOME"

failed=0
pass() { echo "PASS: $*"; }
fail() {
	echo "FAIL: $*"
	failed=1
}

# The fingerprints of the primary keys in a file.
primary_keys() {
	gpg --batch --with-colons --show-keys "$1" 2>/dev/null |
		awk -F: '$1 == "pub" { take = 1 } take && $1 == "fpr" { print $10; take = 0 }'
}

trusts() { primary_keys "$keyring" | grep -qx "$1"; }

# accepts <name> <source file>: whether `apt update` takes that archive. Its
# output goes to $work/<name>.log, what it downloaded to $work/<name>/state.
accepts() {
	root=$work/$1
	mkdir -p "$root/etc/sources.list.d" "$root/etc/preferences.d" "$root/etc/apt.conf.d" \
		"$root/etc/trusted.gpg.d" "$root/state/lists/partial" "$root/cache/archives/partial"
	cp "$2" "$root/etc/sources.list.d/mfruitos.sources"
	: >"$root/status"
	# Read before anything in /etc/apt, whose hooks would run otherwise.
	cat >"$root/apt.conf" <<-CONF
		Dir::Etc "$root/etc";
		Dir::State "$root/state";
		Dir::State::status "$root/status";
		Dir::Cache "$root/cache";
		APT::Architecture "arm64";
		APT::Sandbox::User "root";
	CONF
	APT_CONFIG=$root/apt.conf apt-get update --error-on=any >"$work/$1.log" 2>&1
}

# A source for the archive that the test key signed, checked with keyring $1.
cp -R "$test_key/archive" "$work/signed-by-test-key"
test_archive() {
	cat <<-SOURCE
		Types: deb
		URIs: file:$work/signed-by-test-key/
		Suites: trixie
		Components: main
		Signed-By: $1
	SOURCE
}

test_fingerprint=$(primary_keys "$test_key/mfruitos-archive-test.asc")
echo "The keys in $keyring:"
gpg --batch --show-keys "$keyring" 2>/dev/null

if trusts "$real"; then
	pass "it trusts the real key, $real"
else
	fail "it does not trust the real key, $real"
fi

if accepts installed "$sources"; then
	pass "it accepts the archive at $(sed -n 's/^URIs: *//p' "$sources")"
else
	fail "it does not accept the archive at $(sed -n 's/^URIs: *//p' "$sources"):"
	sed 's/^/    /' "$work/installed.log"
fi

if [ "$wanted" = "done" ]; then
	signer=
	for release in "$work"/installed/state/lists/*InRelease; do
		[ -f "$release" ] || continue
		signer=$(gpgv --status-fd 1 --keyring "$keyring" "$release" 2>/dev/null |
			awk '$2 == "VALIDSIG" { print $NF }')
	done
	if [ "$signer" = "$real" ]; then
		pass "the archive is signed with the real key"
	else
		fail "the archive is not signed with the real key, but with ${signer:-one it does not know}"
	fi

	if trusts "$test_fingerprint"; then
		fail "it still trusts the test key, $test_fingerprint"
	else
		pass "it does not trust the test key"
	fi

	# With the test key that archive must be fine, or refusing it shows nothing.
	gpg --batch --quiet --dearmor <"$test_key/mfruitos-archive-test.asc" >"$work/test-key.pgp"
	test_archive "$work/test-key.pgp" >"$work/control.sources"
	test_archive "$keyring" >"$work/refused.sources"
	if ! accepts control "$work/control.sources"; then
		fail "this check does not work here: the archive in $test_key is refused with its own key too:"
		sed 's/^/    /' "$work/control.log"
	elif accepts refused "$work/refused.sources"; then
		fail "it accepts an archive signed with the test key"
	else
		pass "it refuses an archive signed with the test key"
	fi
fi

echo "Checked: $wanted"
exit "$failed"

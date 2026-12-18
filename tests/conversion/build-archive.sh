#!/bin/sh
# Build the archive that the conversion test installs from: the packages that
# `make packages` built, published with build/archive/publish.sh to a local git
# repository and promoted to stable, as CI does for the real archive. It is
# signed with a throwaway key, so mfruitos-keyring is built again with that
# key. Runs in the build container; tests/conversion/run.sh starts it.
#
#   tests/conversion/build-archive.sh <work directory>
#
# The archive ends up in <work directory>/www/mFruit/.
set -eu

work=$(cd "${1:?usage: build-archive.sh <work directory>}" && pwd)
top=$(cd "$(dirname "$0")/../.." && pwd)

GNUPGHOME=$work/gnupg
export GNUPGHOME
mkdir -m 700 "$GNUPGHOME"
trap 'gpgconf --kill gpg-agent' EXIT
gpg --batch --quiet --passphrase '' --quick-generate-key "mFruit OS conversion test key" ed25519 cert 1d
fpr=$(gpg --with-colons --list-secret-keys | awk -F: '$1 == "fpr" { print $10; exit }')
gpg --batch --quiet --passphrase '' --quick-add-key "$fpr" ed25519 sign 1d
mkdir "$work/keys"
gpg --armor --export "$fpr" >"$work/keys/mfruitos-archive.asc"

version=$(dpkg-parsechangelog -l "$top/packages/mfruitos-keyring/debian/changelog" -S Version)
keyring=$work/mfruitos-keyring-$version
cp -a "$top/packages/mfruitos-keyring" "$keyring"
rm -f "$keyring"/keys/*.asc
cp "$work/keys/mfruitos-archive.asc" "$keyring/keys/"
(cd "$keyring" && dpkg-buildpackage --no-sign >"$work/mfruitos-keyring.log" 2>&1) || {
	cat "$work/mfruitos-keyring.log" >&2
	exit 1
}

set -- "$work"/mfruitos-keyring_*.changes
sources=mfruitos-keyring
for changes in "$top"/build/out/*/*.changes; do
	case $changes in
		"$work"/* | */mfruitos-keyring/*) ;;
		*)
			set -- "$@" "$changes"
			sources="$sources $(sed -n 's/^Source: //p' "$changes")"
			;;
	esac
done

git init --quiet --bare "$work/remote.git"
export ARCHIVE_REMOTE="$work/remote.git" ARCHIVE_KEYS="$work/keys"
"$top/build/archive/publish.sh" include "$@"
# shellcheck disable=SC2086 # one argument per source package
"$top/build/archive/publish.sh" promote $sources

mkdir -p "$work/www/mFruit"
git --git-dir="$work/remote.git" archive gh-pages | tar -x -C "$work/www/mFruit"

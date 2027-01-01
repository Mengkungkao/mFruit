#!/bin/sh
# Wait until GitHub Pages serves what is on the gh-pages branch, then check the
# served archive as APT would: signatures, checksums, and a source package for
# every binary package. GitHub Pages takes a minute or two to deploy a push.
#
#   build/archive/wait-for-pages.sh [--expect SUITE/SOURCE/VERSION]...
#
# --expect also checks that a source package is in a suite at that version, so
# that a run can check for the package it published: another run may push to
# the branch while this one waits, and then the newest push is what counts.
#
# ARCHIVE_URL overrides https://mengkungkao.github.io/mFruit, ARCHIVE_REMOTE
# and ARCHIVE_BRANCH the git remote (origin) and branch (gh-pages), and
# ARCHIVE_KEYS the directory of trusted keys (packages/mfruitos-keyring/keys).
# ARCHIVE_WAIT is the seconds between tries (15), 40 tries in all.
set -eu

# The arguments go to check-archive.py, which checks them.
for arg; do
	case $arg in
		--expect | */*/*) ;;
		*)
			echo "usage: wait-for-pages.sh [--expect SUITE/SOURCE/VERSION]..." >&2
			exit 2
			;;
	esac
done

top=$(cd "$(dirname "$0")/../.." && pwd)
url=${ARCHIVE_URL:-https://mengkungkao.github.io/mFruit}
remote=${ARCHIVE_REMOTE:-origin}
branch=${ARCHIVE_BRANCH:-gh-pages}
keys=${ARCHIVE_KEYS:-$top/packages/mfruitos-keyring/keys}
wait=${ARCHIVE_WAIT:-15}
ref=refs/mfruitos-archive/pages-$$
catalogue=catalogue/catalogue.json.asc

work=$(mktemp -d)
trap 'git -C "$top" update-ref -d "$ref" 2>/dev/null || true; rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM
sh "$top/packages/mfruitos-keyring/debian/dearmor.sh" "$keys"/*.asc >"$work/keyring"

# served: whether GitHub Pages serves the Release files and the catalogue of
# apps that are on the branch now. The branch is read again each time, in case another run has pushed.
served() {
	git -C "$top" fetch --quiet --no-tags "$remote" "+refs/heads/$branch:$ref" || return 1
	suites=$(git -C "$top" ls-tree --name-only "$ref" dists/ | sed 's|^dists/||')
	[ -n "$suites" ] || return 1
	for suite in $suites; do
		git -C "$top" show "$ref:dists/$suite/Release" >"$work/$suite.expected" ||
			return 1
		curl -fsS --max-time 30 -o "$work/$suite.served" "$url/dists/$suite/Release" || return 1
		cmp -s "$work/$suite.expected" "$work/$suite.served" || return 1
	done
	if git -C "$top" cat-file -e "$ref:$catalogue" 2>/dev/null; then
		git -C "$top" show "$ref:$catalogue" >"$work/catalogue.expected" || return 1
		curl -fsS --max-time 30 -o "$work/catalogue.served" "$url/$catalogue" || return 1
		cmp -s "$work/catalogue.expected" "$work/catalogue.served" || return 1
	fi
}

attempt=1
until served; do
	if [ "$attempt" -ge 40 ]; then
		echo "wait-for-pages.sh: $url does not serve what $branch holds after 40 tries" >&2
		exit 1
	fi
	echo "wait-for-pages.sh: $url does not serve the new archive yet; trying again in $wait seconds"
	attempt=$((attempt + 1))
	sleep "$wait"
done

for suite in $suites; do
	set -- "$@" --suite "$suite"
done
python3 "$top/build/archive/check-archive.py" --keyring "$work/keyring" "$@" "$url"
echo "wait-for-pages.sh: $url serves the new archive"

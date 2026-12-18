#!/bin/sh
# Wait until GitHub Pages serves what is on the gh-pages branch, then check the
# served archive as APT would: signatures, checksums, and a source package for
# every binary package. GitHub Pages takes a minute or two to deploy a push.
#
#   build/archive/wait-for-pages.sh
#
# ARCHIVE_URL overrides https://mengkungkao.github.io/mFruit, ARCHIVE_REMOTE
# and ARCHIVE_BRANCH the git remote (origin) and branch (gh-pages).
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
url=${ARCHIVE_URL:-https://mengkungkao.github.io/mFruit}
remote=${ARCHIVE_REMOTE:-origin}
branch=${ARCHIVE_BRANCH:-gh-pages}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
sh "$top/packages/mfruitos-keyring/debian/dearmor.sh" "$top"/packages/mfruitos-keyring/keys/*.asc >"$work/keyring"

git -C "$top" fetch --quiet --no-tags "$remote" "+refs/heads/$branch:refs/mfruitos-archive/published"
suites=$(git -C "$top" ls-tree --name-only refs/mfruitos-archive/published dists/ | sed 's|^dists/||')
for suite in $suites; do
	git -C "$top" show "refs/mfruitos-archive/published:dists/$suite/Release" >"$work/$suite.expected"
done

served() {
	for suite in $suites; do
		curl -fsS --max-time 30 -o "$work/$suite.served" "$url/dists/$suite/Release" || return 1
		cmp -s "$work/$suite.expected" "$work/$suite.served" || return 1
	done
}

attempt=1
until served; do
	if [ "$attempt" -ge 40 ]; then
		echo "wait-for-pages.sh: $url still serves an older archive after 10 minutes" >&2
		exit 1
	fi
	echo "wait-for-pages.sh: $url does not serve the new archive yet; trying again in 15 seconds"
	attempt=$((attempt + 1))
	sleep 15
done

set --
for suite in $suites; do
	set -- "$@" --suite "$suite"
done
python3 "$top/build/archive/check-archive.py" --keyring "$work/keyring" "$@" "$url"
echo "wait-for-pages.sh: $url serves the new archive"

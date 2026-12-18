#!/bin/sh
# Check a package release tag before CI publishes it, and print the package
# and version as GitHub Actions outputs:
#
#   build/archive/check-tag.sh mfruitos-branding/0.2
#   package=mfruitos-branding
#   version=0.2
#
# A release tag is <source package>/<version>, with the version written as
# DEP-14 says, because git does not allow some characters in tag names:
# "~" becomes "_", ":" becomes "%", and ".." becomes ".#.". The tag must name
# the version at the top of packages/<source package>/debian/changelog, and
# the tagged commit must be on the main branch (origin/main), so that only
# reviewed code is signed and published.
set -eu

tag=${1:?usage: build/archive/check-tag.sh <source package>/<version>}
top=$(cd "$(dirname "$0")/../.." && pwd)

fail() {
	echo "check-tag.sh: $*" >&2
	exit 1
}

case $tag in
	mfruitos-*/*) ;;
	*) fail "$tag is not <source package>/<version>" ;;
esac
package=${tag%%/*}
mangled=${tag#*/}
case $package$mangled in
	*[!a-z0-9.+_%#-]* | */*) fail "$tag is not <source package>/<version>" ;;
esac
version=$(printf '%s\n' "$mangled" | sed -e 's/_/~/g' -e 's/%/:/g' -e 's/#//g')

changelog=$top/packages/$package/debian/changelog
[ -f "$changelog" ] || fail "packages/$package/debian/changelog does not exist"
# The first line of a changelog: "<source> (<version>) <suite>; urgency=...".
source=$(sed -n '1s/^\([^ ]*\) .*/\1/p' "$changelog")
current=$(sed -n '1s/^[^ ]* (\([^)]*\)).*/\1/p' "$changelog")
[ "$source" = "$package" ] || fail "packages/$package/debian/changelog names $source"
[ "$current" = "$version" ] ||
	fail "tag $tag is version $version, but packages/$package/debian/changelog is at $current"

git -C "$top" merge-base --is-ancestor HEAD origin/main ||
	fail "the commit that $tag points to is not on main: merge it first"

echo "package=$package"
echo "version=$version"

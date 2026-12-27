#!/bin/sh
# Build one source package from packages/<name> with sbuild, in a clean Debian
# Trixie arm64 chroot: the source package, its binary packages, and a .changes
# file that lists them all. Then run lintian, which fails on any error or
# warning, and build/security/check-package.py, which fails on a service that
# breaks the security rules of docs/AGENTS.md. Output goes to build/out/<name>/.
#
# Runs inside the build container: use `make package PKG=<name>`, which starts
# the container with the privileges that sbuild's unshare mode needs.
# build/sbuild-chroot.sh creates the chroot the first time.
set -eu

pkg=${1:-}
case $pkg in
	'' | *[!a-z0-9.+-]*)
		echo "usage: build/package.sh <name>, where packages/<name>/ exists" >&2
		exit 2
		;;
esac

top=$(cd "$(dirname "$0")/.." && pwd)
src=$top/packages/$pkg
out=$top/build/out/$pkg
chroot=${SBUILD_CHROOT:-$top/build/cache/sbuild/trixie-arm64.tar.zst}

if [ ! -f "$src/debian/control" ]; then
	echo "build/package.sh: $src/debian/control not found" >&2
	exit 1
fi

source=$(dpkg-parsechangelog -l "$src/debian/changelog" -S Source)
version=$(dpkg-parsechangelog -l "$src/debian/changelog" -S Version)
if [ "$source" != "$pkg" ]; then
	echo "build/package.sh: debian/changelog names $source, not $pkg" >&2
	exit 1
fi
upstream=${version#*:}
upstream=${upstream%-*}

"$top/build/sbuild-chroot.sh" "$chroot"

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# -L: a package can hold links to its product code elsewhere in the
# repository, such as packages/mfruitos-theme/MFruit -> desktop/themes/MFruit.
# The source package gets the files they point to.
cp -RL --preserve=mode,timestamps "$src" "$work/$pkg-$upstream"
mkdir "$work/out"
status=0
(
	cd "$work/$pkg-$upstream"
	sbuild --chroot-mode=unshare --chroot="$chroot" --dist=trixie --arch=arm64 \
		--source --arch-all --arch-any --no-clean-source \
		--no-run-lintian --no-run-piuparts --no-run-autopkgtest \
		--build-dir="$work/out"
) || status=$?

rm -rf "$out"
mkdir -p "$out"
# sbuild names its log <package>_<version>_<arch>-<time>.build. The time has
# colons, which artifact uploads refuse, so the copy drops it.
for file in "$work/out"/*; do
	if [ ! -f "$file" ] || [ -L "$file" ]; then
		continue
	fi
	name=$(basename "$file")
	case $name in
		*.build) name=$(echo "$name" | sed 's/-[0-9T:-]*Z\.build$/.build/') ;;
	esac
	cp "$file" "$out/$name"
done
if [ "$status" -ne 0 ]; then
	echo "build/package.sh: sbuild failed for $pkg. The end of the log:" >&2
	tail -n 120 "$out"/*.build >&2 || true
	exit "$status"
fi

lintian --fail-on error,warning --display-info "$out"/*.changes
"$top/build/security/check-package.py" "$out"/*.deb
ls -l "$out"

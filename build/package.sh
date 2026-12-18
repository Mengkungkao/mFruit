#!/bin/sh
# Build one source package from packages/<name>, source and binary, then run
# lintian on the result. Output goes to build/out/<name>/.
# Runs inside the build container: use `make package PKG=<name>`.
set -eu

pkg=${1:-}
case $pkg in
	'' | *[!a-z0-9.+-]*)
		echo "usage: build/package.sh <name>, where packages/<name>/ exists" >&2
		exit 2
		;;
esac

src=packages/$pkg
out=build/out/$pkg

if [ ! -f "$src/debian/control" ]; then
	echo "build/package.sh: $src/debian/control not found" >&2
	exit 1
fi

version=$(dpkg-parsechangelog -l "$src/debian/changelog" -S Version)
upstream=${version%-*}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

cp -a "$src" "$work/$pkg-$upstream"
(cd "$work/$pkg-$upstream" && dpkg-buildpackage --build=full --no-sign)

rm -rf "$out"
mkdir -p "$out"
find "$work" -maxdepth 1 -type f -exec cp {} "$out"/ \;

lintian --fail-on error "$out"/*.changes
ls -l "$out"

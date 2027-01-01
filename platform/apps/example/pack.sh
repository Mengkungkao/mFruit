#!/bin/sh
# Packs the sample app: hello-1.0.mfruitapp, hello-1.1.mfruitapp and
# hello-1.2.mfruitapp, which does not start. Or only the versions named.
#
#   platform/apps/example/pack.sh <folder> [<version> ...]
set -eu

out=${1:?usage: pack.sh <folder> [<version> ...]}
shift
[ $# -gt 0 ] || set -- 1.0 1.1 1.2
here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$out"
cp -R "$here/hello" "$work/hello"
for version in "$@"; do
	sed "s/\"version\": \"1.0\"/\"version\": \"$version\"/" "$here/hello/manifest.json" >"$work/hello/manifest.json"
	if [ "$version" = 1.2 ]; then
		printf '#!/bin/sh\necho "hello: this version is broken" >&2\nexit 1\n' >"$work/hello/hello"
	fi
	tar --owner=0 --group=0 --numeric-owner -C "$work/hello" -czf "$out/hello-$version.mfruitapp" .
done

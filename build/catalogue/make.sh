#!/bin/sh
# Builds mfruit-app and makes build/out/catalogue/catalogue.json from
# catalogue/, in the build container: make catalogue.
#
# The catalogue's time is that of the commit it is made from, so that one of an
# older commit, published late, is older too.
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
url=https://mengkungkao.github.io/mFruit/catalogue/catalogue.json.asc
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

if ! { cmake -S "$top/platform/apps" -B "$work/build" -DBUILD_TESTING=OFF &&
	cmake --build "$work/build"; } >"$work/log" 2>&1; then
	cat "$work/log" >&2
	exit 1
fi
made=$(TZ=UTC0 git -C "$top" log -1 --format=%cd --date=format-local:%Y-%m-%dT%H:%M:%SZ)
python3 "$top/build/catalogue/catalogue.py" --mfruit-app "$work/build/mfruit-app" \
	--made "$made" --published "$url" "$top/catalogue" >"$work/catalogue.json"
mkdir -p "$top/build/out/catalogue"
cp "$work/catalogue.json" "$top/build/out/catalogue/catalogue.json"
echo "make.sh: build/out/catalogue/catalogue.json, of $made"

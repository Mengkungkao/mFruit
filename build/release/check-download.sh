#!/bin/sh
# Check a release as a user gets it, without credentials: GitHub Pages serves
# the Imager list that the release workflow made, and the image the list names
# downloads and has the sizes and SHA-256 sums the list gives. GitHub Pages
# takes a minute or two to deploy a push, and caches for up to ten minutes.
#
#   build/release/check-download.sh build/out/release/os-list.json
#
# RELEASE_LIST_URL overrides the list's address, RELEASE_WAIT the seconds
# between tries (15) and RELEASE_TRIES the number of tries (60).
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
list=${1:?usage: check-download.sh <os-list.json the release made>}
url=${RELEASE_LIST_URL:-https://mengkungkao.github.io/mFruit/imager/os-list.json}
wait=${RELEASE_WAIT:-15}
tries=${RELEASE_TRIES:-60}

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
trap 'exit 1' HUP INT TERM

attempt=1
until curl -fsS --max-time 30 -o "$work/os-list.json" "$url" && cmp -s "$work/os-list.json" "$list"; do
	if [ "$attempt" -ge "$tries" ]; then
		echo "check-download.sh: $url does not serve the new list after $tries tries" >&2
		exit 1
	fi
	echo "check-download.sh: $url does not serve the new list yet; trying again in $wait seconds"
	attempt=$((attempt + 1))
	sleep "$wait"
done

image_url=$(python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))["os_list"][0]["url"])' \
	"$work/os-list.json")
# No token: what someone without a GitHub account gets.
curl -fsSL --retry 3 --max-time 1800 -o "$work/image.img.xz" "$image_url" ||
	{
		echo "check-download.sh: cannot download $image_url: is the repository public?" >&2
		exit 1
	}
python3 "$top/build/imager/os-list.py" check "$work/os-list.json" --image "$work/image.img.xz"
echo "check-download.sh: $url lists $image_url, which downloads and matches the list"

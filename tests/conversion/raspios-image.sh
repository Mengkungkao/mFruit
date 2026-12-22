#!/bin/sh
# Make the Docker image mfruitos-raspios-lite:<date> from the root file
# system of the official Raspberry Pi OS Lite image that raspios.env names,
# unless it exists already, and print its name. The image file is downloaded
# once into build/cache/raspios/. tests/conversion/run.sh and
# tests/session/run.sh run their tests in containers made from it.
#
# Needs Docker, and sudo to loop-mount the image. Progress goes to stderr.
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
# shellcheck source=tests/conversion/raspios.env
. "$top/tests/conversion/raspios.env"
tag=mfruitos-raspios-lite:$date
cache=$top/build/cache/raspios

if ! docker image inspect "$tag" >/dev/null 2>&1; then
	echo "== Raspberry Pi OS Lite image" >&2
	mkdir -p "$cache"
	if ! echo "$sha256  $cache/$image" | sha256sum --check --quiet >/dev/null 2>&1; then
		curl -fsSL -o "$cache/$image.partial" "$url"
		mv "$cache/$image.partial" "$cache/$image"
		echo "$sha256  $cache/$image" | sha256sum --check --quiet >&2
	fi
	work=$(mktemp -d "$cache/unpack.XXXXXX")
	xz -dc "$cache/$image" >"$work/raspios.img"
	start=$(sfdisk --json "$work/raspios.img" |
		python3 -c 'import json, sys; print(json.load(sys.stdin)["partitiontable"]["partitions"][1]["start"])')
	mkdir "$work/root"
	sudo mount -o ro,loop,offset=$((start * 512)) "$work/raspios.img" "$work/root"
	sudo tar -C "$work/root" --numeric-owner -cf - . | docker import - "$tag" >&2
	sudo umount "$work/root"
	rm -r "$work"
fi
echo "$tag"

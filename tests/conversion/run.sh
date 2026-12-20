#!/bin/sh
# Conversion test: stock Raspberry Pi OS Lite becomes mFruit OS by following
# docs/convert.md. It runs in a container made from the root file system of
# the official image, against an archive built from this checkout, and checks
# the result with tests/conversion/check.sh. A container has no Raspberry Pi
# hardware: tests/device/convert-pi.sh runs the same on a real Pi.
#
#   make packages && tests/conversion/run.sh
#
# Runs on an arm64 Linux machine with Docker, and sudo to loop-mount the image
# (CI has both). The image is downloaded once into build/cache/raspios/.
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
# shellcheck source=tests/conversion/raspios.env
. "$top/tests/conversion/raspios.env"
tag=mfruitos-raspios-lite:$date
build_image=${IMAGE:-mfruitos-build}
cache=$top/build/cache/raspios
work=$top/build/out/conversion

for package in mfruitos-keyring mfruitos-archive mfruitos-branding mfruitos-minimal \
	mfruitos-pi-dev mfruitos-venv; do
	if ! ls "$top/build/out/$package"/*.changes >/dev/null 2>&1; then
		echo "run.sh: build/out/$package/ has no .changes file: run make packages first" >&2
		exit 1
	fi
done

if [ -e "$work" ]; then
	chmod -R u+w "$work"
	rm -r "$work"
fi
mkdir -p "$work" "$cache"

echo "== Raspberry Pi OS Lite image"
if ! echo "$sha256  $cache/$image" | sha256sum --check --quiet >/dev/null 2>&1; then
	curl -fsSL -o "$cache/$image.partial" "$url"
	mv "$cache/$image.partial" "$cache/$image"
	echo "$sha256  $cache/$image" | sha256sum --check --quiet
fi
if ! docker image inspect "$tag" >/dev/null 2>&1; then
	xz -dc "$cache/$image" >"$work/raspios.img"
	start=$(sfdisk --json "$work/raspios.img" |
		python3 -c 'import json, sys; print(json.load(sys.stdin)["partitiontable"]["partitions"][1]["start"])')
	mkdir "$work/root"
	sudo mount -o ro,loop,offset=$((start * 512)) "$work/raspios.img" "$work/root"
	sudo tar -C "$work/root" --numeric-owner -cf - . | docker import - "$tag"
	sudo umount "$work/root"
	rmdir "$work/root"
	rm "$work/raspios.img"
fi

echo "== Test archive"
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v "$top":/src -w /src \
	"$build_image" tests/conversion/build-archive.sh build/out/conversion

mkdir "$work/tls"
openssl req -x509 -newkey rsa:2048 -nodes -days 2 -subj /CN=mengkungkao.github.io \
	-addext subjectAltName=DNS:mengkungkao.github.io \
	-keyout "$work/tls/key.pem" -out "$work/tls/cert.pem" 2>/dev/null
python3 "$top/tests/conversion/doc-block.py" "$top/docs/convert.md" bootstrap >"$work/bootstrap.sh"

echo "== Conversion"
docker run --rm --add-host mengkungkao.github.io:127.0.0.1 \
	-v "$work":/test:ro -v "$top/tests/conversion":/t:ro -v "$top/platform/pi":/pi:ro \
	-v "$top/tests/fixtures/pi-gen-trixie":/boot-files:ro \
	"$tag" sh /t/inside.sh

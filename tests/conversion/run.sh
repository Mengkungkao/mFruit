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
build_image=${IMAGE:-mfruitos-build}
work=$top/build/out/conversion

for package in mfruitos-keyring mfruitos-archive mfruitos-branding mfruitos-minimal \
	mfruitos-pi-dev mfruitos-venv mfruitos-boot-config mfruitos-whisplay-drivers; do
	if ! ls "$top/build/out/$package"/*.changes >/dev/null 2>&1; then
		echo "run.sh: build/out/$package/ has no .changes file: run make packages first" >&2
		exit 1
	fi
done

if [ -e "$work" ]; then
	chmod -R u+w "$work"
	rm -r "$work"
fi
mkdir -p "$work"

tag=$("$top/tests/conversion/raspios-image.sh")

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

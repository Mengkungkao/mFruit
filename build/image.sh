#!/bin/sh
# Builds the mFruit OS SD card image with pi-gen, in Docker:
#
#   git submodule update --init build/pi-gen
#   build/image.sh
#
# The image, its .info and .os.json files and pi-gen's logs land in
# build/out/image/. pi-gen needs loop devices, so it runs in a privileged
# container; its build-docker.sh falls back to "sudo docker" when the user
# cannot reach Docker. On an arm64 machine the build is native.
#
# build/pi-gen/ stays untouched. This script copies its pinned commit to
# build/out/pi-gen/, adds build/pi-gen-stage/ to the copy as stage-mfruitos
# (with the files its links point to) and build/pi-gen-config as its config,
# stops stage2 exporting an image of its own, leaves less free space on the
# image's root file system, and runs pi-gen's ./build-docker.sh there. The settings build-docker.sh reads from the environment pass through:
# CONTINUE=1 after a failed build, PRESERVE_CONTAINER, CONTAINER_NAME,
# PIGEN_DOCKER_OPTS and DOCKER. MFRUITOS_OUT moves build/out/ elsewhere.
set -eu

top=$(cd "$(dirname "$0")/.." && pwd)
pigen=$top/build/pi-gen
tree=${MFRUITOS_OUT:-$top/build/out}/pi-gen
out=${MFRUITOS_OUT:-$top/build/out}/image

if [ ! -x "$pigen/build-docker.sh" ]; then
	echo "image.sh: build/pi-gen/ is empty: run git submodule update --init build/pi-gen" >&2
	exit 1
fi
commit=$(git -C "$pigen" rev-parse HEAD)
pinned=$(git -C "$top" ls-files --stage build/pi-gen | cut -d' ' -f2)
if [ "$commit" != "$pinned" ]; then
	echo "image.sh: warning: build/pi-gen/ is at $commit, not at the pinned $pinned" >&2
fi

# pi-gen's work stays in its container's volume, so the copy can start afresh.
rm -rf "$tree"
mkdir -p "$tree"
git -C "$pigen" archive --format=tar "$commit" | tar -x -C "$tree"
# -L: the stage links to files in packages/, which the container cannot see.
cp -RL "$top/build/pi-gen-stage" "$tree/stage-mfruitos"
cp "$top/build/pi-gen-config" "$tree/config"
# Only the last stage, stage-mfruitos, exports an image.
touch "$tree/stage2/SKIP_IMAGES"
# pi-gen leaves 20% of the root file system's size, plus 200 MB, free on the
# image. The first boot grows the partition to fill the card anyway, and
# Imager writes and reads back every byte of the image, free space included:
# 10% plus 200 MB still leaves room for the first boot, and makes the image
# about 300 MB smaller.
# shellcheck disable=SC2016 # pi-gen's line, matched as text, not run
margin='ROOT_MARGIN="$(echo "($ROOT_SIZE * 0.2 + 200 * 1024 * 1024) / 1" | bc)"'
# shellcheck disable=SC2016
smaller='ROOT_MARGIN="$(echo "($ROOT_SIZE * 0.1 + 200 * 1024 * 1024) / 1" | bc)"'
if [ "$(grep -cxF "$margin" "$tree/export-image/prerun.sh")" != 1 ]; then
	echo "image.sh: pi-gen's export-image/prerun.sh no longer has the line that sets ROOT_MARGIN" >&2
	exit 1
fi
awk -v old="$margin" -v new="$smaller" '$0 == old { $0 = new } { print }' \
	"$tree/export-image/prerun.sh" >"$tree/prerun.sh.new"
cat "$tree/prerun.sh.new" >"$tree/export-image/prerun.sh"
rm "$tree/prerun.sh.new"

echo "image.sh: pi-gen $commit"
cd "$tree"
# /etc/rpi-issue names the pi-gen commit that built the image.
GIT_HASH=$commit ./build-docker.sh

rm -rf "$out"
mkdir -p "$out"
mv deploy/* "$out/"
echo "image.sh: done:"
ls -l "$out"

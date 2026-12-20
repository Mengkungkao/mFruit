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
# stops stage2 exporting an image of its own, and runs pi-gen's
# ./build-docker.sh there. The settings build-docker.sh reads from the environment pass through:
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

echo "image.sh: pi-gen $commit"
cd "$tree"
# /etc/rpi-issue names the pi-gen commit that built the image.
GIT_HASH=$commit ./build-docker.sh

rm -rf "$out"
mkdir -p "$out"
mv deploy/* "$out/"
echo "image.sh: done:"
ls -l "$out"

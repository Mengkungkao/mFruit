#!/bin/sh
# Create the chroot that sbuild builds in: a minimal Debian Trixie arm64
# system with build-essential, as a tarball. Does nothing if the tarball
# exists. sbuild installs each package's build dependencies into a fresh copy
# of it, and updates the copy's package lists first.
#
#   build/sbuild-chroot.sh <file.tar.zst>
#
# The chroot has Debian only. A package that needs a build dependency from the
# Raspberry Pi archive needs that archive added here.
set -eu

tarball=${1:?usage: build/sbuild-chroot.sh <file.tar.zst>}
[ -s "$tarball" ] && exit 0

mkdir -p "$(dirname "$tarball")"
partial=${tarball%.tar.zst}.partial.tar.zst
rm -f "$partial"
mmdebstrap --mode=unshare --variant=buildd --arch=arm64 --format=tar \
	--skip=output/dev trixie "$partial" http://deb.debian.org/debian
mv "$partial" "$tarball"

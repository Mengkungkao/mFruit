#!/bin/bash -e
# Adds the mFruit OS archive to APT the way docs/convert.md does, so that the
# next substage can install mfruitos-* packages from it. The key and the
# source file are byte for byte the ones mfruitos-keyring and mfruitos-archive
# install, so those packages take them over without a question. build/image.sh
# copies them here from packages/.

sh files/dearmor.sh files/keys/*.asc >"${ROOTFS_DIR}/usr/share/keyrings/mfruitos-archive-keyring.pgp"
chmod 644 "${ROOTFS_DIR}/usr/share/keyrings/mfruitos-archive-keyring.pgp"
install -m 644 files/mfruitos.sources "${ROOTFS_DIR}/etc/apt/sources.list.d/mfruitos.sources"

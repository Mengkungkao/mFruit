#!/bin/bash -e
# Starts from the Raspberry Pi OS Lite root file system that stage2 made.

if [ ! -d "${ROOTFS_DIR}" ]; then
	copy_previous
fi

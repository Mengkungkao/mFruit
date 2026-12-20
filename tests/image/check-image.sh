#!/bin/sh
# Checks an image that build/image.sh made, without a Raspberry Pi:
#
#   tests/image/check-image.sh build/out/image
#
# It reads the one .img.xz in the folder, its .os.json and pi-gen's build.log:
# the checksums and sizes in .os.json, the partition table, the boot files
# and the root file system's identity. Then it runs tests/image/inside.sh in
# a container made from the root file system, which checks os-release, the
# mfruitos-* packages and the archive in APT (this needs the network), and
# tests/image/first-boot.sh, which boots it twice with systemd. It
# needs sudo to loop-mount the partitions read-only, and Docker (CI has both).
# It leaves a copy of the image's os-release in the folder, for the release.
# Booting it on a Raspberry Pi is the device test.
set -eu

top=$(cd "$(dirname "$0")/../.." && pwd)
dir=${1:?usage: check-image.sh <folder with the image>}
fail() { echo "check-image: FAIL: $*" >&2; exit 1; }
ok() { echo "check-image: ok: $*"; }

set -- "$dir"/*.img.xz
if [ $# -ne 1 ] || [ ! -f "$1" ]; then fail "want one .img.xz in $dir, found: $*"; fi
xz_file=$1
base=${xz_file%.img.xz}
json=$(ls "$dir"/*.os.json)
log=$dir/build.log
pinned=$(git -C "$top" ls-files --stage build/pi-gen | cut -d' ' -f2)
[ -n "$pinned" ] || fail "build/pi-gen is not a submodule"

work=$(mktemp -d)
tag=mfruitos-image-check:$$
cleanup() {
	for m in "$work/boot" "$work/root"; do
		if mountpoint -q "$m" 2>/dev/null; then sudo umount "$m"; fi
	done
	rm -rf "$work"
	docker image rm "$tag" >/dev/null 2>&1 || true
}
trap cleanup EXIT
img=$work/image.img

field() { python3 -c 'import json, sys; print(json.load(open(sys.argv[1]))[sys.argv[2]])' "$json" "$1"; }

# Everything in the build ran, the mFruit OS stage included.
grep -q 'Begin /pi-gen/stage-mfruitos$' "$log" || fail "build.log has no Begin of stage-mfruitos"
grep -q 'End /pi-gen/stage-mfruitos$' "$log" || fail "build.log has no End of stage-mfruitos"
grep -q 'Build finished' "$log" || fail "build.log does not end with Build finished"
ok "build.log: stage0, stage1, stage2 and stage-mfruitos ran"

# The download and the image inside it match what .os.json says.
[ "$(field image_filename)" = "$(basename "$xz_file")" ] || fail ".os.json names $(field image_filename)"
[ "$(sha256sum <"$xz_file" | cut -d' ' -f1)" = "$(field image_download_sha256)" ] ||
	fail "the .img.xz does not match image_download_sha256"
[ "$(stat -c %s "$xz_file")" = "$(field image_download_size)" ] || fail "image_download_size"
xz -dc "$xz_file" >"$img"
[ "$(sha256sum <"$img" | cut -d' ' -f1)" = "$(field extract_sha256)" ] ||
	fail "the image does not match extract_sha256"
[ "$(stat -c %s "$img")" = "$(field extract_size)" ] || fail "extract_size"
ok "$(basename "$xz_file"): $(stat -c %s "$xz_file") bytes, $(stat -c %s "$img") unpacked, checksums match .os.json"

# An MBR with a FAT boot partition and an ext4 root, as Raspberry Pi OS has.
sfdisk --json "$img" >"$work/table.json"
part() {
	python3 - "$work/table.json" "$1" "$2" <<'EOF'
import json, sys
t = json.load(open(sys.argv[1]))["partitiontable"]
n, key = int(sys.argv[2]), sys.argv[3]
if key == "label":
    print(t["label"], len(t["partitions"]), t["id"])
else:
    print(t["partitions"][n][key])
EOF
}
# shellcheck disable=SC2046 # three words: label, count, ID
set -- $(part 0 label)
if [ "$1" != dos ] || [ "$2" != 2 ]; then fail "partition table: want dos with 2 partitions, got $*"; fi
disk_id=$(printf '%08x' "$3")
mkdir "$work/boot" "$work/root"
sudo mount -o ro,loop,offset=$(($(part 0 start) * 512)),sizelimit=$(($(part 0 size) * 512)) \
	-t vfat "$img" "$work/boot"
sudo mount -o ro,noload,loop,offset=$(($(part 1 start) * 512)),sizelimit=$(($(part 1 size) * 512)) \
	-t ext4 "$img" "$work/root"
ok "partitions: FAT boot and ext4 root, disk ID $disk_id"

# The boot partition finds the root partition of this image.
for f in config.txt cmdline.txt issue.txt; do
	[ -f "$work/boot/$f" ] || fail "boot partition has no $f"
done
ls "$work/boot"/kernel*.img >/dev/null 2>&1 || fail "boot partition has no kernel*.img"
grep -Eq "(^| )root=PARTUUID=$disk_id-02( |\$)" "$work/boot/cmdline.txt" ||
	fail "cmdline.txt: $(cat "$work/boot/cmdline.txt")"
grep -Eq "^PARTUUID=$disk_id-01[[:space:]]+/boot/firmware[[:space:]]" "$work/root/etc/fstab" ||
	fail "fstab has no /boot/firmware on PARTUUID=$disk_id-01"
grep -Eq "^PARTUUID=$disk_id-02[[:space:]]+/[[:space:]]" "$work/root/etc/fstab" ||
	fail "fstab has no / on PARTUUID=$disk_id-02"
ok "boot files: cmdline.txt and fstab point at PARTUUID $disk_id-01 and -02"

# The settings from build/pi-gen-config.
[ "$(cat "$work/root/etc/hostname")" = mfruit ] || fail "hostname is $(cat "$work/root/etc/hostname")"
grep -Eq '^127\.0\.1\.1[[:space:]]+mfruit$' "$work/root/etc/hosts" || fail "/etc/hosts has no 127.0.1.1 mfruit"
release=$(field release_date)
[ "$(sed -n 1p "$work/root/etc/rpi-issue")" = "mFruit OS $release" ] ||
	fail "rpi-issue line 1: $(sed -n 1p "$work/root/etc/rpi-issue")"
sed -n 2p "$work/root/etc/rpi-issue" | grep -q "pi-gen, https://github.com/RPi-Distro/pi-gen, $pinned, " ||
	fail "rpi-issue line 2 does not name pi-gen $pinned: $(sed -n 2p "$work/root/etc/rpi-issue")"
cmp -s "$work/root/etc/rpi-issue" "$work/boot/issue.txt" || fail "issue.txt differs from /etc/rpi-issue"
[ "$(sed -n 2p "$work/root/etc/rpi-issue" | sed 's/.*, //')" = stage-mfruitos ] ||
	fail "rpi-issue: the image was not exported from stage-mfruitos: $(sed -n 2p "$work/root/etc/rpi-issue")"
[ "$(basename "$base")" = "image_$release-mfruitos" ] ||
	fail "file name $(basename "$xz_file"), want image_$release-mfruitos.img.xz"
ok "hostname mfruit, rpi-issue: $(sed -n 1p "$work/root/etc/rpi-issue"), pi-gen ${pinned%"${pinned#???????}"}, exported from stage-mfruitos"

# A copy of the image's os-release beside it, for the release's name and notes.
link=$(readlink "$work/root/etc/os-release" || true)
case $link in
	'') os_release=$work/root/etc/os-release ;;
	/*) os_release=$work/root$link ;;
	*) os_release=$work/root/etc/$link ;;
esac
cp "$os_release" "$dir/os-release" || fail "cannot copy the image's os-release"

# mfruitos-boot-config's block at the top of config.txt, and the splash options.
[ "$(sed -n 1p "$work/boot/config.txt")" = "# >>> mfruitos-boot-config >>>" ] ||
	fail "config.txt does not start with the mfruitos-boot-config block"
grep -qx 'include mfruitos-config.txt' "$work/boot/config.txt" || fail "config.txt does not include mfruitos-config.txt"
[ -f "$work/boot/mfruitos-config.txt" ] || fail "boot partition has no mfruitos-config.txt"
for o in quiet splash plymouth.ignore-serial-consoles; do
	grep -Eq "(^| )$o( |\$)" "$work/boot/cmdline.txt" || fail "cmdline.txt has no $o: $(cat "$work/boot/cmdline.txt")"
done
ok "boot partition: the mfruitos-boot-config block and include file, quiet splash on cmdline.txt"

# In the image: os-release, the packages and APT.
sudo tar -C "$work/root" --numeric-owner -cf - . | docker import - "$tag" >/dev/null
docker run --rm -v "$top/tests/image":/t:ro "$tag" sh /t/inside.sh
"$top/tests/image/first-boot.sh" "$tag"

echo "check-image: kernel $(field kernel_version), Debian $(field debian_version)"
echo "check-image: all checks passed"

#!/bin/sh
# Checks an image that build/image.sh made, without booting it:
#
#   tests/image/check-image.sh build/out/image
#
# It reads the one .img.xz in the folder, its .os.json and pi-gen's build.log:
# the checksums and sizes in .os.json, the partition table, the boot files
# and the root file system's identity. It needs sudo to loop-mount the
# partitions read-only (CI has it). Booting it is the device test.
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
cleanup() {
	for m in "$work/boot" "$work/root"; do
		if mountpoint -q "$m" 2>/dev/null; then sudo umount "$m"; fi
	done
	rm -rf "$work"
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
case $(basename "$base") in
	image_"$release"-mfruitos*) ;;
	*) fail "file name $(basename "$xz_file") does not start with image_$release-mfruitos" ;;
esac
ok "hostname mfruit, rpi-issue: $(sed -n 1p "$work/root/etc/rpi-issue"), pi-gen ${pinned%"${pinned#???????}"}, $(sed -n 2p "$work/root/etc/rpi-issue" | sed 's/.*, //')"

# For the record: what the image calls itself now.
echo "check-image: os-release: $(grep '^PRETTY_NAME=' "$work/root/etc/os-release")"
echo "check-image: kernel $(field kernel_version), Debian $(field debian_version)"
echo "check-image: all checks passed"

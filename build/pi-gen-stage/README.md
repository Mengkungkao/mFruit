# pi-gen stage

The mFruit OS image is built by Raspberry Pi's
[pi-gen](https://github.com/RPi-Distro/pi-gen): Raspberry Pi OS Lite's stages
(stage0 to stage2), then this folder as the last stage, `stage-mfruitos`.

| File | Does |
|---|---|
| `prerun.sh` | Starts the stage from stage2's root file system |
| `00-mfruitos-archive/` | Adds the mFruit OS archive to APT as [docs/convert.md](../../docs/convert.md) does, then runs `apt-get update` |
| `01-mfruitos-packages/00-packages-nr` | Installs `mfruitos-minimal`, `-archive`, `-boot-config`, `-plymouth-theme`, `-pi-dev` and `-firstboot` from the archive, and Thonny, without their recommended packages (see below) |
| `EXPORT_IMAGE` | Makes this stage the one that exports the image |
| [`../pi-gen-config`](../pi-gen-config) | pi-gen's config: `IMG_NAME=mfruitos`, `TARGET_HOSTNAME=mfruit`, the stage list, xz compression |
| [`../image.sh`](../image.sh) | Runs the build |

The packages come from the published archive's `trixie` suite, so the image
gets the released versions, not the ones in this checkout. A package has to be
released and promoted ([packages/README.md](../../packages/README.md#release))
before a new image has it.

`00-mfruitos-archive/files/` links to the source file in `mfruitos-archive`
and to the key and `dearmor.sh` in `mfruitos-keyring`. `00-run.sh` writes the
key and the source file byte for byte as those packages install them, so dpkg
takes both over when the packages are installed, without a question about a
changed configuration file.

## Image size

Raspberry Pi Imager writes every byte of the unpacked image to the card and
then reads it all back, so the image is kept small:

- **No recommended packages.** pi-gen installs a `-nr` list with
  `--no-install-recommends`. What the packages of `mfruitos-pi-dev` recommend
  is mostly Qt 5 and OpenGL for Picamera2's preview window and dialogs for
  Thonny, all of which need a desktop (Thonny itself, which `mfruitos-pi-dev`
  recommends, is on the list by name); without them the root file system holds about
  500 MB less. Nothing in the examples uses them, and `sudo apt install
  <package>` adds any of them later.
- **Less free space.** pi-gen leaves 20% of the root file system's size plus
  200 MB free. `build/image.sh` changes that one line in its copy of pi-gen
  to 10% plus 200 MB, which is plenty for the first boot, when the partition
  grows to fill the card.

## pi-gen version

`build/pi-gen` is a git submodule on pi-gen's `arm64` branch, which builds the
64-bit Trixie images. It is pinned to commit
`ac7da68984dee90bee0e581a3dd2af067ec824bd` (2026-11-30). Raspberry Pi's tag
`2026-12-16-raspios-trixie-arm64` is on that commit, so it is the pi-gen that
built Raspberry Pi OS Lite 2026-12-16, the image the conversion test starts
from ([tests/conversion/raspios.env](../../tests/conversion/raspios.env)).

To move to a newer pi-gen, take the commit of a newer `raspios-trixie-arm64`
tag, then update this paragraph and the image in `raspios.env` to match:

```sh
git -C build/pi-gen fetch origin
git -C build/pi-gen checkout <commit>
git add build/pi-gen
```

## Building

```sh
git submodule update --init build/pi-gen
build/image.sh
```

The image lands in `build/out/image/` as `image_<date>-mfruitos.img.xz`,
with pi-gen's `.info` (the package list), `.os.json` (sizes and checksums for
Raspberry Pi Imager) and the build logs. pi-gen runs in a privileged Docker
container, because it needs loop devices; when the user cannot reach Docker,
its `build-docker.sh` uses `sudo docker`. On an arm64 machine the build is
native.

`build/image.sh` leaves the submodule untouched: it copies the pinned commit to
`build/out/pi-gen/`, adds this folder as `stage-mfruitos` (the files its links
point to included, since the container cannot see `packages/`) and the config
as `config`, puts `SKIP_IMAGES` in stage2 so that only this stage exports an
image, and runs pi-gen's `./build-docker.sh` there. After a failed build,
pi-gen keeps its container: `CONTINUE=1 build/image.sh` runs the build again
on the work kept in it, and `docker rm -v pigen_work` throws it away.

`tests/image/check-image.sh build/out/image` checks the result without booting
it, and runs `tests/image/inside.sh` in a container made from the image's root
file system to check os-release, the packages and APT. Then
`tests/image/first-boot.sh` boots that root file system twice with systemd,
to check the mFruit OS first boot.

## First boot

Raspberry Pi OS Lite's first boot is in the image unchanged: cloud-init reads
the settings Raspberry Pi Imager writes to the boot partition (user, Wi-Fi
and its country, SSH, locale), and without them Raspberry Pi's user setup
dialog asks for a user. `mfruitos-firstboot` only adds the mFruit OS extras,
and turns cloud-init off once it has set up the first boot, so that later
boots do not wait for it; see
[its README](../../packages/mfruitos-firstboot/README.md). The **Image** workflow builds and checks the image on GitHub's arm64
runners whenever these files change.

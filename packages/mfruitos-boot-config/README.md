# mfruitos-boot-config

The mFruit OS settings in the Raspberry Pi boot files, added with Raspberry
Pi's own mechanisms: an `include` file and conditional filters in
`config.txt`, and options on the `cmdline.txt` line. Nothing a user wrote is
ever changed or overwritten.

Changes to `config.txt` and `cmdline.txt` take effect at the next reboot.

## What it adds

**`/boot/firmware/mfruitos-config.txt`**: the mFruit OS firmware settings.
For now this is one setting: `disable_splash=1`, which hides the firmware's
rainbow square so that the mFruit OS boot splash is the first picture on the
screen.

**A block at the top of `/boot/firmware/config.txt`** that includes it:

```ini
# >>> mfruitos-boot-config >>>
# mFruit OS settings are in mfruitos-config.txt. Do not edit this block:
# the mfruitos-boot-config package manages it. Put your own settings
# below it; a setting below overrides the same one in mfruitos-config.txt.
[all]
include mfruitos-config.txt
[all]
# <<< mfruitos-boot-config <<<
```

The block goes at the top because the firmware reads `config.txt` from top to
bottom and a later setting wins. Every line the user wrote, before or after
the package was installed, comes after the block, so the user's own settings
always override the mFruit OS ones. The block ends with `[all]`, so the
user's lines are never caught by a filter section of the include file.

**`quiet splash plymouth.ignore-serial-consoles` on the `cmdline.txt` line**,
the same options raspi-config's "Splash Screen" setting uses. Only options
that are not on the line already are added, at its end.

## The rules it follows

- **It never changes a line it did not write.** Text before and after the
  block, and the rest of the `cmdline.txt` line, keep every byte, including
  Windows line endings and a missing final newline.
- **Removing the package** (`apt remove`) takes out the block, the include
  file and the options it added. The files are then exactly as they would be
  without it, plus whatever the user changed meanwhile.
- **What the user takes out stays out.** If the user deletes the block, the
  include file or a splash option, upgrades do not bring it back. raspi-config
  "Splash Screen: No" works.
- **What the user edits stays as edited.** If the block or the include file
  has been changed, upgrades leave it alone and print a warning. Lines the user
  added inside the block are kept when the package is removed.
- **Damaged markers stop it.** If the block's first or last line is missing
  or repeated, it changes nothing in `config.txt` and prints a warning.
- **No boot partition, no change.** In a container or a chroot without
  `/boot/firmware/config.txt`, installing does nothing to the boot files.
- Files on the boot partition are written to a temporary file, flushed, and
  renamed into place. FAT has no journal, so this makes a power cut in the
  middle of an update unlikely to leave a half-written file, not impossible.

`/var/lib/mfruitos-boot-config/` records what the package added and a
checksum of what it wrote. That is how it tells its own text from the user's.

## Rules for mfruitos-config.txt

`tests/test_boot_config.py` checks these:

- **No `dtoverlay` lines.** The file is read before the rest of `config.txt`,
  and a `dtparam` line belongs to the `dtoverlay` line before it, so an
  overlay here would take over the user's `dtparam` lines.
- **No settings the bootloader reads** (`gpu_mem`, `total_mem`, `start_x` and
  the others listed under `include` in Raspberry Pi's config.txt
  documentation): they only work in `config.txt` itself.
- **End every filter section with `[all]`.** A setting for one board goes
  under `[pi4]` (Pi 4B, 400, CM4) or `[pi5]` (Pi 5, 500, CM5), then `[all]`.
  The board-specific value itself belongs in `hardware/profiles/`.
- **Lines of at most 98 characters**, the firmware's limit.
- Keep `config.txt` well under 16 KiB in total: a Raspberry Pi 5 does not
  boot with a larger file. The package warns if the file grows past that.
- Comments must not look like `name=value`. raspi-config rewrites a
  commented-out `#name=...` line when it sets `name`.

## For other packages

Another package can bring firmware settings of its own, as
`mfruitos-whisplay-drivers` does: it installs them as
`/usr/share/<package>/<file>`, depends on this package from version 0.2, and
runs this in its `postinst`, and with `revert` in its `prerm`:

```sh
/usr/lib/mfruitos-boot-config/boot-config --owner <package> --include <file> apply
```

It gets a block and an include file of its own, by the rules above.
`cmdline.txt` is left alone.

## Not handled

- The `cmdline=` setting and `os_prefix` in `config.txt`, which can point the
  firmware at another cmdline file. The package edits `cmdline.txt` only.
- A boot partition that is not mounted when the package is removed. The
  package then says so and leaves the boot files as they are.

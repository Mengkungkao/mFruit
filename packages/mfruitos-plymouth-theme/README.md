# mfruitos-plymouth-theme

The mFruit OS boot splash: the mFruit OS logo just above the middle of a black
screen, with a spinner below it. It shows while the system starts, shuts down
and reboots. During offline updates a progress bar takes the spinner's place.

It is a Plymouth theme for Plymouth's `two-step` module, from Debian's
`plymouth-themes` package. The PNG images are drawn at build time from the SVG
sources in `logo/` and `images/`. `logo/mfruitos-logo.svg` is a copy of the
logo in `mfruitos-branding`, and a test keeps the two the same.

Text, which Plymouth shows below the spinner only when something sends it,
such as a message from fsck or a disk password prompt, is in Inter
(`fonts-inter`).

## When it shows

Plymouth draws a graphical splash only when the kernel command line has
`splash`. On a Raspberry Pi, `mfruitos-boot-config` adds `quiet splash
plymouth.ignore-serial-consoles` to `cmdline.txt`, so this package recommends
it. `disable_splash=1` from the same package hides the firmware's rainbow
square, so the logo is the first picture on the screen.

## Setting the theme

The package sets the theme the way Raspberry Pi's own splash package
(`rpd-plym-splash`) does: with `plymouth-set-default-theme`, which writes
`Theme=mfruitos` to `/etc/plymouth/plymouthd.conf`. Plymouth loads the theme
from the initramfs, so the package then runs `update-initramfs -u`. Run from a
package script, that only queues a rebuild for the end of the dpkg run. There,
Raspberry Pi's initramfs-tools rebuilds the initramfs of every kernel flavour
(Pi 4 and Pi 5).

- **First install** (or the first since the package was removed): the theme
  becomes `mfruitos`. The package keeps a copy of `plymouthd.conf` from before
  in `/var/lib/mfruitos-plymouth-theme/`.
- **Upgrade**: if the theme is still `mfruitos`, the initramfs is rebuilt with
  the new images. If someone chose another theme since, nothing changes.
- **Removal**: if the theme is still `mfruitos`, `plymouthd.conf` goes back to
  the copy from before installation when nobody has changed it since. If it
  has been changed, only the `Theme=` line is taken out
  (`plymouth-set-default-theme --reset`). Either way the initramfs is rebuilt.
  If another theme is set, removal leaves it.

## In the initramfs

The splash at boot is drawn from the initramfs, so the theme has to be in it.
Plymouth's own initramfs hook copies the theme that is set. The package adds a
second hook, `/usr/share/initramfs-tools/hooks/mfruitos-plymouth-theme`, which
runs after Plymouth's and fixes two things in that copy:

- Plymouth's hook copies desktop-base's Debian logo over `watermark.png` of
  every `two-step` theme, whenever desktop-base is installed. The hook puts
  the mFruit OS logo back.
- Plymouth's hook adds only the default font. The hook adds Inter.

When another theme is set, the hook does nothing. At shutdown and reboot the
splash is drawn from the installed files, not from the initramfs.

To check what the initramfs holds on a Pi 4 (on a Pi 5 the file is
`initramfs_2712`):
`lsinitramfs /boot/firmware/initramfs8 | grep -e mfruitos -e Inter`.

## Choosing a theme

To choose another theme: `sudo plymouth-set-default-theme -R <name>`.
To choose this one again: `sudo plymouth-set-default-theme -R mfruitos`.

To see the splash without rebooting, from a text console (not over SSH):

```sh
sudo plymouthd; sudo plymouth show-splash; sleep 5; sudo plymouth quit
```

## Known limits

- **raspi-config's "Splash Screen" setting** works only when Raspberry Pi's
  `pix` theme is installed: it checks for
  `/usr/share/plymouth/themes/pix/pix.script` before it changes `cmdline.txt`.
  Without it, raspi-config says the splash screen is not installed. Turning
  the splash off still works by taking `splash` out of `cmdline.txt`.
- **Raspberry Pi OS desktop images** have `rpd-plym-splash`. Each time that
  package is upgraded, it runs `plymouth-set-default-theme -R pix` when
  `splash` is on the kernel command line, and that puts `pix` back. Raspberry
  Pi OS Lite, the base for converting to mFruit OS, does not have it.
- The logo is 160 pixels and the spinner 40 pixels at any screen size. On a
  screen less than about 300 pixels high, such as the Whisplay HAT's, they
  overlap. That screen comes in a later task.
- `plymouth-themes`, which has the `two-step` module, also brings in
  `plymouth-label` and the Cantarell and DejaVu fonts. Plymouth's hook puts
  DejaVu Sans in the initramfs as its default font, beside Inter.

## Tests

`tests/test_plymouth_theme.py` checks the theme file, the initramfs hook and
the drawn images. `tests/test_plymouth_theme_dpkg.py`, which `make pkgtest`
runs as root in a throwaway container, installs the package with apt and
checks how it sets and gives back the theme. It builds an initramfs with
`mkinitramfs`, with a stand-in for desktop-base's logo, once without the hook
and once with it, and checks that the hook puts the mFruit OS logo and Inter
in. It then runs the real `plymouthd`, with its X11 renderer, on a 1920x1080
virtual screen in boot, shutdown and reboot mode, and sends it a message. It
checks where the logo is, that the spinner turns, that the message is below
it and that the rest is black, and saves the screenshots to
`build/out/pkgtest/`.

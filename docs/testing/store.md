# mFruit Store on a Raspberry Pi 4 Model B

The phase check of the App Store prompt, on real hardware.

## Phase check

It passes when all of this is done from mFruit Store, without a terminal on
the Pi:

| | The sample app, Hello | A Debian package, Galculator |
|---|---|---|
| Install and open | yes | yes |
| Update | yes | yes |
| Go back to the version before | yes | no: the archive has one version only |
| Remove | yes | yes |

1. Hello and Galculator must not be installed: remove them in mFruit Store.
2. Log in on the Pi's screen. The Pi needs the internet.
3. From the computer, run `tests/device/store-phase.sh <user>@<address>` and
   do what it says. It takes about 10 minutes, and uses no pins and no board.
   It checks each step with `mfruit-app` and `dpkg-query`, and puts an older
   version of each there itself, for something to update.
4. Write the result below.

`tests/device/mfruit-store.sh` goes into detail for Debian's packages, and
`tests/device/apps.sh` for apps in mFruit OS's own format and a power cut.

## Results

**2027-01-02, 23:19 to 23:23: passed.** By the owner at the screen of a
Raspberry Pi 4 Model B Rev 1.5 with mFruit OS 0.1 and kernel
6.18.65+rpt-rpi-v8, with `mfruitos-store` 0.14, `mfruitos-apps` 0.5,
`mfruitos-system` 0.18 and PackageKit 1.3.1-1+deb13u1.

- Hello 1.0 was installed from the catalogue, opened and removed. An older
  one, 0.9, was updated to 1.0 and taken back to 0.9 with Go Back, which asked
  first and then offered 1.0 as an update. 0.9 opened, and was removed.
- Galculator 2.1.4-2 was installed, opened, updated from a lower version
  number, and removed.
- No package was left broken, and mFruit Store's log has no QML warnings.

A run a minute earlier stopped before the first step, because Hello was still
installed.

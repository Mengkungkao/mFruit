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

Not run yet.

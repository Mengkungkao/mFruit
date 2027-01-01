# Whisplay HAT Plus driver: plan

**Goal:** PiSugar's own demo runs on mFruit OS from our packages.

**Spec:** [2027-01-01-whisplay-drivers-design.md](../specs/2027-01-01-whisplay-drivers-design.md)

- [x] `mfruitos-boot-config` 0.2: `--owner PACKAGE --include FILE` gives
  another package a block and a file of its own (`tests/test_whisplay.py`)
- [x] The HAT's facts in `hardware/profiles/whisplay-hat-plus/`, and a test that
  the overlay, the settings and labwc's configuration agree with them
- [x] `mfruitos-whisplay-drivers`: upstream with checksums, DKMS, overlay,
  settings; `mfruitos-whisplay-demo`
- [x] `tests/conversion/whisplay.sh`: both modules for every kernel of Raspberry
  Pi OS, in CI
- [ ] CI passes (push: ask the owner)
- [ ] `tests/device/whisplay.sh` passes on the Pi 4B with the HAT on, with the
  owner; then STATUS

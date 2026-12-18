# Status

| Status | Meaning |
|---|---|
| IMPLEMENTED | The code exists. |
| AUTOMATED | CI tests it and the tests pass. |
| DEVICE VERIFIED | Tested on a named board, with the date. A build is not a device test. |

Nothing here is DEVICE VERIFIED yet.

| Item | Status | Evidence |
|---|---|---|
| Repository layout | IMPLEMENTED | The folders in [AGENTS.md](AGENTS.md) exist. |
| Build container (`build/Dockerfile`, `make package`) | AUTOMATED | [CI run 50253034153](https://github.com/Mengkungkao/mFruit/actions/runs/50253034153), 2026-12-18: the image builds on `ubuntu-24.04-arm`. |
| `mfruitos-hello` sample package | AUTOMATED | Same run: source and arm64 packages built, no lintian errors or warnings. The built program ran on an arm64 Ubuntu machine. Not installed on a Pi yet. |
| Hardware guard (`tests/hardware-guard.sh`) | AUTOMATED | Same run: the guard passes and its 9 tests pass. |
| CI (`.github/workflows/ci.yml`) | AUTOMATED | Same run, on pull request #1. |
| Signing key procedure ([security/keys.md](security/keys.md)) | AUTOMATED | [CI run 50259204052](https://github.com/Mengkungkao/mFruit/actions/runs/50259204052), 2026-12-18, on pull request #2: `tests/test_keys_doc.py` runs every marked command block with a throwaway key, and its 12 tests pass on Debian Trixie (GnuPG 2.4.7, sqv 1.3.0, the verifier APT uses). They also pass on Ubuntu 24.04 with GnuPG 2.4.4, without the sqv test. The revocation steps in "The CI copy has leaked" are typed by hand and not run by the test. Nobody has followed the page with a real key yet. |
| Real archive signing key | Not started | The owner creates it with [security/keys.md](security/keys.md). Until then CI signs with the throwaway test key. |
| Throwaway test key | IMPLEMENTED | Made on 2026-12-18 with the page's test-key block. The public key is in `packages/mfruitos-keyring/keys/`; the CI copy of the subkey is the `MFRUITOS_ARCHIVE_SIGNING_KEY` secret of the `archive` environment (branch `main` and tags `mfruitos-*/*` only). It expires 2027-12-18. Only test devices should trust it. |
| Archive tools (`build/archive/`) | AUTOMATED | [CI run 50283860064](https://github.com/Mengkungkao/mFruit/actions/runs/50283860064), 2026-12-18, on pull request #2: `tests/test_archive.py` publishes with `publish.sh` to a local git repository and reads the result with APT as an ordinary user, and with sqv: empty archive, release to `trixie-testing`, promotion to `trixie`, a newer version, refused changes, a damaged archive, two runs at once, waiting for GitHub Pages while another run pushes, and a source package for every binary. |
| Base packages (`mfruitos-keyring`, `-archive`, `-branding`, `-minimal`) | AUTOMATED | Same run: built with sbuild in a clean Trixie arm64 chroot, no lintian errors or warnings. |
| Conversion test (`tests/conversion/`) | AUTOMATED | CI run 50283860064: in a container made from the Raspberry Pi OS Lite 2026-12-16 arm64 image, the commands of [convert.md](convert.md) install `mfruitos-minimal` from a test archive served at the real address. os-release shows mFruit OS with `ID_LIKE=debian`, `apt-get update` has no errors or warnings, a full upgrade would do the same as before the conversion and downgrade nothing, no other package changed, and raspi-config, gpiozero and vcgencmd are present. Removing and reinstalling also pass. A container has no Pi hardware and does not reboot: `vcgencmd version` and `pinout` run only in the device test. |
| Published archive (https://mengkungkao.github.io/mFruit/) | AUTOMATED | 2026-12-18: [Sign the archive again run 50285110522](https://github.com/Mengkungkao/mFruit/actions/runs/50285110522) made the empty archive, signed with the test key, and `wait-for-pages.sh` checked it over HTTPS. Signed with the throwaway test key, so not for users yet. The archive was also read from the Jetson (arm64 Ubuntu 24.04) by APT as an ordinary user, with the files from `mfruitos-archive`: `apt-get update --error-on=any` is clean, `mfruitos-*` get priority 1001, and `apt-get source` finds a source package for each. A Pi has not read it yet: it was offline. |
| Base packages in the archive | AUTOMATED | 2026-12-18: `mfruitos-keyring`, `-archive`, `-branding` and `-minimal` 0.1 are in `trixie-testing` and `trixie`, each with its source package. |
| CI publishing (tag to `trixie-testing`) | AUTOMATED | 2026-12-18: the tags `mfruitos-{keyring,archive,branding,minimal}/0.1` on 67c333f each started **Publish package** ([50285797392](https://github.com/Mengkungkao/mFruit/actions/runs/50285797392), [50285804389](https://github.com/Mengkungkao/mFruit/actions/runs/50285804389), [50285810428](https://github.com/Mengkungkao/mFruit/actions/runs/50285810428), [50285818960](https://github.com/Mengkungkao/mFruit/actions/runs/50285818960)): sbuild, lintian, signed push, and the check of what GitHub Pages serves, with no manual step. The four ran at the same time, but none had to retry its push, so only the local tests cover a retry. A push of more than three tags starts no workflow, so tags are pushed one by one. |
| Promotion to `trixie` (manual button) | AUTOMATED | 2026-12-18: [Promote to stable run 50286826801](https://github.com/Mengkungkao/mFruit/actions/runs/50286826801), started from the API with the four package names. |
| Conversion on a real Pi 4B (`tests/device/convert-pi.sh`) | IMPLEMENTED | Not run. It needs a card flashed with stock Raspberry Pi OS Lite. |

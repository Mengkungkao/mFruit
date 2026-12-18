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
| `mfruitos-boot-config` (config.txt block and include file, splash options in cmdline.txt) | AUTOMATED | [CI run 50265570106](https://github.com/Mengkungkao/mFruit/actions/runs/50265570106), 2026-12-18, branch `pi-boot-config`: the package builds with no lintian errors or warnings. `tests/test_boot_config_dpkg.py` installs, reinstalls, removes, reinstalls and purges it with dpkg on pi-gen's stock Trixie boot files plus user lines and user edits made while installed. Every user line comes back byte for byte, and its 2 tests pass. `tests/test_boot_config.py` (45 tests) covers the edge cases. Not installed on a Pi yet: that the firmware reads the include file and that a later line in config.txt overrides it are untested on hardware. |
| Real archive signing key | Not started | The owner creates it with [security/keys.md](security/keys.md). Until then CI uses a throwaway test key, which does not exist yet either. |

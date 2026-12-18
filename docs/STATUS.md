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
| Build container (`build/Dockerfile`, `make package`) | IMPLEMENTED | Not run yet. Its package names were checked against the Debian Trixie arm64 index on 2026-12-18. |
| `mfruitos-hello` sample package | IMPLEMENTED | Not built as a package yet. The program compiles and runs. |
| Hardware guard (`tests/hardware-guard.sh`) | IMPLEMENTED | Its 9 tests pass on an arm64 Ubuntu 24.04 machine, outside the container. |
| CI (`.github/workflows/ci.yml`) | IMPLEMENTED | No run yet. |

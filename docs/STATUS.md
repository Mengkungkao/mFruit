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

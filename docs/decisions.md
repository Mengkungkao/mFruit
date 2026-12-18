# Decisions

These decisions are fixed. Change one only when the owner asks, and record the
change here with its date. Source: the "Fixed decisions" list in
[AGENTS.md](AGENTS.md).

| Area | Decision |
|---|---|
| Base | Debian Trixie arm64 plus the Raspberry Pi archive |
| Kernel, firmware, Pi tools | Raspberry Pi's packages, as shipped |
| Image build | pi-gen |
| Installation | Raspberry Pi Imager |
| APT archive | reprepro, hosted on GitHub Pages |
| Package builds | sbuild |
| Login and session | greetd, labwc, Wayland |
| User interface | Qt 6 and QML, with LayerShellQt |
| IPC and privilege | D-Bus and polkit |
| Init and services | systemd |
| CI | GitHub Actions on arm64 runners |
| Updates | APT only, until 1.0 |

## Decided since

| Date | Decision |
|---|---|
| 2026-12-18 | This repository starts from scratch. The Whisplay edition code from the earlier MFruitOS repository is not imported. |
| 2026-12-18 | Every package mFruit OS builds is named `mfruitos-*`. See [identity.md](identity.md). |
| 2026-12-18 | The archive's suites are `trixie` (stable) and `trixie-testing`, named after the Debian release, like the Raspberry Pi archive. All mFruit OS releases on Trixie share them; the next Debian release gets new suites. The owner chose this over `acerola`. |
| 2026-12-18 | A package release is the git tag `<source package>/<version>` on a commit on `main`, with the version written as DEP-14 says. CI publishes it to `trixie-testing`; the **Promote to stable** workflow copies it to `trixie`. |
| 2026-12-18 | The `gh-pages` branch holds one commit without history, replaced on every publish, so that old packages do not grow the repository. |
| 2026-12-18 | `mfruitos-branding` takes over `/etc/os-release` and `/etc/issue` with `dpkg-divert`, without replacing `base-files`. `/usr/lib/os-release` stays Debian's. |

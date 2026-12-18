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

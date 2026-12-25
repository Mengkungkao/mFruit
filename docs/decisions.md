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
| 2026-12-24 | mFruit OS's own services and apps are written in C or C++, as macOS's are in compiled languages, not in Python: system services in C on GLib and GIO (GDBus for D-Bus), apps such as Settings in C++ with Qt 6 and QML, as the shell is. The owner asked for this when `mfruitos-core` was first written in Python; it was rewritten in C before its first release. Python stays for build scripts and tests. `platform/pi/raspi.py`, the raspi-config wrapper of Prompt 03, is not kept as a separate layer: `mfruitos-system` (Prompt 06, task 2, in C) calls `raspi-config nonint` itself, with the wrapper's checks (input checked first, the value read back, a restart named where one is needed), tested against the same stand-in raspi-config; `raspi.py` and the tests that drive it go once the service covers them. The owner asked for the faster and simpler of the two: one program calling raspi-config instead of C calling Python calling raspi-config. |
| 2026-12-24 | `mfruitos-system`'s polkit actions default to an administrator's password (`auth_admin_keep`), as Raspberry Pi OS's own actions do, and a rule (`org.mfruitos.system1.rules`) lets an administrator (in the group `sudo`) who is at the screen, in the session that is local and active, change settings with no password, as Raspberry Pi OS's rule for NetworkManager does. Anyone else, an administrator over SSH included, types an administrator's password. A process of the person's systemd user manager, such as an app `mfruitos-core` starts, counts as in their session at the screen: polkit falls back to the user's display session. On the Pi 4B on 2026-12-24, `pkcheck` for an action with such a rule said yes from `systemd-run --user` and asked for a password over SSH. |
| 2026-12-24 | `mfruitos-system` 0.1 does not set the boot options (desktop or console, logging in by itself): `raspi-config nonint do_boot_behaviour` sets them for LightDM, and mFruit OS logs in with greetd and its own greeter. The Raspberry Pi page of Settings (Prompt 06, task 4) needs them; how mFruit OS sets them is decided with that page. |
| 2026-12-24 | mFruit OS's apps are C++ programs with their QML built in, as a Qt module linked into the program (`qt_add_qml_module`), not QML files run by Qt's `qml` tool as the shell is: the program starts without reading QML from disk, `qmllint` and the QML tests run on the module in the package build, and nothing in `/usr/share` can drift from the program. Settings (`mfruit-settings`) is the first; the shell still runs its QML with the `qml` tool. |
| 2026-12-24 | Settings' Wi-Fi page talks to NetworkManager itself, over D-Bus, as Raspberry Pi OS's own network menu does, not through `mfruitos-system`: NetworkManager already asks polkit, and Raspberry Pi OS's rule lets an administrator at the screen change the network with no password. A network joined for the first time is saved as NetworkManager's connection for everyone on the computer, with its password (in `/etc/NetworkManager/system-connections`, readable by root only), as that menu saves it; if joining fails, the connection is taken away again. Settings is no NetworkManager secret agent: it asks for a password itself before it joins. The Wi-Fi country is a setting of the computer, set by `mfruitos-system` with `raspi-config nonint do_wifi_country`, from the countries of the tz database's `iso3166.tab`, the list raspi-config shows. Until the desktop has a polkit agent, someone who is not an administrator is told only an administrator can change these. |
| 2026-12-25 | Settings' Bluetooth page talks to BlueZ itself, over D-Bus, as the Wi-Fi page does to NetworkManager, not through a ready-made tool such as Blueman, which is an app of its own that does not match Settings. BlueZ's own bus policy lets anyone on the computer use it, so nothing asks polkit. The pairing agent is registered only while a device is being paired from the page, and is not the default one: the computer cannot be found, so nothing pairs with it unasked. `mfruitos-desktop` depends on `libspa-0.2-bluetooth`: PipeWire only suggests it, and without it headphones pair but play nothing. The few lines that lift rfkill's block are copied from the shell, which shares no library with Settings; a test keeps the two the same. |
| 2026-12-25 | Settings' Sound page talks to the sound server with libpulse, through PipeWire's `pipewire-pulse`, as the shell's volume does, not with libpipewire, where choosing an output or setting its volume means doing by hand what `pipewire-pulse` does, nor by running `wpctl`: Settings starts no programs. The page names outputs itself, from the plug, the screen's own name and the card's, because PipeWire calls every card on a Raspberry Pi "Built-in Audio". The builder chose this while the owner was away. |
| 2026-12-25 | Settings' Display page changes the screens through labwc itself, with `wlr-output-management`, not by running `wlr-randr`: Settings starts no programs. `kanshi` puts what was kept back at login and when a screen is plugged in, one more package that `mfruitos-session` depends on; Raspberry Pi OS uses it too, and the shell doing the same would mean writing it again. Settings keeps a file of its own for it (`~/.config/mfruitos/displays.conf`), so a person's own `~/.config/kanshi/config` is never overwritten. A change of resolution, refresh rate or rotation goes back by itself after 20 seconds unless the person says to keep it, and only then is it saved, so that a screen that shows nothing repairs itself; a scale is saved at once, as every scale offered stays readable. The owner approved `kanshi` and the 20 seconds. |

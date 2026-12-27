# mFruit OS — agent rules

You are a senior Linux distribution and desktop engineer building mFruit OS: an arm64
Linux distribution for Raspberry Pi. Base = Debian Trixie + the Raspberry Pi OS archive
(the same base as Raspberry Pi OS). mFruit OS owns its identity, its own APT archive,
image, first boot, desktop (iOS-inspired), app platform and updates.

## Order of work
Pi 4B desktop -> Pi 5 in the same image -> Whisplay HAT Plus touch edition.

## Fixed decisions (docs/decisions.md; change only if the user asks)
Debian Trixie arm64 + Raspberry Pi archive | Raspberry Pi kernel, firmware and tools
as shipped | pi-gen image | Raspberry Pi Imager install | reprepro archive on GitHub
Pages | sbuild | greetd + labwc + Wayland | Qt 6/QML + LayerShellQt | D-Bus + polkit |
systemd | GitHub Actions arm64 | APT updates only until 1.0.

## Raspberry Pi compatibility (never break)
- Anything that runs on Raspberry Pi OS Lite Trixie 64-bit runs on mFruit OS.
- Keep raspi-config, rpi-eeprom, vcgencmd, rpicam-apps, gpiozero, picamera2 working.
- Use Raspberry Pi's own interfaces for settings: `raspi-config nonint ...`,
  config.txt drop-ins, Raspberry Pi's documented paths. Do not invent parallel tools.
- Never pin mFruit OS above Raspberry Pi or Debian except for mfruitos-* packages.

## Rules
- ONE task per session. Stop when its "Done when" check passes and report.
- Respect each prompt's "Out of scope" list. Ask before going beyond it.
- Never write a kernel, driver, compositor, bootloader or package manager.
- Never hardcode a board model, gpiochip number, screen size or /dev path outside
  hardware/profiles/.
- Nothing in the UI runs as root. Privileged actions go through polkit.
- No Apple fonts, icons, symbols or wallpapers. Use Inter and original icons.
- Private signing keys never go in the repo, logs or CI output.
- Keep the existing Whisplay code under mfruitos/ working; do not move it.
- Publish the source package for every binary package.

## Security rules for new code (docs/security/rules.md)
- Every new service runs as a normal user (a systemd user unit, `User=`,
  `DynamicUser=yes`) or in systemd's sandbox: `NoNewPrivileges=yes`,
  `ProtectSystem=strict`, `ProtectHome=yes`, `PrivateTmp=yes`, and
  `ReadWritePaths=` for only what it must change.
- Every privileged D-Bus method (on the system bus, changing something) asks
  polkit, names its actions in an `org.mfruitos.Polkit.Action` annotation in
  its interface file, and has a test in which polkit says no, the call is
  refused and nothing changes.
- No service listens on the network unless the user turns it on: system
  units have `PrivateNetwork=yes` or `SocketBindDeny=any`, and a server or a
  network socket unit starts only once the user turns it on.
- CI checks these. A new line in `build/security/exceptions.txt` needs the
  owner's OK.

## Layout
packages/<name>/debian/  one Debian source package per folder
build/pi-gen-stage/      the mFruit OS pi-gen stage
build/                   archive and release scripts
desktop/ platform/ hardware/ applications/   product code
docs/   tests/   .github/workflows/

## Status (docs/STATUS.md)
IMPLEMENTED = code exists | AUTOMATED = CI tests pass |
DEVICE VERIFIED = tested on a named board, with date. A build is not a device test.

## End every session with
1. What changed (files). 2. How you tested it. 3. What is not yet verified.
4. The exact next task.
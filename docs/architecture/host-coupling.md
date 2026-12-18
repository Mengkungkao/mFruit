# Host coupling audit

Date: 2026-12-18. Commit audited: `4a3a6b0` (`main`), on branch `distro`.
Rechecked the same day at `924fd95`, after the build container and CI were
added: see [Recheck at 924fd95](#recheck-at-924fd95).

This audit lists every place in the code that assumes Whisplay hardware, runs as
root, or hardcodes a path, chip, board model or screen size. It records findings
only. No code was changed.

## Result

**No findings.** At `4a3a6b0` the repository holds two files, and neither is code:

- `README.md`: a one-line heading.
- `docs/AGENTS.md`: the rules for agents working on mFruit OS.

The Whisplay edition code (`mfruitos/`) is not in this repository. On 2026-12-18
the owner decided to start mFruit OS here from scratch and not import that code,
so it is outside this audit.

## Matches that are not findings

Each search hit is a line of `docs/AGENTS.md` that says what code must or must
not do. None of them assumes any hardware.

| file:line | Matched | What the line is |
|---|---|---|
| `docs/AGENTS.md:9` | Pi 4B, Pi 5, Whisplay HAT | The order of work |
| `docs/AGENTS.md:19` | gpiozero | A Raspberry Pi tool that must keep working |
| `docs/AGENTS.md:28` | gpiochip | The rule against hardcoding hardware |
| `docs/AGENTS.md:30` | root | The rule that nothing in the UI runs as root |
| `docs/AGENTS.md:33` | Whisplay | The rule to keep `mfruitos/` working. That folder is not in this repository. |

## Recheck at 924fd95

**No findings.** The searches were run again over the code added since,
excluding `docs/`. Every hit is listed below. None of them assumes any hardware.
The only steps that run as root are the package installs while the container
image is built. Nothing that ships to a device runs as root.

| file:line | Matched | Why it is not a finding |
|---|---|---|
| `build/Dockerfile:2` | root | "repository root", a folder |
| `build/Dockerfile:34` | /var/ | Clears the APT cache while building the container image |
| `Makefile:18` | id -u | Runs the container as the calling user, not as root |
| `packages/mfruitos-hello/debian/control:7` | Root | `Rules-Requires-Root: no`: the package builds without root |
| `hardware/profiles/raspberry-pi-4/README.md:1`, `:3` | Raspberry Pi 4, GPIO | Inside `hardware/profiles/`, where board facts belong |
| `tests/hardware-guard.sh:2`, `:10` | gpiochip, /dev/ | The guard that rejects these values |
| `tests/test_hardware_guard.py:12`, `:13`, `:55` | gpiochip, /dev/spidev | Test inputs for the guard |
| `tests/README.md:6` | gpiochip | Describes the guard |

## Searches

Run from the repository root. Each command searches every tracked text file and
ignores case. This file quotes the patterns, so it matches them too: skip its
own hits.

```sh
# Whisplay or other HAT hardware
git grep -nIiE 'whisplay|pisugar|\bhat\b|wm8960|st7789|ili9[0-9]+|spidev|\bspi[0-9]'

# Running as root
git grep -nIiE 'sudo|\broot\b|User=root|setuid|chmod [ugo]*\+s|\buid ?0\b|EUID|id -u'

# Hardcoded filesystem paths
git grep -nIiE '/dev/|/sys/|/proc/|/boot/|/home/|/opt/|/etc/|/root\b|/usr/local|/tmp/|/run/|/var/'

# Chips: GPIO, I2C, SPI, SoC
git grep -nIiE 'gpiochip|gpio|i2c|bcm2[0-9]{3}|\brp1\b|spidev'

# Screen sizes and board models
git grep -nIiE '[0-9]{3,4} ?[x×] ?[0-9]{3,4}|\b(width|height|resolution)\b|raspberry pi [0-9]|\bpi ?[0-9]+ ?b?\b|\bcm[345]\b|zero ?2'
```

Run them again whenever code is added. A hit in code outside `hardware/profiles/`
is a finding: record it here as file:line.

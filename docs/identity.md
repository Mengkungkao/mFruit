# mFruit OS identity

| Field | Value |
|---|---|
| Name | mFruit OS |
| ID | `mfruitos` |
| ID_LIKE | `debian` |
| Package prefix | `mfruitos-` |
| Architecture | arm64 only |
| Base | Debian Trixie plus the Raspberry Pi archive |

## Versions

- **Alpha releases** are numbered 0.1, 0.2, 0.3 and so on, in order. The number
  has no date in it.
- **Stable releases** are numbered YY.MM, the year and month of release. For
  example, a release in April 2027 is 27.04. Fix releases add a third number:
  27.04.1.
- AGENTS.md says "APT updates only until 1.0". Here, 1.0 means the first stable
  release, whatever its YY.MM number is.

Package versions are separate. Each `mfruitos-*` package has its own version,
which does not follow the OS version.

## Codenames

Each stable release has a codename: a fruit, in alphabetical order. Alpha
releases carry the codename of the stable release they lead to.

The first codename is **Acerola**. Releases 0.1 onward are "mFruit OS 0.x
(Acerola)".

## os-release

`/etc/os-release` for the first alpha:

```sh
PRETTY_NAME="mFruit OS 0.1 (Acerola)"
NAME="mFruit OS"
VERSION_ID="0.1"
VERSION="0.1 (Acerola)"
VERSION_CODENAME=trixie
ID=mfruitos
ID_LIKE=debian
LOGO=mfruitos-logo
MFRUITOS_CODENAME=acerola
HOME_URL="https://github.com/Mengkungkao/mFruit"
BUG_REPORT_URL="https://github.com/Mengkungkao/mFruit/issues"
```

`VERSION_CODENAME` stays `trixie`. Third-party APT repositories and install
scripts read it to pick a suite, and with `trixie` they pick the same packages
they pick on Raspberry Pi OS. The mFruit OS codename goes in `VERSION` and in
`MFRUITOS_CODENAME`.

`/etc/debian_version` and `/etc/rpi-issue` stay as Debian and Raspberry Pi ship
them.

Known risk: a script that requires `ID=debian` exactly will see `mfruitos` and
may refuse to run. Scripts that also check `ID_LIKE` work. The compatibility
tests should include such scripts.

`LOGO` names the logo in the icon theme, as os-release(5) describes.

Debian's `base-files` package owns `/etc/os-release`, a link to
`/usr/lib/os-release`, and `/etc/issue`. `mfruitos-branding` does not replace
`base-files`: it moves those two files aside with `dpkg-divert`, to
`/etc/os-release.debian` and `/etc/issue.debian`, and puts links to its own
files in `/usr/lib/mfruitos/` in their place. `base-files` upgrades still
update the moved files, and removing `mfruitos-branding` moves them back.
`/usr/lib/os-release` stays Debian's; programs that follow os-release(5) read
`/etc/os-release` first.

## Package names

Every package mFruit OS builds is named `mfruitos-<name>`, and its source
package has the same name. Choose names carefully: renaming an installed
package later needs a transitional package.

## Supported boards

Supported means tested on that board. See [STATUS.md](STATUS.md) for what has
been tested so far.

| Order | Board | State |
|---|---|---|
| 1 | Raspberry Pi 4 Model B | First target. Not yet tested. |
| 2 | Raspberry Pi 5 | Planned, in the same image. |
| 3 | Whisplay HAT Plus touch edition | Planned. |

All other boards are unsupported. Pi 400, Pi 500, CM4 and CM5 use the same
chips as the Pi 4 and Pi 5, so the image may boot on them, but nobody tests it.
32-bit boards cannot run it.

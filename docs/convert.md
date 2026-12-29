# Turn Raspberry Pi OS Lite into mFruit OS

mFruit OS is Raspberry Pi OS with its own packages on top. A system running
Raspberry Pi OS Lite (Trixie, 64-bit) becomes mFruit OS when it installs one
package, `mfruitos-minimal`, from the mFruit OS archive. That package brings in:

| Package | What it does |
|---|---|
| `mfruitos-keyring` | The archive's public key, in `/usr/share/keyrings/mfruitos-archive-keyring.pgp` |
| `mfruitos-archive` | The archive as an APT source, and a pin that keeps `mfruitos-*` packages on it |
| `mfruitos-branding` | `/etc/os-release` and `/etc/issue` for mFruit OS, a line in the login message, the logo |

Raspberry Pi OS and Debian packages stay as they are: the archive holds only
`mfruitos-*` packages, and the pin applies only to them. `raspi-config`,
`vcgencmd`, `gpiozero` and the rest keep working.

`tests/conversion/run.sh` follows this page in CI, on the root file system of
the Raspberry Pi OS image, and checks the result.

## 1. Install Raspberry Pi OS Lite

In Raspberry Pi Imager choose your board, then **Raspberry Pi OS (other)** >
**Raspberry Pi OS Lite (64-bit)**. Set a user name, password and Wi-Fi in the
customisation settings, and turn on SSH if you want to work from another
computer. Write the card, start the Pi and log in.

## 2. Add the mFruit OS archive and install mFruit OS

<!-- test: bootstrap -->
```sh
sudo curl -fsSL -o /usr/share/keyrings/mfruitos-archive-keyring.pgp \
  https://mengkungkao.github.io/mFruit/mfruitos-archive-keyring.pgp
gpg --show-keys /usr/share/keyrings/mfruitos-archive-keyring.pgp
sudo tee /etc/apt/sources.list.d/mfruitos.sources > /dev/null <<'EOF'
# The mFruit OS archive. The mfruitos-archive package installs this file.
Types: deb
URIs: https://mengkungkao.github.io/mFruit/
Suites: trixie
Components: main
Signed-By: /usr/share/keyrings/mfruitos-archive-keyring.pgp
EOF
sudo apt update
sudo apt install mfruitos-minimal
```

- Compare the fingerprints that `gpg --show-keys` prints with the table under
  [Current key](security/keys.md#current-key). If one is not in it, stop and
  delete the file.
- Type the file exactly as shown, or copy it. `mfruitos-archive` installs the
  same file at the same path; if yours differs, `apt` asks which version to
  keep. Keep the package's version.
- `apt install` lists the four `mfruitos-*` packages and nothing else.

Then restart:

```sh
sudo reboot
```

## 3. Check the result

Log in again. The login message starts with `mFruit OS 0.1 (Acerola)`. Then:

<!-- test: check -->
```sh
cat /etc/os-release
sudo apt update
sudo apt full-upgrade
sudo raspi-config nonint get_hostname
vcgencmd version
pinout
```

- `/etc/os-release` shows `NAME="mFruit OS"`, `ID=mfruitos`, `ID_LIKE=debian`
  and `VERSION_CODENAME=trixie`.
- `apt update` shows no errors or warnings, and `apt full-upgrade` installs
  only Raspberry Pi OS updates, removes nothing and downgrades nothing. If it
  offers to remove or downgrade a package, answer `n` and report it.
- `raspi-config` prints the host name, `vcgencmd` prints the firmware version
  and `pinout` (from `gpiozero`) draws the board and its GPIO header.

`tests/device/convert-pi.sh` runs steps 2 and 3 over SSH and checks the output.

## Test new versions before they are released

New package versions go to the `trixie-testing` suite first. To install them on
a test device, add a second source. This is your own file, so later versions
of `mfruitos-archive` leave it alone:

```sh
sudo tee /etc/apt/sources.list.d/mfruitos-testing.sources > /dev/null <<'EOF'
Types: deb
URIs: https://mengkungkao.github.io/mFruit/
Suites: trixie-testing
Components: main
Signed-By: /usr/share/keyrings/mfruitos-archive-keyring.pgp
EOF
sudo apt update
sudo apt full-upgrade
```

To go back to released versions, delete that file and run `sudo apt update`
and `sudo apt full-upgrade` again. The pin in `mfruitos-archive` makes APT
return `mfruitos-*` packages to the stable versions, even though that is a
downgrade.

## Go back to Raspberry Pi OS

```sh
sudo apt purge mfruitos-minimal mfruitos-branding mfruitos-archive mfruitos-keyring
sudo apt update
```

Removing `mfruitos-branding` puts Debian's `/etc/os-release` and `/etc/issue`
back.

## Source packages

The archive has the source package of every binary package. To get them, add
`deb-src` to the `Types:` line of a source file of your own, as in the testing
example above, and use `apt source <package>`.

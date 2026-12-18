# tests

Repository tests. Run them in the build container with `make test`, or on any
machine with Python 3 and pytest with `python3 -m pytest tests`.

`hardware-guard.sh` fails if code outside `hardware/` names a gpiochip number or
an SPI device node. `make lint` runs it.

`test_keys_doc.py` runs the commands in
[docs/security/keys.md](../docs/security/keys.md) with a throwaway key, a
scripted passphrase dialog and a stand-in for `gh`, then checks the key, the
backup and the CI copy of the subkey. `sqv`, which APT on Trixie uses to check
signatures, is in the build container; without it, that one check is skipped.

`test_boot_config.py` runs the `mfruitos-boot-config` helper on copies of the
boot files of a new Raspberry Pi OS image (`fixtures/`), and checks the text
the package ships against the firmware's rules. `test_boot_config_dpkg.py`
installs, reinstalls, removes and purges the built package with dpkg and
checks that the user's own lines come through unchanged. It writes
`/boot/firmware`, so it runs only through `make pkgtest`, as root in a
throwaway container, and refuses to run where a boot partition exists.

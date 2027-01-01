# mfruitos-apps

The app manager for apps in mFruit OS's own format. Its code is in
[platform/apps](../../platform/apps/README.md), the manifest's schema in
[platform/api](../../platform/api/README.md), the template and the sample for who
makes apps in [platform/sdk](../../platform/sdk/README.md); `apps/`, `api/` and
`sdk/` here are links to them.

| Installs | What |
|---|---|
| `/usr/bin/mfruit-app` | The command, a C program on GLib, json-glib, libarchive and libcurl |
| `/usr/share/mfruitos/api/manifest.schema.json` | What an app's `manifest.json` says |
| `/usr/share/mfruitos/sdk/` | `template/`, which `mfruit-app new` copies, and the sample `hello-hardware/` |

It depends on `mfruitos-hardware`, whose profiles say which board this is, and on
`gpgv` and `mfruitos-keyring`, with which it checks the signature of the
[catalogue](../../build/catalogue/README.md). Apps in Python
with a Qt Quick window need PySide6 and `mfruitos-theme`, and an app cannot ask for a
Debian package, so they are here. GPIO Zero is only recommended.

## Tests

- `tests/test_apps.py`: builds it and runs every command on a computer made of
  files, stopping it at each step.
- `tests/test_app_tools.py`: what authors use, the template, the sample and the guide.
- `tests/test_catalogue.py`: the catalogue, from a pull request's file to an
  installed app.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite.
- `tests/device/apps.sh`: on a Pi, with the sample app, and with real power cuts.

# mfruitos-apps

The app manager for apps in mFruit OS's own format. Its code is in
[platform/apps](../../platform/apps/README.md), the manifest's schema in
[platform/api](../../platform/api/README.md); `apps/` and `api/` here are links
to them.

| Installs | What |
|---|---|
| `/usr/bin/mfruit-app` | The command, a C program on GLib, json-glib, libarchive and libcurl |
| `/usr/share/mfruitos/api/manifest.schema.json` | What an app's `manifest.json` says |

It depends on `mfruitos-hardware`, whose profiles say which board this is, and on
`gpgv` and `mfruitos-keyring`, with which it checks the signature of the
[catalogue](../../build/catalogue/README.md).

## Tests

- `tests/test_apps.py`: builds it and runs every command on a computer made of
  files, stopping it at each step.
- `tests/test_catalogue.py`: the catalogue, from a pull request's file to an
  installed app.
- `tests/session/run.sh` (CI): installed on Raspberry Pi OS Lite.
- `tests/device/apps.sh`: on a Pi, with the sample app, and with real power cuts.

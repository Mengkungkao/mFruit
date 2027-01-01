# platform/apps

`mfruit-app`: installs, updates, rolls back, uninstalls and starts apps in mFruit
OS's own format, from a terminal, for the person who runs it. C on GLib,
json-glib, libarchive and libcurl. Packaged as
[`mfruitos-apps`](../../packages/mfruitos-apps/README.md). Why it is as it is:
[the design](../../docs/superpowers/specs/2026-12-31-app-format-design.md).

    mfruit-app install hello-1.0.mfruitapp
    mfruit-app update hello-1.1.mfruitapp
    mfruit-app rollback org.mfruitos.Hello
    mfruit-app uninstall org.mfruitos.Hello

`mfruit-app available` lists the apps in mFruit OS's
[catalogue](../../build/catalogue/README.md), and `install` and `update` take the
ID of one in the place of a file. The catalogue is one file beside the APT
archive, signed with the archive's key. `gpgv` checks it with the keys in
`mfruitos-keyring`, and it must not be older than the one before. An app is
fetched from its author's address and has to have the SHA-256 in the catalogue.

`mfruit-app available --json` is for [mFruit Store](../../applications/mfruit-store/README.md):

```json
{"problem": "", "apps": [{"id": "org.mfruitos.Hello", "name": "Hello", "description": "...",
  "category": "utilities", "version": "1.1", "installed": "1.0", "update": true, "before": "",
  "size": 1154, "icon": "/home/me/.cache/mfruit-app/icons/...", "permissions": [], "ports": [], "unfit": ""}]}
```

`problem` says why there is no catalogue, or no new one; `installed` is empty for an
app that is not; `before` is the older version that `rollback` would bring, or empty;
`unfit` says why an app is not for this computer. With `--offline` it fetches nothing.

**An app is not in a sandbox:** it runs as the person who opens it and can read
and change what they can. `mfruit-app` says so before it installs one.

## For who makes an app

`mfruit-app new`, `try`, `build` and `publish`: [the guide](../../docs/apps/README.md).
`build` reads what it has packed as `install` does, so what it builds installs, and
makes the same file from the same folder each time.

## An app

A tar file, plain or compressed with gzip, xz or zstd, whose name ends in
`.mfruitapp`. At its top is `manifest.json`
([schema](../api/manifest.schema.json)); the rest is the app's own files. The
entrypoint is started with the person's rights and with

| Variable | |
|---|---|
| `MFRUIT_APP_ID`, `MFRUIT_APP_VERSION` | from the manifest |
| `MFRUIT_APP_DIR` | the version's folder; nothing is to be written there |
| `MFRUIT_APP_DATA` | the folder for its data, which updates and uninstalling leave |

[`example/`](example/) is a sample app. `example/pack.sh <folder>` packs its
versions 1.0 and 1.1, and a 1.2 that does not start.

## The code

- `src/manifest.c`: reads and checks a manifest, and whether it fits this computer
- `src/files.c`: unpacks and packs an app, and copies, removes and flushes folders
- `src/apps.c`: the installed apps, their versions, and starting them
- `src/catalogue.c`: the catalogue and the apps in it, fetched with libcurl
- `src/author.c`: new, try, build and publish
- `src/main.c`: the command line

`tests/test_apps.py` tests it, among others by stopping every command at each of
its steps, as a power cut would; `tests/test_catalogue.py` the catalogue, and
`tests/test_app_tools.py` what authors use.

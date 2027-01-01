# platform/sdk

For who makes an app for mFruit OS. The guide is [docs/apps](../../docs/apps/README.md).

- `template/`: the small app that `mfruit-app new` copies. It builds and starts as it
  is; `new` changes only the ID and the name in its `manifest.json`.
- `hello-hardware/`: a sample with an LED and a button, with GPIO Zero
  ([explained](../../docs/apps/hello-hardware.md)).

`mfruitos-apps` installs both in `/usr/share/mfruitos/sdk/`. `tests/test_app_tools.py`
opens their windows off screen, the sample's with GPIO Zero's pretend pins.

# platform/sdk

For who makes an app for mFruit OS. The guide is [docs/apps](../../docs/apps/README.md).

- `template/`: the small app that `mfruit-app new` copies. It builds and starts as it
  is; `new` changes only the ID and the name in its `manifest.json`.

`mfruitos-apps` installs it in `/usr/share/mfruitos/sdk/`. `tests/test_app_tools.py`
opens its window off screen.

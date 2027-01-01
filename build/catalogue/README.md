# build/catalogue

mFruit OS's catalogue of apps, made from the files in
[`catalogue/`](../../catalogue/README.md).

| File | Does |
|---|---|
| `catalogue.py` | Fetches every app, compares it with its checksum, reads its manifest with `mfruit-app manifest`, and writes the catalogue. It runs nothing of an app |
| `make.sh` | Builds `mfruit-app` and runs `catalogue.py`, in the build container: `make catalogue` |

The **Catalogue** workflow does this for every pull request that changes an app.
On `main`, it then waits for the owner's approval, signs the catalogue with the
archive's key and publishes it
([`publish.sh catalogue`](../archive/README.md)):

<https://mengkungkao.github.io/mFruit/catalogue/catalogue.json.asc>

It is one clearsigned file, as APT's `InRelease` is. Inside is JSON:

```json
{"format": 1,
 "made": "2027-01-01T12:00:00Z",
 "apps": [{"manifest": {}, "url": "https://...", "sha256": "...", "size": 1154,
           "icon": "..."}]}
```

- `manifest` is the app's own ([schema](../../platform/api/manifest.schema.json)).
- `icon` is the app's picture, a PNG or SVG in base64, so that it can be shown
  before the app is fetched. One over 64 KB is left out.
- `made` is the time of the commit it was made from. A device refuses a catalogue
  that is older than the one it has, and `publish.sh` refuses to publish one.
- A program that reads it leaves out an app whose manifest it does not
  understand, and refuses a higher `format`.

It has no date at which it ends: whoever can answer in the place of the web site
cannot change the catalogue, but can keep a device at the one it has.

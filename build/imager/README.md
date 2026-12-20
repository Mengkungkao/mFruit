# imager

The list that Raspberry Pi Imager reads to offer mFruit OS. Users add it as a
custom repository: see [docs/install.md](../../docs/install.md). It is
published at <https://mengkungkao.github.io/mFruit/imager/os-list.json>,
beside the APT archive, with the icon from
[build/archive/site/imager/](../archive/site/imager/).

`os-list.py make` writes the list for one image from the `.os.json` that pi-gen
writes beside it: the sizes and SHA-256 sums of the download and of the image
it unpacks to, and the release date. The name and version come from
os-release: `--os-release` names the image's own, and the default is the one
in `mfruitos-branding`. `os-list.py check` checks a list as Imager reads it, and
with `--image` that its sizes and sums are those of the image.

- **Boards:** Imager offers the boards in `"imager"`/`"devices"` and shows an
  image for a board when they share a tag. They come from
  `hardware/profiles/*/imager.json`, so adding a board means adding its
  profile. Only Raspberry Pi 4 has one for now.
- **Imager's settings:** `"init_format": "cloudinit-rpi"`, as for Raspberry Pi
  OS Lite. Imager writes the user, Wi-Fi, SSH and locale settings for
  cloud-init, which the image keeps from pi-gen's stage2.
- **No `latest_version`:** that field makes Imager offer updates of itself.

Publishing: `build/archive/publish.sh imager os-list.json` puts the list on
`gh-pages` beside the archive as it is published. It signs nothing, so it
needs no key. Every other run of `publish.sh` keeps the list.

The icon is the logo of `mfruitos-branding` at 80 × 80 pixels:

```sh
rsvg-convert -w 80 -h 80 packages/mfruitos-branding/logo/mfruitos-logo.svg \
  -o build/archive/site/imager/mfruitos.png
```

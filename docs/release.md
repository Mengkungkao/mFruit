# Release mFruit OS

A release is an image on GitHub's release page and in the Raspberry Pi Imager
list. Pushing a tag `v<major>.<minor>.<patch>` on a commit of `main` makes it:
the **Release** workflow (`.github/workflows/release.yml`) does the rest.

## Before tagging

1. **Packages:** release and promote to `trixie` every `mfruitos-*` package
   the image should have; see [packages/README.md](../packages/README.md).
   The image installs them from the archive, not from the repository.
2. **Version:** `<major>.<minor>` of the tag must be `VERSION_ID` in
   `packages/mfruitos-branding/os-release`, and in the image. `v0.1.0` and
   `v0.1.1` are both mFruit OS 0.1. The workflow refuses any other tag.
3. **Image build:** the **Image** workflow on `main` passes.
4. **Archive key:** the change to the real key is finished, step d included
   ([security/keys.md](security/keys.md#change-from-the-test-key-to-the-real-key)).
   An image keeps the keys it was made with.
5. **Repository visibility:** the repository must be public. Imager, and
   anyone without access to it, downloads the image from the release page.

## Tag

```sh
git switch main && git pull
git tag -a v0.1.0 -m "mFruit OS 0.1"
git push origin v0.1.0
```

## What the workflow does

1. Checks the tag: its form, the version, and that the commit is on `main`.
2. Builds the image with pi-gen (`build/image.sh`) and checks it
   (`tests/image/check-image.sh`), as the **Image** workflow does.
3. Makes the release files with `build/release/assets.py`:
   - `mfruitos-0.1-pi4-arm64.img.xz`, the image (a patch release keeps its
     number: `mfruitos-0.1.1-...`);
   - `mfruitos-0.1-pi4-arm64.img.xz.sha256`, for `sha256sum -c`;
   - `mfruitos-0.1-pi4-arm64.packages.txt`, every package in the image with
     its version and architecture;
   - `os-list.json`, the Imager list for this image
     ([build/imager/](../build/imager/README.md));
   - `release-notes.md`, a draft of the notes.
4. Publishes the GitHub release with the four files and the draft notes.
5. Publishes the Imager list at
   <https://mengkungkao.github.io/mFruit/imager/os-list.json> with
   `build/archive/publish.sh imager`. That needs no signing key.
6. Checks what a user gets, without credentials: GitHub Pages serves the new
   list, and the image it names downloads and has its sizes and SHA-256 sums
   (`build/release/check-download.sh`).

If a step fails, fix the cause and choose **Re-run failed jobs**. A run again
replaces the release's files and keeps its notes.

## After

- **Edit the notes** on the release page: the draft lists the image, its
  checksum and the `mfruitos-*` packages, and says where to write the changes.
- **Test it on a Raspberry Pi** through Imager, as
  [docs/install.md](install.md) says: the device test.

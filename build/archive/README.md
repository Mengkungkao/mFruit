# archive

The mFruit OS APT archive: built with reprepro, signed, and served by GitHub
Pages from the `gh-pages` branch at <https://mengkungkao.github.io/mFruit/>.

| Suite | Holds | How a package gets there |
|---|---|---|
| `trixie` | Released packages, what mFruit OS systems install | The **Promote to stable** workflow |
| `trixie-testing` | Every tagged package version | Pushing a release tag |

Both suites have one component, `main`, and hold arm64 and `all` packages and
the source package of every one of them. The suites are named after the Debian
release the packages are built for, like the Raspberry Pi archive; see
[docs/decisions.md](../../docs/decisions.md).

## Files

| File | Does |
|---|---|
| `conf/distributions` | The reprepro definition of the two suites |
| `publish.sh` | Loads the published archive, applies a change, signs it and pushes `gh-pages` |
| `../catalogue/` | Makes the catalogue of apps, which `publish.sh catalogue` signs; see [build/catalogue/](../catalogue/README.md) |
| `check-archive.py` | Checks an archive, local or on the web, as APT reads it |
| `check-tag.sh` | Checks a release tag before CI builds it |
| `wait-for-pages.sh` | Waits until GitHub Pages serves the new archive, then checks it |
| `site/index.html` | The page at the archive's address |
| `site/imager/mfruitos.png` | The icon of the Raspberry Pi Imager list; see [build/imager/](../imager/README.md) |

The public key that systems trust is in
[packages/mfruitos-keyring/keys/](../../packages/mfruitos-keyring/keys/). How
the key is made and kept is in
[docs/security/keys.md](../../docs/security/keys.md).

## Publishing

CI publishes. Nobody runs `publish.sh` by hand with the real key.

- **Release a package:** see [packages/README.md](../../packages/README.md).
  The tag `<source package>/<version>` starts the **Publish package**
  workflow, which builds the package with sbuild, runs lintian, adds the
  source and binary packages to `trixie-testing`, and waits until GitHub
  Pages serves them. Several tags can be pushed at once: each run adds its
  package to what the others published, and waits for the newest push that
  GitHub Pages serves, checking that its own package is in it.
- **Release to systems:** in the Actions tab, run **Promote to stable** on
  `main` with the source package names, for example
  `mfruitos-keyring mfruitos-archive mfruitos-branding mfruitos-minimal`.
  A name alone promotes the version that is in `trixie-testing`;
  `name/version` promotes that version.
- **After the signing key changes:** run **Sign the archive again**. The new
  public key must be on every device before that; follow the order in
  [docs/security/keys.md](../../docs/security/keys.md#change-from-the-test-key-to-the-real-key).

Only these workflows can read the signing key: it is a secret of the
`archive` environment, which accepts only the `main` branch and tags that
match `mfruitos-*/*`. The **Publish package** workflow also refuses a tag
whose commit is not on `main`.

## How `publish.sh` works

The `gh-pages` branch is the archive's only state. Each run:

1. fetches `gh-pages`, and checks that a key in
   `packages/mfruitos-keyring/keys/` signed each suite's `InRelease`, for that
   suite, and that the branch holds plain files only. It then loads what was
   signed into a new reprepro database with `reprepro update`, which checks
   every index and file against the checksums listed there;
2. applies the change (`include`, `promote` or `export`), and checks that the
   new version really landed, because reprepro skips an older version without
   an error;
3. writes and signs `InRelease` and `Release.gpg`, and adds the public key
   files and `index.html`;
4. checks that the keys in `packages/mfruitos-keyring/keys/` accept the
   signatures, so that it never publishes an archive that systems would
   reject, and runs `check-archive.py`, which fails if a binary package has
   no source package;
5. replaces `gh-pages` with one commit that has no parent, using
   `git push --force-with-lease`. If another run pushed in the meantime, the
   push fails and the run starts again from step 1, up to five times.

Every run carries the Raspberry Pi Imager list, `imager/os-list.json`, over
from the published branch. `publish.sh imager <os-list.json>` replaces it: it
copies the published archive as it is, without reprepro or a key, adds the
list, checks the signatures as in step 4 and pushes as in step 5.

`publish.sh catalogue <catalogue.json>` does the same with the catalogue of apps,
which it signs: `catalogue/catalogue.json.asc`. It refuses one that is older than
the published one. Every other run but `imager` signs the published catalogue
again, so that it always has the key of the archive, once it has checked the
signature on it as it does the archive's.

## When it refuses the published archive

`is not signed by a key in …` means that somebody changed `gh-pages` without
our key, or that the key that signed it was revoked or is no longer in
`packages/mfruitos-keyring/keys/`.

- **Nobody changed the key:** treat it as a break-in. Devices refuse such an
  archive, and signing it is what the change was waiting for. Find out who
  pushed to `gh-pages`, and change the access that they used. Then put the last
  good state back. The logs of the workflows that publish name it ("gh-pages is
  now at …"):

  ```sh
  git fetch origin THE-COMMIT
  git push --force origin THE-COMMIT:refs/heads/gh-pages
  ```

  GitHub does not keep a replaced commit for ever. If it is gone, delete the
  branch and release every package again.
- **The key was revoked or taken out:** follow
  [docs/security/keys.md](../../docs/security/keys.md#sign-an-archive-that-the-old-key-signed).

An older state of the archive with a good signature is not noticed: nothing in
it says that it is old.

## Size limits

GitHub refuses files above 100 MB, and GitHub Pages suits sites below about
1 GB. reprepro keeps one version of each package per suite, so the archive
holds at most two versions of a package: the one in `trixie` and a newer one
in `trixie-testing`. Older versions leave the archive when they are replaced,
and because `gh-pages` has no history, they leave the repository too.
`check-archive.py` fails on a file above 100 MB or an archive above 1 GB, and
warns above 800 MB. When that happens, large packages have to move to other
hosting.

## Running it locally

`make archive ARGS="export"` runs `publish.sh` in the build container. To
try it with a throwaway key, without touching GitHub:

```sh
git init --bare /tmp/archive.git
ARCHIVE_REMOTE=/tmp/archive.git ARCHIVE_KEYS=/path/to/keys GNUPGHOME=/path/to/keyring \
  build/archive/publish.sh include build/out/mfruitos-branding/*.changes
```

`tests/test_archive.py` does this for every case: a new archive, include,
promote, a newer version, refused changes, a damaged archive, an archive that
somebody else changed, two runs at once, `wait-for-pages.sh` when another run pushes while it waits, and the
change from the test key to the real key.

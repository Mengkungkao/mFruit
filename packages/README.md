# packages

One Debian source package per folder: `packages/<name>/` holds the source and
`packages/<name>/debian/`. Every name starts with `mfruitos-`.

Build one in the build container with `make package PKG=<name>`. The source
package, the .deb files and the lintian result land in `build/out/<name>/`.
Lintian errors fail the build. `make packages` builds them all, as CI does.

| Package | What it does |
|---|---|
| `mfruitos-hello` | A sample that shows the build works. |
| [`mfruitos-boot-config`](mfruitos-boot-config/README.md) | The mFruit OS settings in `config.txt` and `cmdline.txt`, without changing the user's lines. |

`make pkgtest` installs and removes the built packages with dpkg, as root in a
throwaway container.

# packages

One Debian source package per folder: `packages/<name>/` holds the source and
`packages/<name>/debian/`. Every name starts with `mfruitos-`.

Build one in the build container with `make package PKG=<name>`. The source
package, the .deb files and the lintian result land in `build/out/<name>/`.
Lintian errors fail the build. `make packages` builds them all, as CI does.

`mfruitos-hello` is a sample that shows the build works.

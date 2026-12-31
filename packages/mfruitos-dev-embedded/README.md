# mfruitos-dev-embedded

The mCode Studio desktop app for mFruit on the Pi 4B. See
[the app guide](../../applications/mcode/README.md).

The build copies the pinned mCode source from `app/` and the desktop
integration from `desktop/` into the source package. Run
`git submodule update --init applications/mcode/upstream` before building.
No service runs at login and the package downloads no toolchains.

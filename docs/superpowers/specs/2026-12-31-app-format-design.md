# mFruit OS's own app format: design

The App Store prompt's task 2. Approved by the owner on 2026-12-31.

**Done when:** a sample app installs, updates, rolls back and uninstalls via CLI.

## Approaches

1. **Each version in a folder of its own in the person's home folder, and one
   file that says which one is used** (chosen). Nothing runs as root, the
   version that works is never written to, and going back is one rename.
2. Debian packages through PackageKit: root, and no way back to a version that
   the archive no longer has.
3. Flatpak: a sandbox, but large runtimes and a format that is not ours.

The old app manager in the MFruitOS repository did the first, in Python for the
Whisplay screen. Its approach is kept and written anew in C (decisions of
2026-12-18 and 2026-12-24); no code is copied. New: what is written is on the
disk before it is used, a new version has to start, and an app brings no
scripts that run while it is installed.

## An app

A `.mfruitapp` file is a tar file, compressed or not, with `manifest.json` at
its top (`platform/api/manifest.schema.json`). It brings what it needs, or uses
what mFruit OS has. Plain files, folders, and links that stay inside it.

**A manifest is not a sandbox.** An app runs as the person who opens it and can
do what they can. Permissions and network ports are what its author says;
`mfruit-app` shows them, with that sentence, before it installs.

## On the disk

    ~/.local/share/mfruitos/apps/<id>/
        state           which version is used, which one before it, and whether
                        the new one still has to show that it starts
        versions/<version>-<random>/
        data/           the app's own; stays when it is uninstalled
        before-update/  a copy of data/, until the new version has started
    ~/.local/share/applications/<id>.desktop

`state` is the only thing that counts: it is replaced in one rename. A step
before it changes nothing that is used, and what comes after can be done again.
Every command first finishes or clears away what an earlier one left, so a power
cut leaves the old version or the new one.

## A new version has to start

`mfruit-app run` stays with a new version for its first ten seconds. If it ends
by itself with an error in them, the version before is used again with the data
from before the update, and is started. One that ends without an error, or is
closed by a signal that asks it to, has not failed. One that hangs counts as
started. The first version of an app has none before it, and stays.

`mfruit-app rollback` goes back by hand and keeps today's data.

An app that is open is not updated, rolled back or uninstalled.

## Not in this task

Signatures and downloads (task 3), mFruit Store (task 4), a tool that builds
apps (task 5), sandboxing, and the firewall for `network_ports` (Prompt 09B).

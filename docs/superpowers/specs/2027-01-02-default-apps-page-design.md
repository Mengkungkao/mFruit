# Default Apps page (Settings)

Approved by the owner on 2027-01-02.

## What it is for

Choosing which app opens links and files. Until now it was whatever the
packages' lists happened to say: ImageMagick's bare window for pictures, Vim
in a terminal for text, nothing for PDFs.

## The page

Settings, General, Default Apps: a row for each kind, with the name of the
app in use, or "No App".

- **Links**: Web Browser, Email.
- **Files**: Pictures, PDFs, Music, Videos, Text Files, Folders.

A tap on one shows the apps that can open it, with a checkmark at the one in
use. Another one counts at once, for every app, without a password. The last
in the list is "Find an App in mFruit Store", which opens the Store.

Apps that run in a terminal, that the menus do not show or that are for other
desktops are not listed, nor shown as the one in use.

## Where the choices are

The standard place, which GLib and `xdg-open` read: the person's
`~/.config/mimeapps.list`. Each person has their own. Choosing an app sets it
for every type of the kind that it opens: a picture app that knows no GIF
leaves GIFs with the one before.

What the system starts with is `/usr/share/mfruitos/xdg/mimeapps.list`, of
`mfruitos-desktop`: links, pictures and PDFs open in Chromium, and folders in
PCManFM. Chromium's own desktop
file does not say that it shows pictures and PDFs, so the list adds it for
them. A list named for the desktop (`mfruit-mimeapps.list`) could not: GLib
lets only `mimeapps.list` add apps.

## Left out

Choosing an app for a single type, and searching the Store for a kind of app:
it takes no search words when it is opened.

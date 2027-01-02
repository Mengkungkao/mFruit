# Browser (`mfruit-browser`)

mFruit OS's own web browser: like a phone's on the Whisplay HAT Plus, between a
tablet's and a laptop's on a monitor
([design](../../docs/superpowers/specs/2027-01-02-browser-design.md)). The
package is [`mfruitos-browser`](../../packages/mfruitos-browser/README.md).

A C program with GTK 4, libadwaita and WebKitGTK 6. It is the one app that is
not Qt ([why](../../docs/decisions.md)): Debian's security team looks after
WebKitGTK, and not after Qt's web engine.

## Three forms

The window's size decides, not the kind of screen:

| Form | When | What |
|---|---|---|
| Phone | narrower than 600 | The address and five buttons float at the bottom. Scrolling down leaves a pill with the site's name; scrolling up or pressing it brings the bar back. |
| Slim | 600 or wider, lower than 520 | One bar at the top. |
| Wide | the rest | Window buttons, a bar with more buttons, a row of tabs, and the sidebar beside the page. |

On a device's own screen it opens in full screen, and the window buttons are in
the desktop's status bar.

While an address is typed, the bookmarks and the pages of the history that fit
are shown above or under it. They come from this computer only.

## Smooth

GTK draws and answers in one thread, so what takes long there is a stutter.
Three rules keep it short, and `tests/test-window.c` checks the first two:

- A tab's `progress`, which comes many times for one page, moves the loading
  bar and nothing else. Its `changed` builds the list of tabs again only for a
  new name or address.
- The sidebar builds the list that is shown, 30 rows at first and the rest with
  scrolling.
- `library.c` writes its files in a thread of its own. It waits for the SD card
  only when the browser ends.

Work of that thread on the Jetson with the sidebar open, for ten pages of the
test: 5.5 seconds with version 0.1, 0.6 with the tabs shown and 1.5 with the
history shown. The longest pause went from 449 to 16 and from 497 to 64
milliseconds.

## The code

| File | What |
|---|---|
| `src/address.c` | What was typed: an address or a search; what the bar shows. |
| `src/library.c` | Bookmarks, history and the open tabs, and which of them fit what is typed, in `~/.local/share/mfruit-browser`. |
| `src/tab.c` | One tab: the start page, a page, or why there is none. Asks before a website gets the camera, the microphone or the location. |
| `src/window.c` | The window, its forms, the sidebar, downloads and every action (`win.*`). |
| `src/start.c` | The start page. |
| `src/look.c`, `src/style.css` | The accent colour and Dark Mode of Settings, and the look. |
| `src/glyph.c` | The drawn icons. |
| `src/graphics.c` | Helps GTK to find the Raspberry Pi's graphics chip, below. |

### The graphics chip

GTK 4.18 asks EGL for a screen format without saying for which OpenGL, which
by EGL's rules means OpenGL ES 1. Raspberry Pi OS's driver no longer has that
one, so GTK found nothing and drew with the processor: pages scrolled at 16
pictures a second in place of 71. `graphics.c` fills in OpenGL ES 2 where GTK
leaves it out, and changes nothing else.

## What it does not do

It does not keep passwords for websites, so it never asks for the login
keyring. There are no private tabs, no search on the page and no blocking of
advertising yet. For a website that does not work here, Share has Open in
Chromium.

What is typed and is no address goes to DuckDuckGo. Nothing else is sent
anywhere but to the websites themselves.

## Build and test

```sh
cmake -S applications/mfruit-browser -B build/browser
cmake --build build/browser
ctest --test-dir build/browser --output-on-failure
```

It needs the development files of GTK 4, libadwaita, WebKitGTK 6, libepoxy and
libpsl. The window's test starts a `weston` of its own, without a display, and
never touches the desktop that it runs on. With `PICTURES=<folder>` it keeps a
picture of each step.

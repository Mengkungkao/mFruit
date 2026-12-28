# mFruit Store: a window that fits every screen

The owner approved this design on 2026-12-29: laid out like the App Store of an
iPad or a Mac, by the window's width, easy to use and fast. It is task 4 of the
App Store prompt. mFruit OS's own colours, icons and fonts.

## What the person sees

| Window | Navigation | Apps |
|---|---|---|
| Wide, from 900 | A sidebar with the search field | 2 to 4 columns |
| Medium, 600 to 899 | A rail of icons | 2 columns |
| Narrow, under 600 | Tabs along the bottom | 1 column |

- **Discover**: a few large cards and rows of apps, from a list in the package
  that the owner can change.
- **Categories**: a tile for each; it opens its apps.
- **Updates**: those of apps and of the system, with Update All.
- **Installed**: what can be opened or removed.
- **Get, Open, Update** in the lists, with the progress there. An app of
  Pi-Apps opens its page first: the warning is there.
- **An app's page**: a larger heading, screenshots, size and version. 735 of
  Debian's 1,991 apps have screenshots; the others have no such part. The
  pictures come from Debian's web site when the page is opened. The addresses
  in the catalogue turned out to be out of date, all of them, so the site is
  asked where the pictures are now.

The window opens with Discover. All Apps, which the window opened with until
Discover was there, is the first tile in Categories.

## Approaches

| | For | Against |
|---|---|---|
| **One view that changes with the width** (chosen) | One set of pages; a window that is made smaller keeps its place | The search field has two homes |
| A view for each size | Each is simple | Three of everything, and a page is lost when the size changes |
| Only a wider list | Little work | No place for Discover, Categories and Updates |

## Fast

On the Raspberry Pi 4: the list after 0.2 seconds, as now, and 60 frames a
second while scrolling.

- Only the apps on the screen have items, and those are used again.
- Icons of the archive are read and drawn on another thread, at their size.
- Which icons the theme has is looked up once for each app.
- Categories are worked out when the list is made, and kept with it.
- No blur and no shadow under anything that scrolls.

## Left out

Payments, reviews, accounts, and choosing what is in Discover by itself.

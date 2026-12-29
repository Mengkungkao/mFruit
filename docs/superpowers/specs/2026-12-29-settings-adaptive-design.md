# Settings fits its window

Asked for by the owner on 2026-12-29: Settings redesigned in the manner of a
Mac, an iPad or a phone, whichever suits the size of the screen; efficient,
easy to use, fast and smooth. Approved the same day as layout A of three.

## Why

On the owner's 1920 × 1080 screen Settings is a phone's app in a window of
760 pixels: to go from Sound to Display takes a tap back and a tap forward,
two slides, and the way in the list to find again. Every page begins with a
card of 200 pixels that says its name, so its first settings are half way
down the window.

## What it does

- **Wide, from 720 pixels**: the list stands on the left, as a sidebar, and
  the page open beside it. A tap on another page shows that one, in one step:
  it is there at once, with a short fade, and does not slide.
- **Narrow, below 720**: one column, as before: the list, and pages that
  slide in over it from the right, with a back button and a swipe back.
- **Across the limit**, when the window is resized, the screen turned or the
  scale changed, the page that is open stays open, with what was typed or
  scrolled on it: the same page moves, it is not made again.
- **At first**, when wide, Appearance is open: a page must be, and this one
  starts no radio, unlike Wi-Fi and Bluetooth, which look for networks and
  devices while they show. The keyboard is in the search field. If the window
  becomes narrow and nobody has chosen a page, the list shows.
- **The window** is up to 980 wide instead of 760, three quarters of the
  screen; its height is as it was. On 1920 × 1080 it is 980 × 810, on
  1280 × 720 it is 960 × 540.
- **A page's heading** is a line with its icon, its name and what it is for,
  instead of the card, in both layouts.
- **A question or a sheet** (a password, a time zone, "Keep these settings?")
  covers the whole window, the sidebar too: one thing at a time.

## The sidebar

As mFruit Store's: the same background, a hairline to its right, rows 40
high whose current one has a fill and its name in the accent colour. Its
icons stay the coloured ones of the list, by which people know the pages.
Three tenths of the window wide, at most 280 pixels. The search field is at
its top, and what is found takes the place of the pages, while the page
beside it stays. The list's values ("Home", "JBL Flip 5") show only when
narrow: a sidebar has no room for them.

## The keyboard

- Tab goes from the search field through the sidebar into the page.
- Up and Down move through the sidebar's rows, and stay in it; Return opens
  one, and the keyboard goes into the page.
- Escape goes from the page back to its row, instead of leaving the page.
- Ctrl+F goes to the search field; the page stays.
- Narrow, all is as it was: Escape, Alt+Left and the mouse's back button
  leave a page.

## Speed

Only the page that is open exists; another one replaces it. No blur, and no
shadow that is drawn again for each frame. Settings logs how long a page took
from the tap to its first frame ("showed sound after 85 ms"), so that it can
be measured on the Pi; the aim is under 200 ms for every page there.

## How

- `Navigator` gets `single`: with it, a page that is opened takes the place
  of the one there. The view sets it when it is wide.
- `SettingsView` puts the list and the stack of pages beside each other when
  wide, on top of each other when narrow; the same objects in both.
- `RootPage` gets `compact`, which draws it as a sidebar with `SidebarRow`s.
- `DetailPage` gets `beside`: no bar, back button or swipe. Its sheets go in
  an `overlayHost` over the whole window.
- `StackPage` in `desktop/common`, which mFruit Store shares, stays as it is.

## Ways considered

- **A. Changes with the window** (chosen): the most work, and right at every
  size.
- **B. One column, tidied up**: the small heading alone. Still back and forth.
- **C. Icons only at the side**: more room for the page, but icons without
  names are harder to use, and there is room for the names.
- Two views, one for each layout, were ruled out: a page would be lost, with
  what is typed on it, each time the window crosses the limit.

## Not in it

New settings, a history of pages with a forward button, a sidebar that hides
or can be made wider, and remembering the last page.

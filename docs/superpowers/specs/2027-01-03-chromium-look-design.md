# How Chromium looks

Approved by the owner on 2027-01-03, who asked for it to suit small and big
screens, upright and on their side.

## What it is for

Chromium came with Raspberry Pi's settings: a title bar above the tabs, a
bookmarks bar, and a welcome page of Raspberry Pi OS. On a small screen that
left little of the page. It should look like Safari on a Mac or an iPad, as
far as Chromium's own settings go.

## The look

- The tabs are in the title bar, beside the red, yellow and green buttons.
- The colours are the GTK theme's: Dark Mode and the accent colour with it.
- No bookmarks bar (the bookmarks are in the menu) and no welcome page.

## Screens

| Screens that are on | Tabs and buttons |
|---|---|
| Small ones only, and there is a touch screen | Bigger, for fingers |
| A monitor, alone or beside a small one | The usual size |
| Any, without touch | The usual size |

On small screens a window fills the screen and the status bar has its red,
yellow and green buttons, so Chromium draws none of its own there and the tabs
have the whole width. Chromium's window is never narrower than 500 of its own
pixels: on a screen with a shorter side under 500, everything is drawn a tenth
smaller, or the menu would be off the screen when it is upright.

Small is a shorter side of at most 800 pixels, so it does not matter which way
up the screen is. Chromium takes this once, when it starts. Turning the screen
while it runs makes the window fit, as with any other app.

## People who used it before

Their bookmarks, passwords, history and extensions stay. Two settings are
changed the next time that Chromium starts; what they change after that stays
as they want it. Only the title bar follows the screen later, until they
choose it themselves. A new person's very first start on a small screen still
has Chromium's own buttons: its first settings are one file for all screens.

## Left out

The shape of the tabs and of the address bar: those are Chromium's, and would
need a changed build, which would be ours to keep secure.

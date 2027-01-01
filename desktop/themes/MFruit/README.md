# MFruit: the mFruit OS design tokens and components

A QML module for Qt 6.8, the Qt that Debian Trixie ships. Every mFruit OS
surface (the shell, its panels, mFruit apps) takes its colours, type, spacing,
corners, materials and motion from here, and its controls, so they match.

```qml
import QtQuick
import MFruit

Rectangle {
    color: Theme.color.secondaryGroupedBackground
    radius: Theme.radius.card

    Label {
        x: Theme.space.md
        textStyle: Theme.type.headline
        text: "Wi-Fi"
    }
    Behavior on y { Spring { preset: Theme.motion.snappy } }
}
```

The package `mfruitos-theme` installs it in Qt's QML directory, and
`mfruit-gallery` ([desktop/gallery](../../gallery/README.md)) shows every
token and component. To use the copy in this folder, add `desktop/themes` to the import path
(`qml -I desktop/themes ...`).

| File | What |
|---|---|
| `Theme.qml` | The singleton: every value below, `colorScheme`, `dark`, `reduceMotion` |
| `Colors.qml`, `TypeScale.qml`, `TextStyle.qml`, `Spacing.qml`, `Radii.qml`, `Materials.qml`, `MaterialStyle.qml`, `Motion.qml`, `SpringPreset.qml` | The types of the token groups |
| `Label.qml` | Text in a style of the type scale |
| `Spring.qml` | A `SpringAnimation` set from a spring preset |
| `BlurredBackdrop.qml` | Blurs the wallpaper once and keeps it |
| `MaterialRect.qml` | A rounded surface of one material |
| The components below | One file each, as named |

## Light and dark

`Theme.dark` follows the colour scheme the system gives Qt
(`Qt.styleHints.colorScheme`), so a dark mode set for the session reaches every
app. An app can set `Theme.colorScheme` to `Qt.ColorScheme.Light` or
`Qt.ColorScheme.Dark` to choose for itself; `Qt.ColorScheme.Unknown` follows the
system again. `Theme.color` and `Theme.material` are the set in use;
`Theme.lightColors` and `Theme.darkColors` are both sets.

## Colours

Names, not hues: `label`, not "black". Each has a light and a dark value; the
Gallery shows them all.

The accent is one of nine, chosen with `Theme.accent` by GNOME's name for it:
blue, teal, green, yellow, orange, red, pink, purple or slate. mFruit orange,
from the logo, is the one to start with. Each has a deep colour for light, that
white text reads on, and a bright one for dark, with dark text; so yellow is a
dark gold in light. An app that follows the person's choice binds
`Theme.accent` to GNOME's `accent-color` (GSettings), as the shell and Settings
do. `Theme.accents` lists them in the scheme in use, for a page that offers
them; `Theme.lightAccents` and `Theme.darkAccents` are both sets
(`AccentColors.qml`).

`Theme.highContrast` takes all of it from sets with more contrast: every label
and the accent 7:1, edges and separators 3:1, and materials that nothing shows
through. `Theme.textScale` makes the type scale larger, up to 150%. An app
binds both, and `Theme.reduceMotion`, to what is chosen on the Accessibility
page of Settings (`AccessChoices`, [desktop/common](../../common)).

| Group | Tokens | Rule |
|---|---|---|
| Backgrounds | `background`, `secondaryBackground`, `tertiaryBackground`, `groupedBackground`, `secondaryGroupedBackground`, `tertiaryGroupedBackground` | Warm greys, from the logo's cream |
| Labels | `label`, `secondaryLabel`, `tertiaryLabel`, `quaternaryLabel`, `placeholder`, `link` | On every background: `label` 7:1 or more, `secondaryLabel` and `link` 4.5:1, `tertiaryLabel` and `placeholder` 3:1. `quaternaryLabel` is decoration only. The lower levels are translucent. |
| Fills | `fill`, `secondaryFill`, `tertiaryFill`, `quaternaryFill` | Translucent, for control backgrounds |
| Separators | `separator`, `opaqueSeparator` | |
| Accent | `accent`, `accentLabel` | `accentLabel` on `accent` 4.5:1; `accent` as text 4.5:1 |
| States | `success`, `warning`, `danger`, `info` | 4.5:1 on every background, for text |
| Hues | `red`, `orange`, `yellow`, `green`, `mint`, `teal`, `cyan`, `blue`, `indigo`, `purple`, `pink`, `brown`, `gray` | Icons, charts, tags; not text |
| Overlays | `highlight`, `selection`, `focusRing`, `shadow`, `scrim` | Pressed state, selected text, keyboard focus, shadows, the dimming behind a sheet |

The contrast figures are WCAG 2's; `tests/test_theme.py` checks them for both
palettes.

## Type

Inter (`fonts-inter`), with Inter Display, its cut for large sizes, from 20
pixels up. Sizes are in pixels; every line height is a multiple of 4. Letter
spacing follows Inter's own formula for its size, tighter as text grows
(`-0.0223 + 0.185 × e^(-0.1745 × size)` em), half of it for Inter Display.

| Style | Family | Size / line | Weight | Emphasized |
|---|---|---|---|---|
| `largeTitle` | Inter Display | 32 / 40 | Bold | ExtraBold |
| `title1` | Inter Display | 26 / 32 | Bold | ExtraBold |
| `title2` | Inter Display | 22 / 28 | SemiBold | Bold |
| `title3` | Inter Display | 20 / 24 | SemiBold | Bold |
| `headline` | Inter | 15 / 20 | SemiBold | Bold |
| `body` | Inter | 15 / 20 | Regular | SemiBold |
| `callout` | Inter | 14 / 20 | Regular | SemiBold |
| `subheadline` | Inter | 13 / 16 | Regular | SemiBold |
| `footnote` | Inter | 12 / 16 | Regular | SemiBold |
| `caption1` | Inter | 11 / 16 | Regular | SemiBold |
| `caption2` | Inter | 11 / 12 | Medium | Bold |

Body text is 15 pixels: readable on a desktop screen at arm's length, still
large enough to touch. `caption2` is for one-line badges.

`Label { textStyle: Theme.type.body }` sets everything. A plain `Text` can take
`font: Theme.type.body.font` and `lineHeight: Theme.type.body.lineHeight` with
`lineHeightMode: Text.FixedHeight`.

## Spacing and radii

Spacing is on a 4-pixel grid: `xxs` 4, `xs` 8, `sm` 12, `md` 16, `lg` 20,
`xl` 24, `xxl` 32, `xxxl` 48. `margin` (16) is between a screen's edge and its
content; `touchTarget` (44) is the smallest size of anything to hit.

Radii: `xs` 4, `sm` 8, `md` 12, `lg` 16, `xl` 24, `xxl` 32, and `pill` (half
the height). Use the named ones: `control` 8 (buttons, fields), `card` 12
(list groups, banners), `panel` 16 (the dock, Control Centre), `sheet` 24
(sheets, alerts). App icons are squircles with a corner of `iconRatio`
(0.2237) of their size.

## Materials

Three translucent materials, `thin`, `regular` and `thick`, each with a tint,
a fallback and a hairline border:

- **Over the wallpaper**, the tint lies over the wallpaper blurred: the status
  bar and the dock use `thin`, Control Centre `regular`, banners, sheets and
  alerts `thick`.
- **Over anything else**, the surface uses its fallback, almost opaque.

Live blur is too slow for the Raspberry Pi's GPU. `BlurredBackdrop` blurs the
wallpaper once (radius 64, saturation +0.4) and keeps the result as a texture;
it blurs again only when the wallpaper changes. `MaterialRect` shows the part
of that texture under it, with rounded corners, and the tint on top:

```qml
Image { id: wallpaper; anchors.fill: parent; source: "..." }
BlurredBackdrop { id: backdrop; source: wallpaper }
MaterialRect {
    x: 24; y: 24; width: 320; height: 200
    material: Theme.material.regular
    backdrop: backdrop.texture
    backdropOffset: Qt.point(x, y)   // where it is, in the wallpaper's coordinates
}
```

A surface in another window, such as the dock, loads the same blurred picture
as an image: `BlurredBackdrop` belongs where the wallpaper is drawn.

## Motion and Reduce Motion

Four spring presets, set by how long a swing takes (`response`, seconds) and
how quickly it settles (`dampingRatio`, 1 is no overshoot):

| Preset | Response | Damping ratio | Overshoot | For |
|---|---|---|---|---|
| `smooth` | 0.45 s | 1 | 0 | Anything that moves |
| `snappy` | 0.3 s | 0.85 | 0.6 % | Switches, sliders, buttons |
| `bouncy` | 0.45 s | 0.65 | 6.8 % | Icons landing |
| `gentle` | 0.6 s | 1 | 0 | Sheets, Control Centre |

`Spring { preset: Theme.motion.snappy }` is a `SpringAnimation`. Qt's
SpringAnimation moves in 16 ms steps; `SpringPreset` computes the `spring` and
`damping` that make those steps land exactly on the curve of a real spring with
that response and damping ratio. The tests run Qt's SpringAnimation with each
preset and measure the overshoot.

For the rest there are durations, `fast` 150, `medium` 250 and `slow` 400 ms
(ease out, `Theme.motion.easeOut`), and `fade`, 200 ms, for opacity.

**Reduce Motion** (`Theme.reduceMotion`) stops things sliding and bouncing: the
spring presets land on their target in one frame and `fast`, `medium` and
`slow` become 0. `fade` keeps its time, so a change still shows. The Gallery
has the switch; a system-wide setting for it comes with the session and
Control Centre.

## Components

Built from the tokens, so they follow light and dark and Reduce Motion by
themselves. Each file starts with an example, and the Gallery has a page for
each. The controls are Qt Quick Templates (`QtQuick.Templates`), which give
keyboard use, accessibility and touch without a style of their own; mFruit OS
draws the rest.

| Component | What | Main properties and signals |
|---|---|---|
| `Squircle` | A rounded rectangle with continuous corners (superellipse quarters) | `radius`, `color`, `gradient`, `fillItem`, `borderColor`, `borderWidth` |
| `Glyph` | A line icon from mFruit OS's own set, on a 24-pixel grid | `name`, `size`, `color`, `weight`; `names` lists them |
| `AppIcon` | A squircle with the app's picture (all of it, scaled to cover the squircle), or a colour and a white glyph, or for an app with neither the first letter of its name on a hue the name picks; its name under it; a badge | `size`, `source`, `shaped` (the provider gives the picture its shape, which scrolls faster), `color`, `gradientColor`, `glyph`, `name`, `label`, `badge`; `clicked` |
| `Toggle` | An on/off switch (a `Switch`) | `checked`; `toggled` |
| `Slider` | A slider, horizontal or vertical, with a glyph at each end (a `Slider`) | `from`, `to`, `value`, `stepSize`, `startGlyph`, `endGlyph`; `moved` |
| `SegmentedControl` | Mutually exclusive choices on a sliding thumb | `model`, `currentIndex`; `activated(index)` |
| `GroupedList` | Rows on a rounded card, with a header and a footer | `header`, `footer`; its children are the rows |
| `ListRow` | A row: icon, title, subtitle, value, accessory | `text`, `subtitle`, `value`, `glyph`, `iconSource`, `accessory` (`ListRow.None`, `Chevron`, `Checkmark`, `Toggle`), `checked`; `clicked`, `toggled` |
| `Sheet` | A card that slides up over a dimmed background; Cancel and Done | `title`, `cancelText`, `doneText`, `doneEnabled`, `detent`, `opened`; `open()`, `close()`; `accepted`, `rejected` |
| `Alert`, `AlertPanel` | A question in the middle of a dimmed window, and its box alone | `title`, `message`, `buttons` (roles `cancel`, `default`, `destructive`), `current` (the button the keyboard is on); `open()`; `clicked(index)` |
| `SearchField` | A text field with a magnifier and a clear button (a `TextField`) | `text`, `placeholderText`; `accepted` |
| `NotificationBanner` | A notification as a card that slides in from the right edge | `appName`, `time`, `title`, `body`, `note`, `glyph`, `iconSource`, `actions` (`{key, label}`, buttons in the card), `closable` (a close button under the pointer), `raised` (its shadow), `timeout` (waits while the pointer is over it), `slideDistance`, `backdrop`, `hovered`, `away`; `show()`, `dismiss()`; `clicked`, `dismissed`, `actionChosen(key)` |
| `ControlCentreTile` | A tile of Control Centre: a button, a wide button, or a level | `kind` (`ControlCentreTile.Button`, `Wide`, `Slider`), `glyph`, `title`, `subtitle`, `checked`, `value`, `backdrop`, `dragging`; `toggled`, `moved`, `glyphTapped` (a tap on a level's glyph, or Space) |
| `ActivityIndicator` | Something under way: a ring of bars that turns | `running`, `size`, `color` |

As with Qt's own controls, a tap on a `Toggle` or a checkable row sets
`checked` itself, which ends a binding on it. To follow a value that can also
change elsewhere, use a `Binding` element, as the Gallery's sidebar does.

How they move, and what Reduce Motion changes:

| Component | Moves with | Under Reduce Motion |
|---|---|---|
| `Toggle`, `SegmentedControl`, `AppIcon` (pressed) | `snappy` | Jumps |
| `Sheet` | `gentle` | Fades in and out instead of sliding |
| `Alert` | `snappy`, from a little larger | Fades only |
| `NotificationBanner` | `smooth` | Fades in and out instead of sliding |
| `ActivityIndicator` | Turns once a second, in eight steps | Turns all the same: it is small |

The squircle's corner starts 1.5287 times its radius from each corner, where a
circular corner would start at its radius, and passes through the same point
at 45°: the two look the same size, the squircle smoother. The glyphs and the
squircles are `Shape`s, drawn by Qt's curve renderer on the GPU.


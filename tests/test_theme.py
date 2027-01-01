"""The MFruit QML module (desktop/themes/MFruit) and the Gallery
(desktop/gallery).

The first tests read the QML files: the qmldir lists every file, every token
is in the lists the Gallery and these tests go through, so the Gallery shows
every token, and every component is on a Gallery page.

The rest run the QML with Qt's qml tool, on Qt's offscreen platform: they need
Qt 6 and its QML modules, which the build container does not have, so they
skip there. `make pkgtest` runs them after it has installed mfruitos-theme and
so Qt. $MFRUITOS_QML names another qml tool to use, such as a stand-in for a
newer or older Qt. They check the values: text contrast in light and dark,
the type scale on the 4-pixel grid, spacing and radii, the materials, and
that Qt's SpringAnimation, driven by each spring preset, moves like a real
spring and lands at once with Reduce Motion. tests/qml/components-probe.qml
drives every component through its API: the squircle's outline, the toggle's
knob, the slider's fill and clamping, the segmented control's thumb, the
list's lines, the search field's clear button, the alert's layout and roles,
the sheet's slide and fade, the banner's timeout and the Control Centre
tiles.
"""

import re

import pytest

from qmltools import (GALLERY, MODULE, REPO, THEMES, contrast, over, parse_colour, qml_runtime,
                      run_qml, simulate_spring, spring_overshoot, tagged, warnings)


def qml_files(directory):
    return sorted(p.name for p in directory.glob("*.qml"))


def declared(file, kind):
    """Names of the properties of this type that a QML file declares."""
    text = (MODULE / file).read_text()
    return re.findall(rf"^\s+(?:required |readonly )*property {kind} (\w+)", text, re.M)


# The files ------------------------------------------------------------------

def test_qmldir_lists_every_file_of_the_module():
    lines = (MODULE / "qmldir").read_text().splitlines()
    assert lines[0] == "module MFruit"
    listed = sorted(line.split()[-1] for line in lines if line.endswith(".qml"))
    assert listed == qml_files(MODULE)
    assert "singleton Theme 1.0 Theme.qml" in lines
    for line in lines[1:]:
        if line.endswith(".qml") and not line.startswith("singleton"):
            name, _, file = line.split()
            assert file == f"{name}.qml"


def test_theme_is_a_singleton():
    assert "pragma Singleton" in (MODULE / "Theme.qml").read_text().splitlines()


def test_gallery_shows_every_colour():
    colours = declared("Colors.qml", "color")
    js = (GALLERY / "tokens.js").read_text()
    shown = re.findall(r'"(\w+)"', "".join(re.findall(r"names: \[(.*?)\]", js, re.S)))
    assert sorted(shown) == sorted(colours)
    assert len(shown) == len(set(shown)), "a colour is in two groups"


def test_lists_hold_every_token():
    """The Gallery goes through these lists, so a token missing from them
    would not be shown."""
    styles = declared("TypeScale.qml", "TextStyle")
    listed = re.search(r"property list<TextStyle> all: \[(.*?)\]", (MODULE / "TypeScale.qml").read_text(), re.S)
    assert [s.strip() for s in listed.group(1).split(",")] == styles

    springs = declared("Motion.qml", "SpringPreset")
    listed = re.search(r"property list<SpringPreset> springs: \[(.*?)\]", (MODULE / "Motion.qml").read_text(), re.S)
    assert [s.strip() for s in listed.group(1).split(",")] == springs

    materials = declared("Materials.qml", "MaterialStyle")
    listed = re.search(r"property list<MaterialStyle> all: \[(.*?)\]", (MODULE / "Materials.qml").read_text(), re.S)
    assert [s.strip() for s in listed.group(1).split(",")] == materials == ["thin", "regular", "thick"]

    for file, extra in (("Spacing.qml", {"unit", "margin", "touchTarget"}),
                        ("Radii.qml", {"control", "card", "panel", "sheet"})):
        sizes = [name for name in declared(file, "int") if name not in extra]
        steps = re.findall(r'\{ name: "(\w+)", value: (\w+) \}', (MODULE / file).read_text())
        assert [name for name, _ in steps] == sizes
        assert all(name == value for name, value in steps)


def test_package_links_to_the_code():
    pkg = REPO / "packages" / "mfruitos-theme"
    assert (pkg / "MFruit").resolve() == MODULE
    assert (pkg / "gallery").resolve() == GALLERY


COMPONENTS = ["Glyph", "Squircle", "AppIcon", "Toggle", "Slider", "SegmentedControl", "GroupedList", "ListRow",
              "SearchField", "AlertPanel", "Alert", "Sheet", "NotificationBanner", "ControlCentreTile",
              "ActivityIndicator"]


def test_every_component_is_on_a_gallery_page():
    pages = {p.name: p.read_text() for p in GALLERY.glob("*Section.qml")}
    for name in COMPONENTS:
        assert (MODULE / f"{name}.qml").is_file(), name
        shown_on = [page for page, text in pages.items() if re.search(rf"^\s*{name} \{{", text, re.M)]
        assert shown_on, f"no Gallery page shows {name}"


def test_every_gallery_page_is_in_the_sidebar():
    main = (GALLERY / "Main.qml").read_text()
    names = re.findall(r'\{ name: "([^"]+)", group: "(?:Tokens|Components)" \}', main)
    pages = re.search(r"model: \[(coloursPage.*?)\]", main, re.S).group(1)
    assert len(names) == len([p for p in pages.split(",") if p.strip()]) == 16
    for page in GALLERY.glob("*Section.qml"):
        assert f"{page.stem} {{" in main, f"{page.name} is not in Main.qml"


def test_no_apple_fonts():
    for path in list(MODULE.glob("*.qml")) + list(GALLERY.glob("*.qml")):
        text = path.read_text()
        for name in ("SF Pro", "San Francisco", "Helvetica", "SF Mono", "New York"):
            assert name not in text, f"{path.name} names {name}"


# Running the QML ------------------------------------------------------------

@pytest.fixture(scope="module")
def qml():
    tool = qml_runtime()
    if tool is None:
        pytest.skip("no qml tool: make pkgtest runs these after installing Qt")
    return tool


def gallery(qml, *args):
    return run_qml([qml, "-I", str(THEMES), str(GALLERY / "Main.qml"), "--", *args])


@pytest.fixture(scope="module")
def tokens(qml):
    output = gallery(qml, "--tokens")
    assert warnings(output) == [], output
    [dump] = tagged(output, "TOKENS")
    return dump


@pytest.fixture(scope="module")
def reduced(qml):
    [dump] = tagged(gallery(qml, "--tokens", "--reduce-motion"), "TOKENS")
    return dump


SURFACES = ["background", "secondaryBackground", "tertiaryBackground",
            "groupedBackground", "secondaryGroupedBackground", "tertiaryGroupedBackground"]


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_text_colours_are_readable(tokens, scheme):
    colours = tokens["colors"][scheme]
    surfaces = {colours[name] for name in SURFACES}
    # The minimum contrast on every background of the palette: label passes
    # WCAG AAA, the others AA for text, tertiary and placeholder AA for large
    # text and controls. Quaternary is for decoration only.
    minimum = {"label": 7, "secondaryLabel": 4.5, "tertiaryLabel": 3, "placeholder": 3,
               "link": 4.5, "success": 4.5, "warning": 4.5, "danger": 4.5, "info": 4.5}
    failures = []
    for name, ratio in minimum.items():
        for surface in surfaces:
            got = contrast(colours[name], surface)
            if got < ratio:
                failures.append(f"{name} {colours[name]} on {surface}: {got:.2f} < {ratio}")
    assert failures == []


# GNOME's names, which GSettings' accent-color takes
# (org.gnome.desktop.GDesktopAccentColor), in its order.
ACCENTS = ["blue", "teal", "green", "yellow", "orange", "red", "pink", "purple", "slate"]
# The tokens an accent sets.
ACCENT_TOKENS = ["accent", "accentLabel", "link", "selection", "focusRing"]


@pytest.mark.parametrize("scheme", ["lightContrast", "darkContrast"])
def test_more_contrast_is_more(tokens, scheme):
    """Increase Contrast: text at 7:1 on every background, lines and the edges
    of what can be pressed at 3:1, and nothing shows through the materials."""
    colours, plain = tokens["colors"][scheme], tokens["colors"][scheme.removesuffix("Contrast")]
    minimum = dict.fromkeys(["label", "secondaryLabel", "tertiaryLabel", "placeholder", "link",
                             "success", "warning", "danger", "info"], 7)
    minimum |= {"separator": 3, "opaqueSeparator": 3, "focusRing": 7}
    failures = []
    for name, ratio in minimum.items():
        for surface in {colours[name] for name in SURFACES}:
            got = contrast(colours[name], surface)
            if got < ratio or got < contrast(plain[name], surface) - 0.01:
                failures.append(f"{name} {colours[name]} on {surface}: {got:.2f}")
    assert failures == []
    for name, accent in tokens["accents"][scheme].items():
        assert contrast(accent["accentLabel"], accent["accent"]) >= 7, name
        assert all(contrast(accent["accent"], colours[surface]) >= 7 for surface in SURFACES), name
        assert parse_colour(accent["focusRing"])[3] == 1, name
    for name, material in tokens["materials"][scheme].items():
        assert parse_colour(material["tint"])[3] == parse_colour(material["fallback"])[3] == 1, name
        assert contrast(material["border"], material["tint"]) >= 3, name
        assert contrast(colours["secondaryLabel"], material["tint"]) >= 7, name


def test_contrast_and_text_size_are_used_when_asked_for(qml, tokens):
    assert tokens["inUse"] == tokens["colors"]["light"] or tokens["inUse"] == tokens["colors"]["dark"]
    output = gallery(qml, "--tokens", "--contrast", "--text-scale", "1.5", "--scheme", "dark", "--accent", "blue")
    assert warnings(output) == [], output
    [dump] = tagged(output, "TOKENS")
    assert dump["inUse"] == dump["colors"]["darkContrast"]
    assert dump["inUse"]["accent"] == tokens["accents"]["darkContrast"]["blue"]["accent"]
    # All of the type grows, on the grid, and the lines stay high enough.
    assert dump["type"]["body"]["pixelSize"] == 23 and dump["type"]["body"]["lineHeight"] == 32
    for name, style in dump["type"].items():
        assert style["pixelSize"] == int(tokens["type"][name]["pixelSize"] * 1.5 + 0.5), name
        assert style["lineHeight"] % 4 == 0 and style["lineHeight"] >= style["pixelSize"] * 1.05, name


@pytest.mark.parametrize("scale", ["1.125", "1.25", "1.375"])
def test_every_text_size_has_room(qml, scale):
    [dump] = tagged(gallery(qml, "--tokens", "--text-scale", scale), "TOKENS")
    for name, style in dump["type"].items():
        assert style["lineHeight"] % 4 == 0 and style["lineHeight"] >= style["pixelSize"] * 1.05, name


@pytest.mark.parametrize("scheme", ["light", "dark", "lightContrast", "darkContrast"])
def test_accents_are_gnomes(tokens, scheme):
    assert list(tokens["accents"][scheme]) == ACCENTS
    for name, colours in tokens["accents"][scheme].items():
        assert sorted(colours) == sorted(ACCENT_TOKENS), name
    # Nine colours, not one of them twice.
    assert len({colours["accent"] for colours in tokens["accents"][scheme].values()}) == len(ACCENTS)


@pytest.mark.parametrize("name", ACCENTS)
@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_every_accent_is_readable(tokens, scheme, name):
    accent, colours = tokens["accents"][scheme][name], tokens["colors"][scheme]
    # Text on it, and it as text (links too) on every background: WCAG AA.
    assert contrast(accent["accentLabel"], accent["accent"]) >= 4.5
    for surface in SURFACES:
        assert contrast(accent["accent"], colours[surface]) >= 4.5, surface
        assert contrast(accent["link"], colours[surface]) >= 4.5, surface
    # A ring round what has the keyboard stands out (3:1); selected text can
    # still be read through the selection.
    selected = "#" + "".join(f"{round(v * 255):02x}" for v in over(accent["selection"], colours["background"]))
    assert contrast(colours["label"], selected) >= 7
    for translucent in ("selection", "focusRing"):
        assert parse_colour(accent[translucent])[3] < 1


def test_the_accent_is_orange_until_another_is_chosen(tokens):
    assert tokens["accent"] == "orange"
    for scheme in ("light", "dark"):
        for token in ACCENT_TOKENS:
            assert tokens["colors"][scheme][token] == tokens["accents"][scheme]["orange"][token]


def test_choosing_an_accent_changes_only_its_colours(qml, tokens):
    [blue] = tagged(gallery(qml, "--tokens", "--accent", "blue"), "TOKENS")
    assert blue["accent"] == "blue"
    for scheme in ("light", "dark"):
        for token, value in blue["colors"][scheme].items():
            expected = tokens["accents"][scheme]["blue"] if token in ACCENT_TOKENS else tokens["colors"][scheme]
            assert value == expected[token], token


def test_an_unknown_accent_is_orange(qml, tokens):
    output = gallery(qml, "--tokens", "--accent", "octarine")
    [dump] = tagged(output, "TOKENS")
    assert dump["colors"] == tokens["colors"]


def test_light_and_dark_differ_and_labels_step_down(tokens):
    light, dark = tokens["colors"]["light"], tokens["colors"]["dark"]
    assert light["background"] != dark["background"]
    for colours in (light, dark):
        steps = [contrast(colours[name], colours["background"])
                 for name in ("label", "secondaryLabel", "tertiaryLabel", "quaternaryLabel")]
        assert steps == sorted(steps, reverse=True)
        fills = [parse_colour(colours[name])[3]
                 for name in ("fill", "secondaryFill", "tertiaryFill", "quaternaryFill")]
        assert fills == sorted(fills, reverse=True) and fills[-1] > 0


def test_type_scale(tokens):
    styles = list(tokens["type"].values())
    assert tokens["fontFamily"] == "Inter" and tokens["displayFontFamily"] == "Inter Display"
    sizes = [s["pixelSize"] for s in styles]
    assert sizes == sorted(sizes, reverse=True)
    for name, s in tokens["type"].items():
        assert s["lineHeight"] % 4 == 0, name
        assert s["lineHeight"] >= s["pixelSize"] * 1.05, name
        assert s["emphasizedWeight"] > s["weight"], name
        display = s["pixelSize"] >= 20
        assert s["family"] == ("Inter Display" if display else "Inter"), name
        tracking = -0.0223 + 0.185 * 2.718281828459045 ** (-0.1745 * s["pixelSize"])
        expected = (tracking / 2 if display else tracking) * s["pixelSize"]
        assert abs(s["letterSpacing"] - expected) < 0.006, name
    assert tokens["type"]["body"]["pixelSize"] == 15


def test_spacing_is_on_the_4_pixel_grid(tokens):
    values = list(tokens["space"].values())
    assert tokens["spaceNamed"]["unit"] == 4
    assert all(v % 4 == 0 for v in values) and values == sorted(set(values))
    assert all(v % 4 == 0 for v in tokens["spaceNamed"].values())
    assert tokens["spaceNamed"]["touchTarget"] >= 44


def test_radii(tokens):
    values = list(tokens["radius"].values())
    assert values == sorted(set(values))
    named = tokens["radiusNamed"]
    assert named["control"] < named["card"] < named["panel"] < named["sheet"]
    assert {named[k] for k in ("control", "card", "panel", "sheet")} <= set(values)
    assert 0.2 < named["iconRatio"] < 0.25


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_materials(tokens, scheme):
    materials = tokens["materials"][scheme]
    assert list(materials) == ["thin", "regular", "thick"]
    alphas = [parse_colour(m["tint"])[3] for m in materials.values()]
    assert alphas == sorted(alphas) and 0 < alphas[0] and alphas[-1] < 1
    for m in materials.values():
        assert parse_colour(m["fallback"])[3] >= 0.9
    assert tokens["materials"]["blurRadius"] >= 32


def test_spring_presets_are_real_springs(tokens):
    """The spring and damping each preset gives SpringAnimation make it move
    like a spring with the preset's damping ratio: the overshoot a real
    spring would have, and the quicker response settles sooner."""
    springs = tokens["motion"]["springs"]
    assert list(springs) == ["smooth", "snappy", "bouncy", "gentle"]
    for name, p in springs.items():
        peak, settle = simulate_spring(p["spring"], p["damping"])
        assert abs((peak - 100) / 100 - spring_overshoot(p["dampingRatio"])) < 0.002, name
        assert abs(p["overshoot"] - spring_overshoot(p["dampingRatio"])) < 1e-9, name
        assert 0 < settle < 2 * p["response"], name
    assert springs["smooth"]["dampingRatio"] == springs["gentle"]["dampingRatio"] == 1
    assert springs["snappy"]["response"] < springs["smooth"]["response"] < springs["gentle"]["response"]
    assert springs["bouncy"]["overshoot"] > 0.05


def test_reduce_motion_stops_movement_and_keeps_fades(tokens, reduced):
    assert not tokens["motion"]["reduced"] and reduced["motion"]["reduced"]
    for name, p in reduced["motion"]["springs"].items():
        assert p["naturalSpring"] == tokens["motion"]["springs"][name]["spring"]
        peak, settle = simulate_spring(p["spring"], p["damping"])
        assert abs(peak - 100) < 1e-9 and settle <= 0.016, name
    for key in ("fast", "medium", "slow"):
        assert tokens["motion"][key] > 0 and reduced["motion"][key] == 0
    assert reduced["motion"]["fade"] == tokens["motion"]["fade"] > 0


def test_spring_animation_in_qt(qml):
    """Qt's own SpringAnimation, through the module's Spring: the overshoot
    of a real spring, and with Reduce Motion the target at once."""
    output = run_qml([qml, "-I", str(THEMES), str(REPO / "tests" / "qml" / "spring-probe.qml")])
    assert warnings(output) == [], output
    [probe] = tagged(output, "PROBE")
    ratios = {"smooth": 1, "snappy": 0.85, "bouncy": 0.65, "gentle": 1}
    for name, ratio in ratios.items():
        measured = probe["springs"][name]
        assert abs((measured["peak"] - 100) / 100 - spring_overshoot(ratio)) < 0.005, (name, measured)
        assert probe["reduced"][name]["x"] == 100, (name, probe["reduced"][name])


def test_gallery_options(qml):
    for section in ("motion", "app-icons", "Control Centre"):
        output = gallery(qml, "--tokens", "--scheme", "dark", "--section", section)
        assert warnings(output) == [], output
        assert len(tagged(output, "TOKENS")) == 1
    output = gallery(qml, "--tokens", "--no-such-option")
    assert "unknown option --no-such-option" in output
    assert "no section nowhere" in gallery(qml, "--tokens", "--section", "nowhere")


# The components ---------------------------------------------------------------

@pytest.fixture(scope="module")
def probe(qml):
    output = run_qml([qml, "-I", str(THEMES), str(REPO / "tests" / "qml" / "components-probe.qml")])
    # The probe asks for a glyph that does not exist, to see the warning.
    assert "Glyph: no glyph named nosuch" in output, output
    assert [w for w in warnings(output) if "no glyph named nosuch" not in w] == [], output
    assert output.count("no glyph named nosuch") == 2, output
    [result] = tagged(output, "PROBE")
    return result


def test_squircle_outline(probe):
    """Straight sides, corners that start 1.53 x the radius along each side
    and pass through a circular corner's 45-degree point, mirrored left to
    right and top to bottom, closed."""
    square = probe["squircle"]
    points, r = square["points"], square["radius"]
    assert abs(r - 120 * 0.2237) < 1e-9
    assert len(points) == 4 * 13 + 1 and points[0] == points[-1]
    assert all(0 <= x <= 120 and 0 <= y <= 120 for x, y in points)
    e = 1.5287 * r
    assert abs(points[0][0]) < 1e-9 and abs(points[0][1] - e) < 1e-6
    assert abs(points[12][0] - e) < 1e-6 and abs(points[12][1]) < 1e-9
    assert abs(points[13][0] - (120 - e)) < 1e-6 and abs(points[13][1]) < 1e-9
    assert abs(points[6][0] - r * (1 - 0.5 ** 0.5)) < 1e-6 and abs(points[6][0] - points[6][1]) < 1e-9
    xs = sorted(round(x, 6) for x, _ in points[:-1])
    assert xs == sorted(round(120 - x, 6) for x, _ in points[:-1])
    ys = sorted(round(y, 6) for _, y in points[:-1])
    assert ys == sorted(round(120 - y, 6) for _, y in points[:-1])
    # A radius far too large for the size: one superellipse, no NaN.
    pill = probe["squircle"]["pill"]
    assert all(0 <= x <= 44 and 0 <= y <= 44 for x, y in pill)
    assert max(x for x, _ in pill) == 44
    # Worked out once for a size: a list has many icons of one.
    assert square["shared"] and square["other"]


def test_glyphs(probe):
    glyphs = probe["glyphs"]
    assert glyphs["drawn"] == glyphs["names"]
    for name in ("search", "xmark", "chevronRight", "checkmark", "wifi", "bluetooth", "moon", "speaker", "sun", "bell",
                 "bellSlash", "keyboard", "switches", "gear", "drive", "folder", "package", "trash"):
        assert name in glyphs["names"]


def test_toggle(probe):
    toggle = probe["toggle"]
    assert toggle["width"] == 52
    # Reduce Motion: on, the knob at the right end at once.
    assert toggle["checked"] and toggle["knobX"] == 52 - 28 - 2
    # Without it the knob springs back through the frames in between.
    assert toggle["between"] >= 3
    assert not toggle["backChecked"] and toggle["backX"] == 2


def test_slider(probe):
    slider = probe["slider"]
    assert slider["afterIncrease"] == 45
    assert slider["high"] == 100 and slider["low"] == 0
    assert slider["fillWidth"] == slider["grooveWidth"] / 2
    assert slider["vFillHeight"] == slider["vGrooveHeight"] / 4
    assert slider["vFillY"] == slider["vGrooveHeight"] * 3 / 4


def test_segmented_control(probe):
    seg = probe["segmented"]
    assert seg["afterSelect"]["index"] == 2
    assert seg["afterSelect"]["thumbX"] == 2 * seg["afterSelect"]["segmentWidth"] + 2
    # Selecting the same segment again, one out of range, or setting
    # currentIndex from code does not emit activated.
    assert probe["signals"]["segmented"] == 1
    assert seg["indexFromCode"] == 0


def test_grouped_list_and_rows(probe):
    lst = probe["list"]
    assert lst["rowWidths"] == [lst["listWidth"]] * 3
    assert lst["first"] == [True, False, False] and lst["last"] == [False, False, True]
    assert lst["separators"] == [True, True, False]
    assert lst["rowToggleCheckable"] and lst["rowToggleChecked"] and lst["innerToggleChecked"]
    assert lst["checkmarkShown"] and not lst["checkmarkHidden"]
    assert not lst["chevronRowCheckable"]


def test_search_field(probe):
    search = probe["search"]
    assert search["empty"] == {"placeholder": True, "clear": False}
    assert search["typed"] == {"placeholder": False, "clear": True}
    assert search["cleared"] == ""


def test_alert(probe):
    alert = probe["alert"]
    assert alert["opened"] and alert["visible"]
    assert alert["sideBySide"] and not alert["threeSideBySide"]
    assert alert["cancelIndex"] == 0 and alert["defaultIndex"] == -1
    # The same box above the buttons, whether they stack or not.
    assert alert["threeHeightOver"] == alert["oneHeightOver"] > 0
    assert alert["steps"] == [0, 1, 0, 1]
    assert not alert["afterChoose"] and not alert["visibleAfterFade"]
    assert probe["signals"]["alert0"] == 1


def test_sheet(probe):
    sheet = probe["sheet"]
    assert sheet["height"] == sheet["parentHeight"] / 2
    assert sheet["y"] == sheet["parentHeight"] - sheet["height"] and sheet["visible"]
    # Reduce Motion: it fades out in place and is gone.
    assert sheet["opacityAfterReject"] == 0 and not sheet["visibleAfterReject"]
    assert probe["signals"]["sheetRejected"] == 1
    # Without it, it slides up through the frames in between.
    assert sheet["slideBetween"] >= 3 and sheet["slideEnd"] == sheet["y"]


def test_notification_banner(probe):
    banner = probe["banner"]
    assert banner["shown"] and banner["cardX"] == 0
    assert not banner["shownAfterTimeout"]
    # Without Reduce Motion it slides in from beyond its right side, through
    # the places in between, and no further.
    assert banner["slideFrom"] > 300 and banner["slideBetween"] >= 3
    assert banner["slideEnd"] == 0 and banner["slideLeast"] >= -0.5
    # Its buttons are inside the card.
    assert banner["buttonsBottom"] <= banner["buttonsCardHeight"]
    assert probe["signals"]["bannerDismissed"] == 1
    # With no timeout it stays until it is dismissed.
    assert banner["keptAfterTimeout"]
    assert probe["signals"]["keptBannerDismissed"] == 1


def test_control_centre_tiles(probe):
    tile = probe["tile"]
    assert tile["sizes"] == [72, 72, 156, 72, 72, 156]
    assert tile["full"]["value"] == 1 and tile["full"]["height"] == tile["full"]["tileHeight"]
    assert tile["half"] == 78
    # 1.5 clamped to 1, then 1 again (no change), then 0.5.
    assert probe["signals"]["tileMoved"] == 4
    assert tile["checked"] and probe["signals"]["tileToggled"] == 1
    # A slider's glyph takes taps in a 48-pixel square around it, at its foot;
    # Control Centre mutes the volume with it.
    assert tile["glyphArea"] == [12, 104, 48, 48]
    # A tap, and a screen reader's.
    assert probe["signals"]["tileGlyphTapped"] == 2
    assert abs(tile["reader"]["louder"] - 0.6) < 1e-9 and abs(tile["reader"]["after"] - 0.5) < 1e-9
    assert tile["reader"]["pressed"] == [False, True, False]
    assert tile["reader"]["checkable"] == [True, False]
    assert tile["dragging"] is False


def test_activity_indicator(probe):
    # Eight steps a second, each a bar further. One that turns smoothly has
    # the whole window drawn 60 times a second, for as long as it turns.
    angles = probe["spinner"]["angles"]
    assert 3 <= len(angles) <= 6, angles
    assert all(angle % 45 == 0 for angle in angles), angles
    assert all((b - a) % 360 == 45 for a, b in zip(angles, angles[1:])), angles
    assert probe["spinner"]["hidden"] == []


def test_app_icon(probe):
    icon = probe["appIcon"]
    assert icon["badgeHidden"] and icon["badgeShown"]
    assert icon["plainHeight"] == 60
    assert icon["labelledHeight"] == 60 + 4 + 16
    # Its frame, the picture, the squircle, the letter, and a holder each for
    # the edge, the glyph, the pressed shade, the badge and the label: what
    # does not show is not made.
    assert icon["plainItems"] <= 10

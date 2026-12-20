"""The MFruit QML module (desktop/themes/MFruit) and the Gallery
(desktop/gallery).

The first tests read the QML files: the qmldir lists every file, and every
token is in the lists the Gallery and these tests go through, so the Gallery
shows every token.

The rest run the QML with Qt's qml tool, on Qt's offscreen platform: they need
Qt 6 and its QML modules, which the build container does not have, so they
skip there. `make pkgtest` runs them after it has installed mfruitos-theme and
so Qt. $MFRUITOS_QML names another qml tool to use, such as a stand-in for a
newer or older Qt. They check the values: text contrast in light and dark,
the type scale on the 4-pixel grid, spacing and radii, the materials, and
that Qt's SpringAnimation, driven by each spring preset, moves like a real
spring and lands at once with Reduce Motion.
"""

import re

import pytest

from qmltools import (GALLERY, MODULE, REPO, THEMES, contrast, parse_colour, qml_runtime, run_qml,
                      simulate_spring, spring_overshoot, tagged, warnings)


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


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_accent(tokens, scheme):
    colours = tokens["colors"][scheme]
    assert contrast(colours["accentLabel"], colours["accent"]) >= 4.5
    for surface in ("background", "secondaryBackground", "secondaryGroupedBackground"):
        assert contrast(colours["accent"], colours[surface]) >= 4.5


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
    output = gallery(qml, "--tokens", "--scheme", "dark", "--section", "motion")
    assert warnings(output) == [], output
    assert len(tagged(output, "TOKENS")) == 1
    output = gallery(qml, "--tokens", "--no-such-option")
    assert "unknown option --no-such-option" in output

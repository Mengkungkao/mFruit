"""Install the built mfruitos-theme package with apt and run the Gallery.

apt brings in Qt 6 from Debian, so the package's dependencies are complete
when the installed Gallery finds the installed MFruit module and every QML
module it imports. Then the Gallery takes a picture of every section, in
light and dark, on a virtual screen (Xvfb) with OpenGL in software (Mesa's
llvmpipe), the way it draws on a Raspberry Pi's GPU: the backgrounds have the
palette's colours and the materials show the blurred wallpaper. The pictures
are saved to $MFRUITOS_TEST_OUT/gallery when it is set.

Like the other *_dpkg.py tests these change the system, so they run only in
a throwaway container: `make pkgtest` runs them as root, after
`make packages`. They need the network for apt.
"""

import os
import shutil
import subprocess
import time
from pathlib import Path

import pytest

from qmltools import close_to, read_png, rgb8, run_qml, tagged, warnings

REPO = Path(__file__).resolve().parent.parent
DEBS = sorted((REPO / "build" / "out" / "mfruitos-theme").glob("mfruitos-theme_*_arm64.deb"))
QML_DIR = Path("/usr/lib/aarch64-linux-gnu/qt6/qml/MFruit")
GALLERY_DIR = Path("/usr/share/mfruitos-theme/gallery")
OUT = os.environ.get("MFRUITOS_TEST_OUT")
SECTIONS = ["colours", "type", "spacing", "radii", "materials", "motion",
            "app-icons", "toggles", "sliders", "segmented-controls", "lists", "sheets",
            "alerts", "search-fields", "banners", "control-centre"]

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") != "1",
                       reason="installs packages: run with make pkgtest"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") == "1" and os.geteuid() != 0,
                       reason="dpkg needs root"),
]


def run(*args, **kw):
    kw.setdefault("check", True)
    return subprocess.run(args, capture_output=True, text=True, **kw)


def apt_install(*packages):
    return run("apt-get", "install", "-y", "-q", "--no-install-recommends", *packages,
               env=dict(os.environ, DEBIAN_FRONTEND="noninteractive"))


@pytest.fixture(scope="module")
def installed(tmp_path_factory):
    assert len(DEBS) == 1, f"expected one built package, found {DEBS}: run make packages first"
    # apt wants a path it can read as its sandbox user.
    copy = tmp_path_factory.mktemp("deb") / DEBS[0].name
    shutil.copy(DEBS[0], copy)
    copy.parent.chmod(0o755)
    copy.chmod(0o644)
    run("apt-get", "update", "-q", env=dict(os.environ, DEBIAN_FRONTEND="noninteractive"))
    apt_install(str(copy))
    yield copy
    run("dpkg", "--purge", "mfruitos-theme")


def test_installs_the_module_and_the_gallery(installed):
    files = set(run("dpkg", "-L", "mfruitos-theme").stdout.split())
    module = sorted(p.name for p in (REPO / "desktop/themes/MFruit").iterdir() if p.suffix in (".qml", ".js"))
    for name in ["qmldir", *module]:
        assert str(QML_DIR / name) in files
        assert (QML_DIR / name).read_bytes() == (REPO / "desktop/themes/MFruit" / name).read_bytes()
    for name in ("Main.qml", "tokens.js"):
        assert (GALLERY_DIR / name).is_file()
    assert os.access("/usr/bin/mfruit-gallery", os.X_OK)
    assert "/usr/share/man/man1/mfruit-gallery.1.gz" in files
    # Nothing outside the module, the Gallery, the program and the docs.
    allowed = (str(QML_DIR), str(GALLERY_DIR), "/usr/bin/mfruit-gallery", "/usr/share/doc/mfruitos-theme",
               "/usr/share/man/man1/mfruit-gallery.1.gz")
    for path in files:
        if Path(path).is_file():
            assert path.startswith(allowed), path


def test_installed_gallery_runs_with_installed_qt(installed):
    """No -I: the installed module from Qt's own QML directory."""
    output = run_qml(["mfruit-gallery", "--tokens"])
    assert warnings(output) == [], output
    [tokens] = tagged(output, "TOKENS")
    assert tokens["fontFamily"] == "Inter" and tokens["displayFontFamily"] == "Inter Display"
    # fonts-inter has both cuts, in every weight the type scale uses.
    for cut in ("Inter", "InterDisplay"):
        for weight in ("Regular", "Medium", "SemiBold", "Bold", "ExtraBold"):
            assert Path(f"/usr/share/fonts/opentype/inter/{cut}-{weight}.otf").is_file(), (cut, weight)


@pytest.fixture(scope="module")
def shots(installed, tmp_path_factory):
    apt_install("xvfb", "xauth", "libgl1-mesa-dri")
    out = Path(OUT) / "gallery" if OUT else tmp_path_factory.mktemp("gallery")
    out.mkdir(parents=True, exist_ok=True)
    xvfb = subprocess.Popen(["Xvfb", ":98", "-screen", "0", "1600x1000x24", "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        for _ in range(50):
            if Path("/tmp/.X11-unix/X98").exists():
                break
            time.sleep(0.1)
        env = dict(os.environ, DISPLAY=":98", QT_QPA_PLATFORM="xcb", QSG_INFO="1")
        output = run_qml(["mfruit-gallery", "--shots", str(out)], env=env, timeout=300)
    finally:
        xvfb.terminate()
        xvfb.wait()
    (out / "gallery.log").write_text(output)
    return out, output


def test_gallery_draws_with_opengl_and_no_warnings(shots):
    out, output = shots
    assert "backend OpenGL" in output, output
    assert warnings(output) == [], output
    saved = [line.split("SHOT ", 1)[1] for line in output.splitlines() if "SHOT " in line]
    expected = [str(out / f"{scheme}-{section}.png") for scheme in ("light", "dark") for section in SECTIONS]
    assert saved == expected


def tokens_for(scheme):
    output = run_qml(["mfruit-gallery", "--tokens"])
    return tagged(output, "TOKENS")[0]["colors"][scheme]


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_pictures_have_the_palette(shots, scheme):
    out, _ = shots
    colours = tokens_for(scheme)
    width, height, rows = read_png(out / f"{scheme}-colours.png")
    assert (width, height) == (1280, 800)
    # The sidebar, below its last section, and the page right of the swatches.
    assert close_to(rows[500][100], rgb8(colours["secondaryBackground"])), rows[500][100]
    assert close_to(rows[790][1275], rgb8(colours["groupedBackground"])), rows[790][1275]


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_materials_show_the_blurred_wallpaper(shots, scheme):
    """The first row of cards lies over the wallpaper, which is orange: its
    colour comes through the tint. The second row has no backdrop and shows
    the fallback, a neutral grey."""
    out, _ = shots
    _, _, rows = read_png(out / f"{scheme}-materials.png")
    r, g, b = rows[330][450]        # thin, over the wallpaper
    assert r > b + 40, (r, g, b)
    r, g, b = rows[600][1075]       # thick, the fallback
    assert abs(r - b) < 12, (r, g, b)


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_squircles_are_drawn(shots, scheme):
    """The app icons are Shapes, drawn by the GPU's curve renderer: the first
    one, Alerts, is red inside, and its rounded corner leaves the page's
    background showing."""
    out, _ = shots
    colours = tokens_for(scheme)
    _, _, rows = read_png(out / f"{scheme}-app-icons.png")

    def red(px):
        r, g, b = px
        return r > g + 100 and r > b + 80

    # Find the icon's top left, left of its badge: where it lies depends on
    # how the text above it wraps, so on the font.
    inside = [(x, y) for y in range(80, 240) for x in range(270, 336) if red(rows[y][x])]
    assert inside, "no red app icon in the picture"
    left, top = min(x for x, _ in inside), min(y for _, y in inside)
    assert red(rows[top + 30][left + 6]), rows[top + 30][left + 6]
    corner = rows[top + 1][left + 1]
    assert close_to(corner, rgb8(colours["groupedBackground"])), corner


# The quadrants of the Gallery's picture, desktop/gallery/picture.js.
PICTURE = {"top left": (235, 64, 52), "top right": (46, 184, 92),
           "bottom left": (41, 121, 240), "bottom right": (250, 196, 30)}


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_app_icons_show_all_of_their_picture(shots, scheme):
    """The Pictures row: icons filled with a picture twice their size (an
    app's picture is bigger than its icon). The 120 px one shows each of the
    picture's four quadrants in its own corner, and its rounded corner leaves
    the page's background showing. Scaled by the item's size instead of the
    picture's, the icon showed the picture's top left quarter only."""
    out, _ = shots
    colours = tokens_for(scheme)
    width, height, rows = read_png(out / f"{scheme}-app-icons.png")

    def like(x, y, quadrant):
        return 0 <= x < width and 0 <= y < height and close_to(rows[y][x], PICTURE[quadrant], 10)

    # Points of a top left quadrant whose matching points 60 px right, down
    # and both are in the other three: only the 120 px icon has them.
    found = [(x, y) for y in range(0, height - 60, 2) for x in range(0, width - 60, 2)
             if like(x, y, "top left") and like(x + 60, y, "top right")
             and like(x, y + 60, "bottom left") and like(x + 60, y + 60, "bottom right")]
    assert len(found) > 100, f"the 120 px picture icon shows {len(found)} matching points"
    x, y = max(found)
    left = x
    while like(left - 1, y, "top left"):
        left -= 1
    top = y
    while like(left + 20, top - 1, "top left"):
        top -= 1
    assert like(left + 119 - 20, top + 119 - 20, "bottom right")
    corner = rows[top + 2][left + 2]
    assert close_to(corner, rgb8(colours["groupedBackground"])), corner


@pytest.mark.parametrize("scheme", ["light", "dark"])
def test_sidebar_marks_the_last_section(shots, scheme):
    """Control Centre is too short to scroll to the top of the page; the
    sidebar still marks it, and not Banners above it."""
    out, _ = shots
    colours = tokens_for(scheme)
    _, _, rows = read_png(out / f"{scheme}-control-centre.png")
    assert close_to(rows[538][200], rgb8(colours["accent"])), rows[538][200]
    assert close_to(rows[494][200], rgb8(colours["secondaryBackground"])), rows[494][200]

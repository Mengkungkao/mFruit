"""Install the built mfruitos-plymouth-theme package and render its splash.

The package is installed with apt, which brings in plymouth from Debian. The
tests check how the package sets and gives back the Plymouth theme, and build
an initramfs with mkinitramfs to check what of the theme goes into it. Then
they run the real plymouthd with its X11 renderer on a virtual 1920x1080
screen (Xvfb) and check the picture: the logo, the spinner turning, a message
below it, a black background. The screenshots are saved to $MFRUITOS_TEST_OUT
when it is set.

Like test_boot_config_dpkg.py these change the system, so they run only in a
throwaway container: `make pkgtest` runs them as root, after `make packages`.
They need the network for apt.
"""

import os
import shutil
import struct
import subprocess
import time
import zlib
from pathlib import Path

import pytest

REPO = Path(__file__).resolve().parent.parent
DEBS = sorted((REPO / "build" / "out" / "mfruitos-plymouth-theme").glob("mfruitos-plymouth-theme_*_all.deb"))
CONF = Path("/etc/plymouth/plymouthd.conf")
STATE = Path("/var/lib/mfruitos-plymouth-theme")
THEME_DIR = Path("/usr/share/plymouth/themes/mfruitos")
HOOK = Path("/usr/share/initramfs-tools/hooks/mfruitos-plymouth-theme")
INTER = Path("/usr/share/fonts/opentype/inter/Inter-Regular.otf")
# Where desktop-base keeps the logo that plymouth's initramfs hook copies over
# every two-step theme's watermark.png.
DEBIAN_LOGO = Path("/usr/share/desktop-base/debian-logos/logo-text-version-64.png")
KERNEL = "0.0.0-mfruitos-test"
OUT = os.environ.get("MFRUITOS_TEST_OUT")

pytestmark = [
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") != "1",
                       reason="installs packages: run with make pkgtest"),
    pytest.mark.skipif(os.environ.get("MFRUITOS_DPKG_TEST") == "1" and os.geteuid() != 0,
                       reason="dpkg needs root"),
]

WIDTH, HEIGHT = 1920, 1080
LOGO = 160                      # the watermark image, LOGO_SIZE in the package
DISC = LOGO * 120 // 128        # its orange disc: r=60 in the logo's 128-unit viewBox
LOGO_ORANGE = (0xF0, 0x8A, 0x24)


def run(*args, **kw):
    kw.setdefault("check", True)
    return subprocess.run(args, capture_output=True, text=True, **kw)


def theme_name():
    return run("plymouth-set-default-theme").stdout.strip()


@pytest.fixture(scope="module")
def deb(tmp_path_factory):
    assert len(DEBS) == 1, f"expected one built package, found {DEBS}: run make packages first"
    # apt wants a path it can read as its sandbox user.
    copy = tmp_path_factory.mktemp("deb") / DEBS[0].name
    shutil.copy(DEBS[0], copy)
    copy.parent.chmod(0o755)
    copy.chmod(0o644)
    env = dict(os.environ, DEBIAN_FRONTEND="noninteractive")
    run("apt-get", "update", "-q", env=env)
    # plymouth and plymouth-themes first, so the tests can see the
    # configuration as Debian ships it before the theme package changes it.
    run("apt-get", "install", "-y", "-q", "--no-install-recommends",
        "plymouth", "plymouth-themes", "plymouth-x11", "xvfb", env=env)
    return str(copy)


def install(deb):
    return run("apt-get", "install", "-y", "-q", "--no-install-recommends", deb,
               env=dict(os.environ, DEBIAN_FRONTEND="noninteractive"))


def remove(purge=False):
    run("dpkg", "--purge" if purge else "--remove", "mfruitos-plymouth-theme")


def test_install_sets_the_theme_and_removal_gives_back_the_configuration(deb):
    before = CONF.read_bytes()
    install(deb)
    assert theme_name() == "mfruitos"
    assert "Theme=mfruitos" in CONF.read_text().splitlines()
    remove()
    assert CONF.read_bytes() == before
    assert theme_name() != "mfruitos"
    assert not STATE.exists()


def test_a_theme_chosen_before_comes_back(deb):
    run("plymouth-set-default-theme", "spinner")
    before = CONF.read_bytes()
    install(deb)
    assert theme_name() == "mfruitos"
    remove()
    assert theme_name() == "spinner"
    assert CONF.read_bytes() == before
    run("plymouth-set-default-theme", "--reset")


def test_a_theme_chosen_after_install_is_kept(deb):
    install(deb)
    run("plymouth-set-default-theme", "spinner")
    run("dpkg-reconfigure", "mfruitos-plymouth-theme")  # what an upgrade runs
    assert theme_name() == "spinner"
    remove()
    assert theme_name() == "spinner"
    run("plymouth-set-default-theme", "--reset")


def test_other_changes_to_the_configuration_are_kept(deb):
    pristine = CONF.read_bytes()
    install(deb)
    with CONF.open("a") as f:
        f.write("ShowDelay=5\n")
    try:
        remove()
        lines = CONF.read_text().splitlines()
        assert "ShowDelay=5" in lines
        assert not [line for line in lines if line.startswith("Theme=")]
    finally:
        CONF.write_bytes(pristine)


def test_purge_leaves_no_state(deb):
    install(deb)
    remove(purge=True)
    assert not STATE.exists()
    assert theme_name() != "mfruitos"


# The initramfs -------------------------------------------------------------


def build_initramfs(tmp_path, name):
    """Build an initramfs for the fake kernel and unpack it; return the tree."""
    image = tmp_path / f"{name}.img"
    made = run("mkinitramfs", "-o", str(image), KERNEL, check=False)
    assert made.returncode == 0, made.stdout + made.stderr
    tree = tmp_path / name
    unpacked = run("unmkinitramfs", str(image), str(tree), check=False)
    assert unpacked.returncode == 0, unpacked.stdout + unpacked.stderr
    return tree


def find_one(tree, path):
    # unmkinitramfs puts the files straight in the tree, or in main/ when the
    # image also has an early part.
    found = list(tree.glob(f"**/{path}"))
    assert len(found) == 1, (path, found)
    return found[0]


def test_the_initramfs_has_the_theme_the_logo_and_inter(deb, tmp_path):
    """The splash at boot comes from the initramfs. With desktop-base
    installed, plymouth's hook would put the Debian logo in place of ours."""
    install(deb)
    modules = Path("/lib/modules") / KERNEL
    made_logo = not DEBIAN_LOGO.exists()
    try:
        # A kernel with no modules is enough for mkinitramfs.
        modules.mkdir(parents=True)
        if made_logo:
            DEBIAN_LOGO.parent.mkdir(parents=True, exist_ok=True)
            write_png([[(0xD7, 0x07, 0x51)] * 64] * 64, DEBIAN_LOGO)
        watermark = f"{THEME_DIR.relative_to('/')}/watermark.png"

        # Without the package's hook, the Debian logo goes in. If this stops
        # being true, plymouth has changed and the hook may not be needed.
        HOOK.chmod(0o644)
        try:
            tree = build_initramfs(tmp_path, "without-hook")
        finally:
            HOOK.chmod(0o755)
        assert find_one(tree, watermark).read_bytes() == DEBIAN_LOGO.read_bytes()

        tree = build_initramfs(tmp_path, "with-hook")
        theme = find_one(tree, f"{THEME_DIR.relative_to('/')}/mfruitos.plymouth").parent
        images = sorted(THEME_DIR.glob("*.png"))
        assert sorted(png.name for png in theme.glob("*.png")) == [png.name for png in images]
        for png in images:
            assert (theme / png.name).read_bytes() == png.read_bytes(), png.name
        assert "Theme=mfruitos" in find_one(tree, "etc/plymouth/plymouthd.conf").read_text().splitlines()
        find_one(tree, "usr/lib/*/plymouth/two-step.so")
        find_one(tree, "usr/lib/*/plymouth/label-pango.so")
        assert find_one(tree, str(INTER.relative_to("/"))).read_bytes() == INTER.read_bytes()
        caches = [f for f in tree.glob("**/var/cache/fontconfig/*") if f.is_file()]
        assert any(INTER.name.encode() in f.read_bytes() for f in caches), "Inter is not in the font cache"
    finally:
        shutil.rmtree(modules, ignore_errors=True)
        if made_logo:
            DEBIAN_LOGO.unlink(missing_ok=True)
        remove(purge=True)


# Rendering -------------------------------------------------------------------


def read_xwd(path):
    """The pixels of an XWD file, as rows of (r, g, b)."""
    data = path.read_bytes()
    (header_size, _version, _format, _depth, width, height, _xoffset, byte_order,
     _unit, _bit_order, _pad, bits_per_pixel, bytes_per_line, _visual, red_mask,
     green_mask, blue_mask, _bits_per_rgb, _entries, ncolors) = struct.unpack(">20I", data[:80])
    assert bits_per_pixel == 32, bits_per_pixel
    pixels = header_size + ncolors * 12
    order = "<" if byte_order == 0 else ">"

    def channel(value, mask):
        shift = (mask & -mask).bit_length() - 1
        return (value & mask) >> shift

    rows = []
    for y in range(height):
        line = data[pixels + y * bytes_per_line: pixels + y * bytes_per_line + width * 4]
        values = struct.unpack(f"{order}{width}I", line)
        rows.append([(channel(v, red_mask), channel(v, green_mask), channel(v, blue_mask))
                     for v in values])
    return rows


def write_png(rows, path):
    height, width = len(rows), len(rows[0])
    raw = b"".join(b"\0" + bytes(c for px in row for c in px) for row in rows)

    def chunk(kind, body):
        return (struct.pack(">I", len(body)) + kind + body
                + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF))

    path.write_bytes(b"\x89PNG\r\n\x1a\n"
                     + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def close_to(px, colour, tolerance=40):
    return all(abs(a - b) <= tolerance for a, b in zip(px, colour))


def bounding_box(rows, colour, area=None):
    x0, y0, x1, y1 = area or (0, 0, len(rows[0]), len(rows))
    found = [(x, y) for y in range(y0, y1) for x in range(x0, x1) if close_to(rows[y][x], colour)]
    if not found:
        return None
    xs, ys = [x for x, _ in found], [y for _, y in found]
    return min(xs), min(ys), max(xs) + 1, max(ys) + 1


@pytest.fixture(scope="module")
def screen(deb, tmp_path_factory):
    install(deb)
    assert theme_name() == "mfruitos"
    fbdir = tmp_path_factory.mktemp("xvfb")
    xvfb = subprocess.Popen(["Xvfb", ":99", "-screen", "0", f"{WIDTH}x{HEIGHT}x24",
                             "-fbdir", str(fbdir), "-nolisten", "tcp"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for _ in range(50):
        if Path("/tmp/.X11-unix/X99").exists():
            break
        time.sleep(0.1)
    yield fbdir / "Xvfb_screen0"
    xvfb.terminate()
    xvfb.wait()
    remove(purge=True)


MESSAGE = "Checking file systems"


def splash(screen, mode, logdir):
    """Start plymouthd in this mode, show the splash and a message, return two
    screenshots taken a moment apart, then stop it."""
    env = dict(os.environ, DISPLAY=":99", NO_AT_BRIDGE="1")
    log = logdir / f"plymouthd-{mode}.log"
    # The same options mfruitos-boot-config puts on cmdline.txt. Without
    # plymouth.ignore-serial-consoles plymouthd reads the host's consoles from
    # /sys/class/tty/console/active, finds a serial one, and tries only those
    # terminals (which the container does not have) instead of the X11 screen.
    run("plymouthd", f"--mode={mode}",
        "--kernel-command-line=quiet splash plymouth.ignore-serial-consoles",
        "--debug", f"--debug-file={log}", "--pid-file=/run/plymouthd-test.pid", env=env)
    try:
        run("plymouth", "show-splash", env=env)
        run("plymouth", "display-message", f"--text={MESSAGE}", env=env)
        time.sleep(3)
        first = read_xwd(screen)
        time.sleep(0.35)
        second = read_xwd(screen)
    finally:
        run("plymouth", "quit", env=env, check=False)
        time.sleep(1)
    if OUT:
        out = Path(OUT)
        out.mkdir(parents=True, exist_ok=True)
        write_png(first, out / f"plymouth-{mode}.png")
        shutil.copy(log, out / log.name)
    return first, second


@pytest.mark.parametrize("mode", ["boot", "shutdown", "reboot"])
def test_splash_shows_the_logo_a_turning_spinner_and_text(screen, mode, tmp_path):
    first, second = splash(screen, mode, tmp_path)

    # The logo: a 160-pixel image, centred, just above the middle; its orange
    # disc fills all but a 5-pixel margin of it.
    box = bounding_box(first, LOGO_ORANGE, (0, 0, WIDTH, int(HEIGHT * 0.62)))
    assert box is not None, "no logo on the screen"
    left = round(WIDTH * 0.5 - LOGO * 0.5) + (LOGO - DISC) // 2
    top = round(HEIGHT * 0.45 - LOGO * 0.45) + (LOGO - DISC) // 2
    assert abs(box[0] - left) <= 2 and abs(box[2] - (left + DISC)) <= 2, box
    assert abs(box[1] - top) <= 2 and abs(box[3] - (top + DISC)) <= 2, box

    # The spinner, centred at 70% of the height, turns between the two shots.
    cx, cy = WIDTH // 2, int(HEIGHT * 0.7)
    spinner = (cx - 24, cy - 24, cx + 24, cy + 24)
    assert bounding_box(first, LOGO_ORANGE, spinner) is not None, "no spinner"
    changed = {(x, y) for y in range(HEIGHT) for x in range(WIDTH) if first[y][x] != second[y][x]}
    assert changed, "the spinner does not turn"
    assert all(spinner[0] <= x < spinner[2] and spinner[1] <= y < spinner[3] for x, y in changed)

    # The message, in white, centred below the spinner.
    text = bounding_box(first, (255, 255, 255), (0, spinner[3], WIDTH, HEIGHT))
    assert text is not None, "no message below the spinner"
    assert abs((text[0] + text[2]) / 2 - cx) <= 12, text
    assert text[1] < HEIGHT * 0.85, text

    # Black everywhere else: the corners and the rows between logo and spinner.
    for x, y in [(0, 0), (WIDTH - 1, 0), (0, HEIGHT - 1), (WIDTH - 1, HEIGHT - 1),
                 (cx, (box[3] + spinner[1]) // 2)]:
        assert first[y][x] == (0, 0, 0), (x, y, first[y][x])

"""Helpers for the tests of the MFruit QML module and the Gallery
(test_theme.py, test_theme_dpkg.py): running QML, reading its output and
pictures, and the colour and spring arithmetic the tests check against."""

import json
import math
import os
import re
import struct
import subprocess
import tempfile
import zlib
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
THEMES = REPO / "desktop" / "themes"
MODULE = THEMES / "MFruit"
GALLERY = REPO / "desktop" / "gallery"


def qml_runtime():
    """Qt's qml tool, or the stand-in named by $MFRUITOS_QML; None if neither."""
    tool = os.environ.get("MFRUITOS_QML") or "/usr/lib/qt6/bin/qml"
    return tool if Path(tool).exists() else None


def run_qml(argv, platform="offscreen", timeout=150, env=None):
    """Run a QML program; return (the lines it printed, stderr). Qt prints
    console.info() on stderr, as "qml: ..." from the qml tool."""
    full_env = dict(os.environ if env is None else env)
    full_env.setdefault("QT_QPA_PLATFORM", platform)
    if "XDG_RUNTIME_DIR" not in full_env:
        full_env["XDG_RUNTIME_DIR"] = tempfile.mkdtemp(prefix="runtime-")  # mode 0700, as Qt wants
    result = subprocess.run(argv, capture_output=True, text=True, timeout=timeout, env=full_env)
    output = result.stdout + result.stderr
    assert result.returncode == 0, f"{argv} exited with {result.returncode}:\n{output}"
    return output


def tagged(output, tag):
    """The JSON after `tag ` on every line that has it."""
    return [json.loads(line.split(tag + " ", 1)[1]) for line in output.splitlines() if tag + " " in line]


# QML prints a warning with the file it comes from; the qml tool and the engine
# also have a few of their own.
WARNING = re.compile(r"file://|qrc:/|TypeError|ReferenceError|is not a type|failed to load|"
                     r"Cannot assign|Unable to assign|is not defined|module .* is not installed")


def warnings(output):
    return [line for line in output.splitlines() if WARNING.search(line)]


# Colour arithmetic, as WCAG 2 defines contrast.

def parse_colour(text):
    """'#rrggbb' or '#aarrggbb' (Qt's order) to (r, g, b, a), each 0..1."""
    digits = text.lstrip("#")
    alpha = 1.0
    if len(digits) == 8:
        alpha = int(digits[:2], 16) / 255
        digits = digits[2:]
    r, g, b = (int(digits[i:i + 2], 16) / 255 for i in (0, 2, 4))
    return r, g, b, alpha


def over(fg, bg):
    r, g, b, a = parse_colour(fg)
    br, bgg, bb, _ = parse_colour(bg)
    return a * r + (1 - a) * br, a * g + (1 - a) * bgg, a * b + (1 - a) * bb


def luminance(rgb):
    def channel(v):
        return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = (channel(v) for v in rgb)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(fg, bg):
    """Contrast ratio of fg laid over the opaque bg."""
    a = luminance(over(fg, bg))
    b = luminance(parse_colour(bg)[:3])
    return (max(a, b) + 0.05) / (min(a, b) + 0.05)


def rgb8(text):
    r, g, b, _ = parse_colour(text)
    return round(r * 255), round(g * 255), round(b * 255)


# Springs.

def simulate_spring(spring, damping, distance=100.0, seconds=3.0):
    """Qt's SpringAnimation, step by step as qquickspringanimation.cpp moves it
    (16 ms steps): return the peak and the time until it stays within 1% of
    the distance."""
    x = v = 0.0
    peak = 0.0
    settle = 0.0
    for i in range(int(seconds / 0.016)):
        v = v + spring * (distance - x) - damping * v
        x += v * 0.016
        peak = max(peak, x)
        if abs(x - distance) > distance / 100:
            settle = (i + 1) * 0.016
    return peak, settle


def spring_overshoot(damping_ratio):
    """How far a real spring with this damping ratio swings past its target,
    as a fraction of the distance."""
    if damping_ratio >= 1:
        return 0.0
    return math.exp(-damping_ratio * math.pi / math.sqrt(1 - damping_ratio ** 2))


# PNG files as Qt writes them: 8 bits a channel, RGB or RGBA, not interlaced.

def read_png(path):
    data = Path(path).read_bytes()
    assert data[:8] == b"\x89PNG\r\n\x1a\n", f"{path} is not a PNG file"
    pos, idat, header = 8, b"", None
    while pos < len(data):
        length, kind = struct.unpack(">I4s", data[pos:pos + 8])
        body = data[pos + 8:pos + 8 + length]
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        pos += 12 + length
    width, height, depth, colour_type, _, _, interlace = header
    assert depth == 8 and colour_type in (2, 6) and not interlace, header
    channels = 4 if colour_type == 6 else 3
    raw = zlib.decompress(idat)
    stride = width * channels
    rows, previous = [], bytearray(stride)
    for y in range(height):
        start = y * (stride + 1)
        kind, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        for i in range(stride):
            left = line[i - channels] if i >= channels else 0
            up = previous[i]
            corner = previous[i - channels] if i >= channels else 0
            if kind == 1:
                line[i] = (line[i] + left) & 0xFF
            elif kind == 2:
                line[i] = (line[i] + up) & 0xFF
            elif kind == 3:
                line[i] = (line[i] + (left + up) // 2) & 0xFF
            elif kind == 4:
                p = left + up - corner
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - corner)
                pred = left if pa <= pb and pa <= pc else (up if pb <= pc else corner)
                line[i] = (line[i] + pred) & 0xFF
        rows.append([tuple(line[x * channels:x * channels + 3]) for x in range(width)])
        previous = line
    return width, height, rows


def close_to(px, colour, tolerance=6):
    return all(abs(a - b) <= tolerance for a, b in zip(px, colour))

// The tokens the Gallery shows, in the order it shows them. Every colour of
// Colors.qml is in one group: tests/test_theme.py checks that nothing is left
// out.
.pragma library

var colourGroups = [
    {
        title: "Backgrounds",
        kind: "surface",
        names: ["background", "secondaryBackground", "tertiaryBackground",
                "groupedBackground", "secondaryGroupedBackground", "tertiaryGroupedBackground"]
    },
    {
        title: "Labels",
        kind: "text",
        names: ["label", "secondaryLabel", "tertiaryLabel", "quaternaryLabel", "placeholder", "link"]
    },
    {
        title: "Fills",
        kind: "fill",
        names: ["fill", "secondaryFill", "tertiaryFill", "quaternaryFill"]
    },
    {
        title: "Separators",
        kind: "line",
        names: ["separator", "opaqueSeparator"]
    },
    {
        title: "Accent",
        kind: "accent",
        names: ["accent", "accentLabel"]
    },
    {
        title: "States",
        kind: "text",
        names: ["success", "warning", "danger", "info"]
    },
    {
        title: "Hues",
        kind: "fill",
        names: ["red", "orange", "yellow", "green", "mint", "teal", "cyan", "blue",
                "indigo", "purple", "pink", "brown", "gray"]
    },
    {
        title: "Overlays",
        kind: "overlay",
        names: ["highlight", "selection", "focusRing", "shadow", "scrim"]
    }
];

// WCAG 2 contrast ratio of a colour, laid over an opaque background.
function luminance(c) {
    function channel(v) {
        return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
    }
    return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
}

function over(fg, bg) {
    return {
        r: fg.a * fg.r + (1 - fg.a) * bg.r,
        g: fg.a * fg.g + (1 - fg.a) * bg.g,
        b: fg.a * fg.b + (1 - fg.a) * bg.b
    };
}

function contrast(fg, bg) {
    var a = luminance(over(fg, bg));
    var b = luminance(bg);
    return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
}

// "#aarrggbb" with the alpha only when the colour is translucent.
function hex(c) {
    function two(v) {
        var s = Math.round(v * 255).toString(16);
        return s.length < 2 ? "0" + s : s;
    }
    var rgb = two(c.r) + two(c.g) + two(c.b);
    return c.a < 1 ? "#" + two(c.a) + rgb : "#" + rgb;
}

// The Gallery's command line, after the qml tool's "--".
function parseOptions(argv) {
    var options = { scheme: "", accent: "", reduceMotion: false, contrast: false, textScale: 1, section: "", fps: false, bench: 0, shots: "", tokens: false };
    var start = argv.indexOf("--");
    var args = start >= 0 ? argv.slice(start + 1) : [];
    for (var i = 0; i < args.length; i++) {
        var arg = args[i];
        if (arg === "--scheme" && i + 1 < args.length)
            options.scheme = args[++i];
        else if (arg === "--accent" && i + 1 < args.length)
            options.accent = args[++i];
        else if (arg === "--reduce-motion")
            options.reduceMotion = true;
        else if (arg === "--contrast")
            options.contrast = true;
        else if (arg === "--text-scale" && i + 1 < args.length)
            options.textScale = Number(args[++i]) || 1;
        else if (arg === "--section" && i + 1 < args.length)
            options.section = args[++i];
        else if (arg === "--fps")
            options.fps = true;
        else if (arg === "--bench" && i + 1 < args.length)
            options.bench = Number(args[++i]) || 0;
        else if (arg === "--shots" && i + 1 < args.length)
            options.shots = args[++i];
        else if (arg === "--tokens")
            options.tokens = true;
        else
            console.warn("mfruit-gallery: unknown option " + arg);
    }
    return options;
}

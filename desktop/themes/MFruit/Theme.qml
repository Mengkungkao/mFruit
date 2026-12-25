// The mFruit OS design tokens. Import the module and read them from here:
//
//     import MFruit
//     Rectangle { color: Theme.color.background; radius: Theme.radius.card }
//     Label { textStyle: Theme.type.headline; text: "Wi-Fi" }
//
// Every colour comes in a light and a dark version; Theme.color holds the ones
// in use. The values and the reasons for them are in README.md.
pragma Singleton
import QtQuick

QtObject {
    id: theme

    // Light or dark. Qt.ColorScheme.Unknown, the default, follows the colour
    // scheme the system reports through Qt (Qt.styleHints.colorScheme), so
    // the session's dark mode reaches every app. An app can force
    // Qt.ColorScheme.Light or Qt.ColorScheme.Dark.
    property int colorScheme: Qt.ColorScheme.Unknown
    // qmllint disable missing-property
    readonly property bool dark: colorScheme === Qt.ColorScheme.Unknown
                                 ? Qt.styleHints.colorScheme === Qt.ColorScheme.Dark
                                 : colorScheme === Qt.ColorScheme.Dark
    // qmllint enable missing-property

    // The accent colour, by GNOME's name: one of accents. A name that is not
    // there gives the first choice, orange.
    property string accent: "orange"
    // The accents a person can choose, in the scheme in use.
    readonly property list<AccentColors> accents: dark ? darkAccents : lightAccents

    function accentOf(accents, name) {
        let fallback = null;
        for (let i = 0; i < accents.length; ++i) {
            if (accents[i].name === name)
                return accents[i];
            if (accents[i].name === "orange")
                fallback = accents[i];
        }
        return fallback;
    }

    // Reduce Motion. When true, nothing slides or bounces: the spring
    // presets land on their target in one frame and the movement durations
    // are 0. Fades keep their time, so a change still shows.
    property bool reduceMotion: false

    readonly property string fontFamily: "Inter"
    readonly property string displayFontFamily: "Inter Display"

    readonly property Colors color: dark ? darkColors : lightColors
    readonly property TypeScale type: TypeScale {
        textFamily: theme.fontFamily
        displayFamily: theme.displayFontFamily
    }
    readonly property Spacing space: Spacing {}
    readonly property Radii radius: Radii {}
    readonly property Materials material: dark ? darkMaterials : lightMaterials
    readonly property Motion motion: Motion {
        reduced: theme.reduceMotion
    }

    // One line each: mfruitos-desktop-theme's generate.py reads them too. In
    // light the accents are dark enough for text, so yellow is a dark gold.
    readonly property list<AccentColors> lightAccents: [
        AccentColors { name: "blue"; accent: "#1d68e6"; accentLabel: "#ffffff"; selection: "#472f74e8"; focusRing: "#b32f74e8" },
        AccentColors { name: "teal"; accent: "#117a8c"; accentLabel: "#ffffff"; selection: "#471597ad"; focusRing: "#b31597ad" },
        AccentColors { name: "green"; accent: "#1e7f34"; accentLabel: "#ffffff"; selection: "#4728a745"; focusRing: "#b328a745" },
        AccentColors { name: "yellow"; accent: "#8c6900"; accentLabel: "#ffffff"; selection: "#47f5b800"; focusRing: "#b3f5b800" },
        AccentColors { name: "orange"; accent: "#b94d00"; accentLabel: "#ffffff"; selection: "#47f08a24"; focusRing: "#b3f08a24" },
        AccentColors { name: "red"; accent: "#d8261b"; accentLabel: "#ffffff"; selection: "#47e5372c"; focusRing: "#b3e5372c" },
        AccentColors { name: "pink"; accent: "#d61a5a"; accentLabel: "#ffffff"; selection: "#47e84079"; focusRing: "#b3e84079" },
        AccentColors { name: "purple"; accent: "#9848d5"; accentLabel: "#ffffff"; selection: "#479b4dd6"; focusRing: "#b39b4dd6" },
        AccentColors { name: "slate"; accent: "#6a6f78"; accentLabel: "#ffffff"; selection: "#477b818c"; focusRing: "#b37b818c" }
    ]
    readonly property list<AccentColors> darkAccents: [
        AccentColors { name: "blue"; accent: "#4d93ff"; accentLabel: "#00102e"; selection: "#5c4d93ff"; focusRing: "#cc4d93ff" },
        AccentColors { name: "teal"; accent: "#42c3d9"; accentLabel: "#00181d"; selection: "#5c42c3d9"; focusRing: "#cc42c3d9" },
        AccentColors { name: "green"; accent: "#3ccf6a"; accentLabel: "#00190a"; selection: "#5c3ccf6a"; focusRing: "#cc3ccf6a" },
        AccentColors { name: "yellow"; accent: "#ffcf33"; accentLabel: "#1c1500"; selection: "#5cffcf33"; focusRing: "#ccffcf33" },
        AccentColors { name: "orange"; accent: "#ff9a3c"; accentLabel: "#1a0e00"; selection: "#5cff9a3c"; focusRing: "#ccff9a3c" },
        AccentColors { name: "red"; accent: "#ff554a"; accentLabel: "#210300"; selection: "#5cff554a"; focusRing: "#ccff554a" },
        AccentColors { name: "pink"; accent: "#ff5f92"; accentLabel: "#24000d"; selection: "#5cff5f92"; focusRing: "#ccff5f92" },
        AccentColors { name: "purple"; accent: "#c07cff"; accentLabel: "#170028"; selection: "#5cc07cff"; focusRing: "#ccc07cff" },
        AccentColors { name: "slate"; accent: "#a4a9b3"; accentLabel: "#0f1114"; selection: "#5ca4a9b3"; focusRing: "#cca4a9b3" }
    ]
    readonly property AccentColors lightAccent: accentOf(lightAccents, accent)
    readonly property AccentColors darkAccent: accentOf(darkAccents, accent)

    readonly property Colors lightColors: Colors {
        dark: false

        background: "#ffffff"
        secondaryBackground: "#f5f4f2"
        tertiaryBackground: "#ffffff"
        groupedBackground: "#f5f4f2"
        secondaryGroupedBackground: "#ffffff"
        tertiaryGroupedBackground: "#f5f4f2"

        label: "#141312"
        secondaryLabel: "#c23c3a36"
        tertiaryLabel: "#943c3a36"
        quaternaryLabel: "#4d3c3a36"
        placeholder: "#943c3a36"
        link: theme.lightAccent.accent

        fill: "#33787570"
        secondaryFill: "#29787570"
        tertiaryFill: "#1f787570"
        quaternaryFill: "#14787570"

        separator: "#4a3c3a36"
        opaqueSeparator: "#cac8c4"

        accent: theme.lightAccent.accent
        accentLabel: theme.lightAccent.accentLabel

        success: "#1a7f37"
        warning: "#9a6100"
        danger: "#d1281c"
        info: "#1567e7"

        red: "#e5372c"
        orange: "#f08a24"
        yellow: "#f5b800"
        green: "#28a745"
        mint: "#00b3a1"
        teal: "#1597ad"
        cyan: "#2aa6e0"
        blue: "#2f74e8"
        indigo: "#5b51e0"
        purple: "#9b4dd6"
        pink: "#e84079"
        brown: "#9b7350"
        gray: "#8a8782"

        highlight: "#14000000"
        selection: theme.lightAccent.selection
        focusRing: theme.lightAccent.focusRing
        shadow: "#33000000"
        scrim: "#66000000"
    }

    readonly property Colors darkColors: Colors {
        dark: true

        background: "#000000"
        secondaryBackground: "#1c1b19"
        tertiaryBackground: "#2c2a27"
        groupedBackground: "#000000"
        secondaryGroupedBackground: "#1c1b19"
        tertiaryGroupedBackground: "#2c2a27"

        label: "#ffffff"
        secondaryLabel: "#99ebe8e3"
        tertiaryLabel: "#66ebe8e3"
        quaternaryLabel: "#38ebe8e3"
        placeholder: "#66ebe8e3"
        link: theme.darkAccent.accent

        fill: "#5c7a7670"
        secondaryFill: "#527a7670"
        tertiaryFill: "#3d7a7670"
        quaternaryFill: "#2e7a7670"

        separator: "#99545250"
        opaqueSeparator: "#3a3936"

        accent: theme.darkAccent.accent
        accentLabel: theme.darkAccent.accentLabel

        success: "#3ccf6a"
        warning: "#f5c443"
        danger: "#ff6157"
        info: "#5aa2ff"

        red: "#ff554a"
        orange: "#ff9a3c"
        yellow: "#ffcf33"
        green: "#3ccf6a"
        mint: "#3fe0cd"
        teal: "#42c3d9"
        cyan: "#5cc6f5"
        blue: "#4d93ff"
        indigo: "#7f76ff"
        purple: "#c07cff"
        pink: "#ff5f92"
        brown: "#b8926f"
        gray: "#8e8b86"

        highlight: "#1affffff"
        selection: theme.darkAccent.selection
        focusRing: theme.darkAccent.focusRing
        shadow: "#80000000"
        scrim: "#8c000000"
    }

    // The three materials: a translucent tint over the wallpaper, blurred
    // once and cached (see BlurredBackdrop), never blurred live.
    readonly property Materials lightMaterials: Materials {
        thin: MaterialStyle {
            name: "thin"
            tint: "#59ffffff"
            fallback: "#e6f5f4f2"
            border: "#80ffffff"
        }
        regular: MaterialStyle {
            name: "regular"
            tint: "#99f7f6f4"
            fallback: "#f2f5f4f2"
            border: "#99ffffff"
        }
        thick: MaterialStyle {
            name: "thick"
            tint: "#ccf5f4f2"
            fallback: "#faf5f4f2"
            border: "#b3ffffff"
        }
    }

    readonly property Materials darkMaterials: Materials {
        thin: MaterialStyle {
            name: "thin"
            tint: "#4d1c1b19"
            fallback: "#e61c1b19"
            border: "#1fffffff"
        }
        regular: MaterialStyle {
            name: "regular"
            tint: "#8c1c1b19"
            fallback: "#f21c1b19"
            border: "#1affffff"
        }
        thick: MaterialStyle {
            name: "thick"
            tint: "#c71c1b19"
            fallback: "#fa1c1b19"
            border: "#14ffffff"
        }
    }
}

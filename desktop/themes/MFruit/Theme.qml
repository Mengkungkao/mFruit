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
        link: "#b94d00"

        fill: "#33787570"
        secondaryFill: "#29787570"
        tertiaryFill: "#1f787570"
        quaternaryFill: "#14787570"

        separator: "#4a3c3a36"
        opaqueSeparator: "#cac8c4"

        accent: "#b94d00"
        accentLabel: "#ffffff"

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
        selection: "#47f08a24"
        focusRing: "#b3f08a24"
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
        link: "#ff9a3c"

        fill: "#5c7a7670"
        secondaryFill: "#527a7670"
        tertiaryFill: "#3d7a7670"
        quaternaryFill: "#2e7a7670"

        separator: "#99545250"
        opaqueSeparator: "#3a3936"

        accent: "#ff9a3c"
        accentLabel: "#1a0e00"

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
        selection: "#5cff9a3c"
        focusRing: "#ccff9a3c"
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

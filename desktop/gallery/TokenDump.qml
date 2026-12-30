// --tokens: every token value as JSON, for tests/test_theme.py.
import QtQuick
import MFruit
import "tokens.js" as Tokens

QtObject {
    function colours(palette) {
        const out = {};
        for (const group of Tokens.colourGroups)
            for (const name of group.names)
                out[name] = Tokens.hex(palette[name]);
        return out;
    }

    function accents(all) {
        const out = {};
        for (let i = 0; i < all.length; ++i) {
            const a = all[i];
            out[a.name] = { accent: Tokens.hex(a.accent), accentLabel: Tokens.hex(a.accentLabel), link: Tokens.hex(a.accent),
                            selection: Tokens.hex(a.selection), focusRing: Tokens.hex(a.focusRing) };
        }
        return out;
    }

    function materials(set) {
        const out = {};
        for (const m of set.all)
            out[m.name] = { tint: Tokens.hex(m.tint), fallback: Tokens.hex(m.fallback), border: Tokens.hex(m.border) };
        return out;
    }

    function dump() {
        const type = {};
        for (const s of Theme.type.all)
            type[s.name] = {
                family: s.family, pixelSize: s.pixelSize, lineHeight: s.lineHeight,
                weight: s.weight, emphasizedWeight: s.emphasizedWeight, letterSpacing: s.letterSpacing
            };
        const space = {};
        for (const s of Theme.space.steps)
            space[s.name] = s.value;
        const radius = {};
        for (const r of Theme.radius.steps)
            radius[r.name] = r.value;
        const springs = {};
        for (const p of Theme.motion.springs)
            springs[p.name] = {
                response: p.response, dampingRatio: p.dampingRatio,
                spring: p.spring, naturalSpring: p.naturalSpring, damping: p.damping,
                naturalDamping: p.naturalDamping, overshoot: p.overshoot
            };
        return {
            colors: {
                light: colours(Theme.lightColors), dark: colours(Theme.darkColors),
                lightContrast: colours(Theme.lightContrastColors), darkContrast: colours(Theme.darkContrastColors)
            },
            inUse: colours(Theme.color),
            accent: Theme.accent,
            accents: {
                light: accents(Theme.lightAccents), dark: accents(Theme.darkAccents),
                lightContrast: accents(Theme.lightContrastAccents), darkContrast: accents(Theme.darkContrastAccents)
            },
            fontFamily: Theme.fontFamily,
            displayFontFamily: Theme.displayFontFamily,
            type: type,
            space: space,
            spaceNamed: { unit: Theme.space.unit, margin: Theme.space.margin, touchTarget: Theme.space.touchTarget },
            radius: radius,
            radiusNamed: {
                control: Theme.radius.control, card: Theme.radius.card,
                panel: Theme.radius.panel, sheet: Theme.radius.sheet, iconRatio: Theme.radius.iconRatio
            },
            materials: {
                light: materials(Theme.lightMaterials), dark: materials(Theme.darkMaterials),
                lightContrast: materials(Theme.lightContrastMaterials),
                darkContrast: materials(Theme.darkContrastMaterials),
                blurRadius: Theme.material.blurRadius, saturation: Theme.material.saturation
            },
            motion: {
                reduced: Theme.reduceMotion,
                springs: springs,
                fast: Theme.motion.fast, medium: Theme.motion.medium, slow: Theme.motion.slow,
                fade: Theme.motion.fade, easeOut: Theme.motion.easeOut, easeInOut: Theme.motion.easeInOut
            }
        };
    }
}

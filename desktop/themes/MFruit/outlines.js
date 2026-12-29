// The outline of a Squircle, worked out once for each size: a list has many
// icons of one size, and each asks several times while it is being made.
.pragma library

// Enough for every size on the screen; one that changes size leaves many.
const most = 64;
const known = new Map();

function squircle(w, h, r) {
    const key = w + " " + h + " " + r;
    let points = known.get(key);
    if (points === undefined) {
        if (known.size >= most)
            known.clear();
        points = outline(w, h, r);
        known.set(key, points);
    }
    return points;
}

// 13 points on each corner and straight lines between.
function outline(w, h, r) {
    const steps = 12;
    const e = Math.min(1.5287 * r, w / 2, h / 2);
    if (!(e > 0))
        return [Qt.point(0, 0), Qt.point(w, 0), Qt.point(w, h), Qt.point(0, h), Qt.point(0, 0)];
    const corner = Math.min(r, e / 1.5287);
    // The superellipse exponent that puts the corner's 45-degree point
    // where a circular corner of this radius has it:
    // e (1 - 2^(-1/n)) = corner (1 - 1/sqrt(2)).
    const n = Math.LN2 / -Math.log(1 - corner * (1 - Math.SQRT1_2) / e);
    const c = [];
    const s = [];
    for (let k = 0; k <= steps; k++) {
        const t = k / steps * Math.PI / 2;
        c.push(Math.pow(Math.cos(t), 2 / n));
        s.push(Math.pow(Math.sin(t), 2 / n));
    }
    const p = [];
    for (let k = 0; k <= steps; k++)
        p.push(Qt.point(e - e * c[k], e - e * s[k]));
    for (let k = 0; k <= steps; k++)
        p.push(Qt.point(w - e + e * s[k], e - e * c[k]));
    for (let k = 0; k <= steps; k++)
        p.push(Qt.point(w - e + e * c[k], h - e + e * s[k]));
    for (let k = 0; k <= steps; k++)
        p.push(Qt.point(e - e * s[k], h - e + e * c[k]));
    p.push(p[0]);
    return p;
}

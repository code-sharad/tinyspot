.pragma library

// URL builders for the native IconImageProvider. Icon paths and QPainter
// rendering live in src/icon_provider.cpp so every icon is rasterized with
// antialiasing at the exact device pixel size requested by Qt Quick, instead
// of relying on the software scene graph's aliased Shape/Rectangle painting.

function channelHex(value) {
    const n = Math.round(Math.max(0, Math.min(1, Number(value))) * 255)
    const s = n.toString(16)
    return n < 16 ? "0" + s : s
}

// QColor-style ARGB token ("aarrggbb") consumed by parseColorToken().
function colorToken(color) {
    return channelHex(color.a) + channelHex(color.r) + channelHex(color.g) + channelHex(color.b)
}

function iconSource(name, color, size, strokeWidth) {
    const safeName = name && String(name).length > 0 ? String(name) : "gear"
    return "image://tinyspot-icon/icon/" + safeName
            + "/" + Number(size).toFixed(2)
            + "/" + colorToken(color)
            + "/" + Number(strokeWidth).toFixed(2)
}

function tileSource(iconName, tintTop, tintBottom, diameter, cornerRatio,
                    borderColor, borderWidth, iconRatio, iconColor, strokeWidth) {
    const safeIcon = iconName && String(iconName).length > 0 ? String(iconName) : "-"
    return "image://tinyspot-icon/tile/" + safeIcon
            + "/" + colorToken(tintTop)
            + "/" + colorToken(tintBottom)
            + "/" + Number(diameter).toFixed(2)
            + "/" + Number(cornerRatio).toFixed(4)
            + "/" + colorToken(borderColor)
            + "/" + Number(borderWidth).toFixed(2)
            + "/" + Number(iconRatio).toFixed(4)
            + "/" + colorToken(iconColor)
            + "/" + Number(strokeWidth).toFixed(2)
}

// Superellipse-like corner path: Apple's continuous corners feel fuller and
// softer at the tangent than a circular radius. Sampled at 12 points per corner.
function smoothRectPath(w, h, radius, inset) {
    inset = inset || 0;
    const x0 = inset;
    const y0 = inset;
    const x1 = w - inset;
    const y1 = h - inset;
    const r = Math.min(radius || 0, (x1 - x0) / 2, (y1 - y0) / 2);
    if (!(r > 0.5))
        return "M" + x0 + " " + y0 + "H" + x1 + "V" + y1 + "H" + x0 + "Z";
    const n = 5;
    const steps = 12;
    const p = function(x, y) { return x.toFixed(2) + " " + y.toFixed(2); };
    const corner = function(cx, cy, sx, sy, reverse) {
        let out = "";
        for (let k = 0; k <= steps; ++k) {
            const i = reverse ? steps - k : k;
            const t = (i / steps) * Math.PI / 2;
            const s = Math.pow(Math.sin(t), 2 / n) * r;
            const c = Math.pow(Math.cos(t), 2 / n) * r;
            out += " L" + p(cx + sx * s, cy - sy * c);
        }
        return out;
    };
    let d = "M" + p(x0 + r, y0);
    d += " L" + p(x1 - r, y0);
    d += corner(x1 - r, y0 + r, 1, 1, false);
    d += " L" + p(x1, y1 - r);
    d += corner(x1 - r, y1 - r, 1, -1, true);
    d += " L" + p(x0 + r, y1);
    d += corner(x0 + r, y1 - r, -1, -1, false);
    d += " L" + p(x0, y0 + r);
    d += corner(x0 + r, y0 + r, -1, 1, true);
    return d + " Z";
}

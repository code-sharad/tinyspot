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

function dimensionalSource(iconName, size) {
    const safeName = iconName && String(iconName).length > 0 ? String(iconName) : "gear"
    return "image://tinyspot-icon/mini/" + safeName + "/" + Number(size).toFixed(2)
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

function pillSource(color, width, height) {
    return "image://tinyspot-icon/pill/" + colorToken(color)
            + "/" + Number(width).toFixed(2)
            + "/" + Number(height).toFixed(2)
}

function tooltipSource(fill, border, bodyW, bodyH, radius, arrowX, arrowDir, pad) {
    return "image://tinyspot-icon/tooltip/" + colorToken(fill)
            + "/" + colorToken(border)
            + "/" + Number(bodyW).toFixed(2)
            + "/" + Number(bodyH).toFixed(2)
            + "/" + Number(radius).toFixed(2)
            + "/" + Number(arrowX).toFixed(2)
            + "/" + (arrowDir === "up" ? "up" : "down")
            + "/" + Number(pad).toFixed(2)
}

function smoothPoint(x, y) {
    return x.toFixed(2) + " " + y.toFixed(2)
}

// Superellipse-like corner (n = 5, 12 segments): Apple's continuous corners
// feel fuller and softer at the tangent than a circular radius.
function smoothCorner(cx, cy, sx, sy, reverse, r) {
    const n = 5
    const steps = 12
    let out = ""
    for (let k = 0; k <= steps; ++k) {
        const i = reverse ? steps - k : k
        const t = (i / steps) * Math.PI / 2
        const s = Math.pow(Math.sin(t), 2 / n) * r
        const c = Math.pow(Math.cos(t), 2 / n) * r
        out += " L" + smoothPoint(cx + sx * s, cy - sy * c)
    }
    return out
}

function smoothRectPath(w, h, radius, inset) {
    inset = inset || 0;
    const x0 = inset;
    const y0 = inset;
    const x1 = w - inset;
    const y1 = h - inset;
    const r = Math.min(radius || 0, (x1 - x0) / 2, (y1 - y0) / 2);
    if (!(r > 0.5))
        return "M" + x0 + " " + y0 + "H" + x1 + "V" + y1 + "H" + x0 + "Z";
    let d = "M" + smoothPoint(x0 + r, y0);
    d += " L" + smoothPoint(x1 - r, y0);
    d += smoothCorner(x1 - r, y0 + r, 1, 1, false, r);
    d += " L" + smoothPoint(x1, y1 - r);
    d += smoothCorner(x1 - r, y1 - r, 1, -1, true, r);
    d += " L" + smoothPoint(x0 + r, y1);
    d += smoothCorner(x0 + r, y1 - r, -1, -1, false, r);
    d += " L" + smoothPoint(x0, y0 + r);
    d += smoothCorner(x0 + r, y0 + r, -1, 1, true, r);
    return d + " Z";
}

// Sidebar silhouette: superellipse outer-left corners, square inner-right edge.
// Uses the same sampling as smoothRectPath so Settings sidebar and window
// surfaces line up exactly at the left corners in every surface mode.
function smoothLeftRectPath(w, h, radius) {
    const r = Math.min(radius || 0, w, h / 2);
    if (!(r > 0.5))
        return "M0 0H" + w + "V" + h + "H0Z";
    let d = "M" + smoothPoint(r, 0);
    d += " L" + smoothPoint(w, 0);
    d += " L" + smoothPoint(w, h);
    d += " L" + smoothPoint(r, h);
    d += smoothCorner(r, h - r, -1, -1, false, r);
    d += " L" + smoothPoint(0, r);
    d += smoothCorner(r, r, -1, 1, true, r);
    return d + " Z";
}

// Bottom band clipped from the same superellipse silhouette as smoothRectPath.
// The footer strip uses this instead of a circular Rectangle radius so its
// bottom corners line up exactly with the panel fill and rim.
function smoothBottomPath(w, h, radius, inset) {
    inset = inset || 0;
    const x0 = inset;
    const x1 = w - inset;
    const y1 = h - inset;
    const r = Math.min(radius || 0, (x1 - x0) / 2, y1);
    if (!(r > 0.5))
        return "M" + x0 + " 0H" + x1 + "V" + y1 + "H" + x0 + "Z";
    let d = "M" + smoothPoint(x0, 0);
    d += " L" + smoothPoint(x1, 0);
    d += " L" + smoothPoint(x1, y1 - r);
    d += smoothCorner(x1 - r, y1 - r, 1, -1, true, r);
    d += " L" + smoothPoint(x0 + r, y1);
    d += smoothCorner(x0 + r, y1 - r, -1, -1, false, r);
    return d + " L" + smoothPoint(x0, 0) + " Z";
}

// Top band clipped from the same superellipse silhouette as smoothRectPath.
// Used by the Actions mode-swap header so its top corners align with the panel.
function smoothTopPath(w, h, radius, inset) {
    inset = inset || 0;
    const x0 = inset;
    const x1 = w - inset;
    const y0 = inset;
    const r = Math.min(radius || 0, (x1 - x0) / 2, h - y0);
    if (!(r > 0.5))
        return "M" + x0 + " " + h + "V" + y0 + "H" + x1 + "V" + h + "Z";
    let d = "M" + smoothPoint(x0, h);
    d += " L" + smoothPoint(x0, y0 + r);
    d += smoothCorner(x0 + r, y0 + r, -1, 1, true, r);
    d += " L" + smoothPoint(x1 - r, y0);
    d += smoothCorner(x1 - r, y0 + r, 1, 1, false, r);
    d += " L" + smoothPoint(x1, h);
    return d + " Z";
}

// Open stroke path covering the bottom edge and rounded bottom corners only,
// for attached drop sheets that share their top edge with the header bar.
function smoothBottomStrokePath(w, h, radius, inset) {
    inset = inset || 0;
    const x0 = inset;
    const x1 = w - inset;
    const y1 = h - inset;
    const r = Math.min(radius || 0, (x1 - x0) / 2, y1);
    if (!(r > 0.5))
        return "M" + x0 + " 0V" + y1 + "H" + x1 + "V0";
    let d = "M" + smoothPoint(x1, 0);
    d += " L" + smoothPoint(x1, y1 - r);
    d += smoothCorner(x1 - r, y1 - r, 1, -1, true, r);
    d += " L" + smoothPoint(x0 + r, y1);
    d += smoothCorner(x0 + r, y1 - r, -1, -1, false, r);
    d += " L" + smoothPoint(x0, 0);
    return d;
}

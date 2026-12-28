.pragma library

// Monochrome 24x24 stroke icons, tuned to SF Symbols' medium weight and round joins.
var paths = {
    "search": "M18 11a7 7 0 1 1-14 0 7 7 0 0 1 14 0ZM16.1 16.1 21 21",
    "chevron-left": "M15 5 8 12l7 7",
    "chevron-right": "M9 5l7 7-7 7",
    "chevron-down": "M5 9l7 7 7-7",
    "arrow-right": "M4 12h15M13 6l6 6-6 6",
    "branch": "M9 5a2 2 0 1 1-4 0 2 2 0 0 1 4 0ZM9 19a2 2 0 1 1-4 0 2 2 0 0 1 4 0ZM20 6a2 2 0 1 1-4 0 2 2 0 0 1 4 0ZM7 7v10M7 13c0-4 11-2 11-7",
    "window": "M5.5 4h13A2.5 2.5 0 0 1 21 6.5v11a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 17.5v-11A2.5 2.5 0 0 1 5.5 4ZM3 9h18",
    "terminal": "M5.5 4h13A2.5 2.5 0 0 1 21 6.5v11a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 17.5v-11A2.5 2.5 0 0 1 5.5 4ZM7.5 9.5 10.5 12l-3 2.5M13 15h4",
    "apps": "M5 4h5a1 1 0 0 1 1 1v5H4V5a1 1 0 0 1 1-1zM14 4h5a1 1 0 0 1 1 1v5h-7V5a1 1 0 0 1 1-1zM4 14h7v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1v-5zM14 14h7v5a1 1 0 0 1-1 1h-5a1 1 0 0 1-1-1v-5z",
    "grid": "M4 5h6v6H4zM14 5h6v6h-6zM4 13h6v6H4zM14 13h6v6h-6z",
    "moon": "M20.5 14.5A8.5 8.5 0 0 1 9.5 3.5a8.5 8.5 0 1 0 11 11Z",
    "palette": "M12 3a9 9 0 1 0 0 18c1.2 0 2-.8 2-1.8 0-.6-.2-1-.5-1.4-.3-.4-.5-.8-.5-1.3 0-1 .8-1.8 1.8-1.8H17a4 4 0 0 0 4-4c0-4.4-4-8-9-8Z",
    "gear": "M12.22 2h-.44a2 2 0 0 0-2 2v.18a2 2 0 0 1-1 1.73l-.43.25a2 2 0 0 1-2 0l-.15-.08a2 2 0 0 0-2.73.73l-.22.38a2 2 0 0 0 .73 2.73l.15.1a2 2 0 0 1 1 1.72v.51a2 2 0 0 1-1 1.74l-.15.09a2 2 0 0 0-.73 2.73l.22.38a2 2 0 0 0 2.73.73l.15-.08a2 2 0 0 1 2 0l.43.25a2 2 0 0 1 1 1.73V20a2 2 0 0 0 2 2h.44a2 2 0 0 0 2-2v-.18a2 2 0 0 1 1-1.73l.43-.25a2 2 0 0 1 2 0l.15.08a2 2 0 0 0 2.73-.73l.22-.39a2 2 0 0 0-.73-2.73l-.15-.07a2 2 0 0 1-1-1.74v-.5a2 2 0 0 1 1-1.74l.15-.09a2 2 0 0 0 .73-2.73l-.22-.38a2 2 0 0 0-2.73-.73l-.15.08a2 2 0 0 1-2 0l-.43-.25a2 2 0 0 1-1-1.73V4a2 2 0 0 0-2-2zM15 12a3 3 0 1 1-6 0 3 3 0 0 1 6 0Z",
    "sliders": "M21 6h-7M10 6H3M21 12h-9M8 12H3M21 18h-5M12 18H3M14 4v4M8 10v4M16 16v4",
    "calculator": "M7 3h10a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2ZM8 7h8v3H8zM8 14h.01M12 14h.01M16 14h.01M8 17.5h.01M12 17.5h.01M16 17.5h.01",
    "clipboard": "M9 4H7a2 2 0 0 0-2 2v13a2 2 0 0 0 2 2h10a2 2 0 0 0 2-2V6a2 2 0 0 0-2-2h-2M9 3h6a1 1 0 0 1 1 1v2H8V4a1 1 0 0 1 1-1zM9 11h6M9 15h6",
    "face": "M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0ZM8.5 9.5h.01M15.5 9.5h.01M8 14c1 1.5 2.3 2.2 4 2.2s3-.7 4-2.2",
    "folder": "M3 6a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v10a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6z",
    "copy": "M8 8h12a2 2 0 0 1 2 2v11a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2V10a2 2 0 0 1 2-2zM4 16a2 2 0 0 1-2-2V4a2 2 0 0 1 2-2h10a2 2 0 0 1 2 2",
    "plus": "M12 5v14M5 12h14",
    "incognito": "M3 12h18M5.5 12l1.5 5.5a2 2 0 0 0 3.8 0L12 12l1.2 5.5a2 2 0 0 0 3.8 0L18.5 12M9 8.5 10 5h4l1 3.5",
    "link": "M10 13a5 5 0 0 0 7.54.54l3-3a5 5 0 0 0-7.07-7.07l-1.72 1.71M14 11a5 5 0 0 0-7.54-.54l-3 3a5 5 0 0 0 7.07 7.07l1.71-1.71",
    "unlink": "M9 15l-1.5 1.5a4 4 0 0 1-5.7-5.7L3.3 9.3M15 9l1.5-1.5a4 4 0 0 1 5.7 5.7L20.7 14.7M8 2v3M2 8h3M16 19v3M19 16h3",
    "refresh": "M21 12a9 9 0 0 0-9-9 9.75 9.75 0 0 0-6.74 2.74L3 8M3 3v5h5M3 12a9 9 0 0 0 9 9 9.75 9.75 0 0 0 6.74-2.74L21 16M16 16h5v5",
    "restore": "M3 12a9 9 0 1 0 3-6.7L3 8M3 3v5h5",
    "pulse": "M22 12h-4l-3 8L9 4l-3 8H2",
    "play": "M7 4.5v15a1 1 0 0 0 1.5.9l12-7.5a1 1 0 0 0 0-1.8l-12-7.5A1 1 0 0 0 7 4.5z",
    "trash": "M3 6h18M8 6V4a1 1 0 0 1 1-1h6a1 1 0 0 1 1 1v2M19 6l-1 14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2L5 6M10 11v6M14 11v6",
    "open-external": "M15 3h6v6M10 14 21 3M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6",
    "check": "M5 12.5l4.5 4.5L20 6.5",
    "warning": "M10.3 3.9 1.8 18a2 2 0 0 0 1.7 3h17a2 2 0 0 0 1.7-3L13.7 3.9a2 2 0 0 0-3.4 0zM12 9v4M12 17h.01",
    "file": "M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7ZM14 2v5h5M8 13h8M8 17h8M8 9h2",
    "preview": "M4 4h16a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2zM15 4v16",
    "image": "M5 3h14a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2zM3 16l5-5 4 4 3-3 6 6M9 8.5h.01",
    "bookmark": "M6 3h12a1 1 0 0 1 1 1v17l-7-4-7 4V4a1 1 0 0 1 1-1z",
    "keyboard": "M4 6h16a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H4a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2ZM6 10h.01M9 10h.01M12 10h.01M15 10h.01M18 10h.01M8 14h8",
    "clock": "M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0ZM12 7v5l3 2",
    "hand": "M8 13V5a1.5 1.5 0 0 1 3 0v6M11 11V4a1.5 1.5 0 0 1 3 0v7M14 11V5.5a1.5 1.5 0 0 1 3 0V14c0 4-2.5 6.5-6 6.5-2.5 0-4-1-5.5-3.5L4 14.5a1.5 1.5 0 0 1 2.5-1.5L8 15",
    "leaf": "M20 4c-9 0-16 4-16 11 0 3 2 5 5 5 7 0 11-7 11-16zM5 20c3-5 7-8 12-10",
    "cup": "M4 8h13v7a5 5 0 0 1-5 5H9a5 5 0 0 1-5-5V8zM17 9h1.5a3 3 0 0 1 0 6H17M7 3v2M11 3v2",
    "plane": "M2 16l9-4V5a1.5 1.5 0 0 1 3 0v7l8 4v2l-8-2v4l2 1.5V23l-3.5-1-3.5 1v-1.5l2-1.5v-4l-9 2z",
    "laptop": "M4 5h16a1 1 0 0 1 1 1v10H3V6a1 1 0 0 1 1-1zM2 18h20l-1.5 2H3.5z",
    "heart": "M20.8 5.6a5 5 0 0 0-7.1 0L12 7.3l-1.7-1.7a5 5 0 0 0-7.1 7.1L12 21l8.8-8.3a5 5 0 0 0 0-7.1z",
    "shapes": "M8 3l4.5 8h-9L8 3zM15 13a4 4 0 1 1 0 8 4 4 0 0 1 0-8zM4 14h7v7H4z",
    "globe": "M21 12a9 9 0 1 1-18 0 9 9 0 0 1 18 0ZM3 12h18M12 3c2.5 2.5 3.7 5.5 3.7 9s-1.2 6.5-3.7 9c-2.5-2.5-3.7-5.5-3.7-9S9.5 5.5 12 3z"
};

var filledNames = { "play": true };

function pathFor(name) {
    if (Object.prototype.hasOwnProperty.call(paths, name))
        return paths[name];
    return paths["gear"];
}

function isFilled(name) {
    return filledNames[name] === true;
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

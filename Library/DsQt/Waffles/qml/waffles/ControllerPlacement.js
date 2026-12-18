.pragma library

function resolve(value, fallback) {
    const positions = ["top", "bottom", "left", "right",
        "top-left", "top-right", "bottom-left", "bottom-right"];
    return positions.indexOf(value) >= 0 ? value : fallback;
}

function resolveCenterBias(value, fallback = 0) {
    const bias = typeof value === "number" && isFinite(value) ? value
        : typeof fallback === "number" && isFinite(fallback) ? fallback : 0;
    return Math.max(0, Math.min(1, bias));
}

function position(parentWidth, parentHeight, width, height, placement, margin, centerBias = 0) {
    const parts = resolve(placement, "bottom").split("-");
    const maxX = Math.max(0, parentWidth - width);
    const maxY = Math.max(0, parentHeight - height);
    const insetX = Math.min(margin, maxX / 2);
    const insetY = Math.min(margin, maxY / 2);
    const x = parts.indexOf("left") >= 0 ? insetX
        : parts.indexOf("right") >= 0 ? maxX - insetX : maxX / 2;
    const y = parts.indexOf("top") >= 0 ? insetY
        : parts.indexOf("bottom") >= 0 ? maxY - insetY : maxY / 2;
    const bias = resolveCenterBias(centerBias);
    return {
        x: Math.round(x + (maxX / 2 - x) * bias),
        y: Math.round(y + (maxY / 2 - y) * bias)
    };
}

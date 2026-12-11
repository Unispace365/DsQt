import QtQuick
import Dsqt.Waffles

// Authored dimensions enter here; only the final result is rounded.
QtObject {
    id: sizing

    property DsSizing baseSizing: null
    property real uiScale: baseSizing ? 1 : DsTheme.uiScale
    property real fontScale: baseSizing ? 1 : DsTheme.fontScale
    property real fontSizeOffset: baseSizing ? 0 : DsTheme.fontSizeOffset
    property real canvasScale: 1
    property bool compensateCanvasScale: false
    property var metrics: ({})
    // Session-only inspection overrides. Clearing this restores the authored bindings.
    property var debugOverrides: ({})
    readonly property real resolvedUiScale: debugOverrides.uiScale ?? uiScale
    readonly property real resolvedFontScale: debugOverrides.fontScale ?? fontScale
    readonly property real resolvedFontSizeOffset: debugOverrides.fontSizeOffset ?? fontSizeOffset
    readonly property bool resolvedCompensation: debugOverrides.compensateCanvasScale ?? compensateCanvasScale

    readonly property real effectiveUiScale: (baseSizing ? baseSizing.effectiveUiScale : 1)
        * positive(resolvedUiScale) / (resolvedCompensation ? positive(canvasScale) : 1)
    readonly property real effectiveFontScale: (baseSizing ? baseSizing.effectiveFontScale : 1)
        * positive(resolvedFontScale)
    readonly property real effectiveFontSizeOffset: (baseSizing ? baseSizing.effectiveFontSizeOffset : 0)
        + (isFinite(resolvedFontSizeOffset) ? resolvedFontSizeOffset : 0)

    function positive(value) {
        return isFinite(value) && value > 0 ? value : 1;
    }

    function dp(size) {
        return Math.round(size * sizing.effectiveUiScale);
    }

    function metricValue(name, fallback) {
        const preview = sizing.debugOverrides.metrics?.[name];
        if (typeof preview === "number" && isFinite(preview) && preview >= 0)
            return preview;
        const value = sizing.metrics ? sizing.metrics[name] : undefined;
        if (typeof value === "number" && isFinite(value) && value >= 0)
            return value;
        return sizing.baseSizing ? sizing.baseSizing.metricValue(name, fallback) : fallback;
    }

    function metric(name, fallback) { return sizing.dp(sizing.metricValue(name, fallback)); }
    function fontMetric(name, fallback) { return sizing.fontSize(sizing.metricValue(name, fallback)); }

    function fontSize(size) {
        return sizing.fontSizeAtScale(size, sizing.effectiveUiScale);
    }

    // Use when a layout has already resolved its geometry, such as the virtual keyboard.
    function fontSizeAtScale(size, scale) {
        return Math.max(1, Math.round(Math.max(1, size * sizing.effectiveFontScale
            + sizing.effectiveFontSizeOffset) * scale));
    }

    // Authored slide text already has a layout size. Only the signed font adjustment applies.
    function offsetFontSize(size) {
        return Math.max(1, size + sizing.effectiveFontSizeOffset);
    }
}

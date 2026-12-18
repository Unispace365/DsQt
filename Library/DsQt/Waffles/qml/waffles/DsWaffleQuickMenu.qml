pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

DsQuickMenuHost {
    id: root
    required property DsWaffleStage stage
    property alias actionIds: actions.actionIds
    property alias actionOverrides: actions.overrides
    property alias ambientAvailable: actions.ambientAvailable
    readonly property DsQuickMenuActions actionController: actions
    property DsSettingsProxy _sizingSettings: DsSettingsProxy {
        target: "app_settings"; prefix: "waffles.quickMenu"
    }
    property real uiScale: _sizingSettings.getFloat("uiScale", 1)
    property real textScale: _sizingSettings.getFloat("textScale", 1)
    property real fontSizeOffset: _sizingSettings.getFloat("fontSizeOffset", 0)
    property var metrics: _sizingSettings.getObj("metrics", ({}))
    readonly property DsSizing sizing: DsSizing {
        baseSizing: root.stage.sizing
        uiScale: root.uiScale
        fontScale: root.textScale
        fontSizeOffset: root.fontSizeOffset
        metrics: root.metrics
    }
    // These public dimensions remain resolved menu-canvas units for compatibility.
    property real closeButtonSize: sizing.metric("quickMenuCloseButtonSize", 72)
    property real closeIconSize: sizing.metric("quickMenuCloseIconSize", 40)
    property real closePressedIconSize: sizing.metric("quickMenuClosePressedIconSize", 64)
    readonly property real innerRadius: Math.max(sizing.metric("quickMenuInnerRadius", 125),
        Math.max(closeButtonSize, closeIconSize, closePressedIconSize) * 0.5
        + sizing.metric("quickMenuCloseClearance", 12))
    readonly property real labelExtent: model.reduce((largest, entry) => Math.max(largest,
        entry.iconHeight + sizing.metric("quickMenuLabelSpacing", 4) + entry.fontSize * 2), 0)
    readonly property real labelClearance: labelExtent / Math.SQRT2 + sizing.metric("quickMenuLabelInset", 6)
    readonly property real outerRadius: Math.max(sizing.metric("quickMenuOuterRadius", 230),
        innerRadius + sizing.metric("quickMenuMinimumRingWidth", 105),
        innerRadius + labelClearance * 2,
        model.length > 1 ? 2 * labelClearance / Math.sin(Math.PI / model.length) - innerRadius : 0)
    signal ambientRequested()

    model: actions.entries.map(entry => Object.assign({}, entry, {
        iconWidth: root.sizing.dp(entry.iconWidth ?? root.sizing.metricValue("quickMenuIconSize", 28)),
        iconHeight: root.sizing.dp(entry.iconHeight ?? root.sizing.metricValue("quickMenuIconSize", 28)),
        fontSize: root.sizing.fontSize(entry.fontSize ?? root.sizing.metricValue("quickMenuFontSize", 16))
    }))
    edgeMargin: sizing.metric("quickMenuEdgeMargin", 8)
    minimumClusterSeparation: sizing.metric("quickMenuClusterSeparation", 300)
    clusterSize: sizing.metric("quickMenuClusterSize", 300)
    config: ({fontFamily: "Roboto", fontSize: sizing.fontMetric("quickMenuFontSize", 16),
        minimumFontSize: sizing.fontMetric("quickMenuMinimumFontSize", 8),
        innerRadius: root.innerRadius, outerRadius: root.outerRadius,
        labelInset: sizing.metric("quickMenuLabelInset", 6),
        labelSpacing: sizing.metric("quickMenuLabelSpacing", 4),
        arrowSize: sizing.metric("quickMenuArrowSize", 24),
        borderWidth: sizing.metric("quickMenuBorderWidth", 4),
        highlightWidth: sizing.metric("quickMenuHighlightWidth", 8),
        highlightInset: sizing.metric("quickMenuHighlightInset", 2),
        paintPadding: sizing.metric("quickMenuPaintPadding", 24),
        closeBorderWidth: sizing.metric("quickMenuCloseBorderWidth", 1),
        closeButtonSize: root.closeButtonSize, closeIconSize: root.closeIconSize,
        closePressedIconSize: root.closePressedIconSize,
        closeBackgroundColor: DsTheme.surfaceVariant, closeBorderColor: DsTheme.stroke})
    highlightColor: DsTheme.accent
    enabled: !stage.whiteboardShown && !stage.ambientShown
    visible: !stage.ambientShown

    DsQuickMenuActions {
        id: actions
        stage: root.stage
        onAmbientRequested: root.ambientRequested()
        // A presentation can start or end mid-gesture, changing the wedge indices.
        onVisibleActionIdsChanged: root.closeMenus()
    }
    Connections {
        target: root
        function onItemSelected(index, position) { actions.trigger(index, position); }
    }
}

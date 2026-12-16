import QtQuick
import "../waffles/ControllerPlacement.js" as ControllerPlacement
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.VectorImage
import Dsqt.Core
import Dsqt.Waffles

// The media-viewer fullscreen controller. Shown by the stage while a media viewer is fullscreen
// (and bound to it). Moveable (drag the bar or the collapse tab) and collapsible (collapsed = just
// the tab). Layout: a left collapse tab + a bar with the title on one line and the per-type media
// controls (DsMediaControls) below, plus the window buttons.
//
// Extends DsController for the controller contract (viewer / shown / collapsed) and the frosted
// `glassContext` — the tab & bar panels are real glass over the fullscreen media.
//
// The controller's origin (0,0) is the CENTRE of the collapse tab. The tab is centred on it and
// the bar's LEFT EDGE sits at the origin too — so the tab's middle straddles the bar's left edge
// (the tab overlaps it, drawn on top). The bar extends right, vertically centred on the origin, so
// the tab stays put when the bar appears/disappears (collapse).
DsController {
    id: controller
    property real uiScale: 1
    property real textScale: 1
    property real fontSizeOffset: 0
    property var metrics: ({})
    property DsSizing _globalSizing: DsSizing {}
    readonly property DsSizing sizing: DsSizing {
        baseSizing: controller.viewer && controller.viewer.sizing ? controller.viewer.sizing : controller._globalSizing
        uiScale: controller.uiScale
        fontScale: controller.textScale
        fontSizeOffset: controller.fontSizeOffset
        metrics: controller.metrics
    }
    function dp(size) { return controller.sizing.dp(size); }
    function metric(name, fallback) { return controller.sizing.metric(name, fallback); }
    function fontMetric(name, fallback) { return controller.sizing.fontMetric(name, fallback); }
    interactionActive: tabPress.active || barPress.active || tabDrag.active || barDrag.active
        || fsMedia.interactionActive

    // Sized to the Figma spec (frame 459 × 99). The bar is inset 15 px from the frame's left so
    // the collapse tab overlaps its left edge — frame width = barWidth + tabSize/2 (459 = 444 + 15).
    // Existing dimension properties stay resolved; defaults use the viewer's sizing context.
    property int tabSize: Math.max(controller.metric("fullscreenTabSize", 30), controller.metric("fullscreenIconSize", 16))
    readonly property real _contentLeftPadding: Math.max(controller.metric("fullscreenLeftPadding", 28),
        tabSize / 2 + controller.metric("fullscreenTabGap", 8))
    readonly property real _windowButtonSize: Math.max(controller.metric("fullscreenButtonSize", 24),
        controller.metric("fullscreenIconSize", 16))
    readonly property real _fixedContentWidth: _contentLeftPadding + controller.metric("fullscreenPadding", 10)
        + 2 * _windowButtonSize + 2 * controller.metric("fullscreenSpacing", 8)
    property int barWidth: Math.min(Math.max(controller.metric("fullscreenBarWidth", 444),
        fsMedia.minimumContentWidth + _fixedContentWidth), parent
        ? Math.max(_fixedContentWidth + (fsMedia.hasControls ? controller.metric("mediaMinimumButtonSize", 24) : 0),
            parent.width - tabSize / 2) : Infinity)
    property int barHeight: Math.max(controller.metric("fullscreenBarHeight", 99),
        barContent.implicitHeight + 2 * controller.metric("fullscreenPadding", 10))
    // Per Figma: launcher/controller corners are 20 (bar) / 8 (tab) — NOT DsTheme.glassRadius.
    property int barRadius: controller.metric("fullscreenBarRadius", 20)
    property int tabRadius: controller.metric("fullscreenTabRadius", 8)

    // Content extents from the origin (= tab centre / bar's left edge), for placement & clamping.
    readonly property real _left:  tabSize / 2
    readonly property real _right: collapsed ? tabSize / 2 : barWidth
    readonly property real _vert:  collapsed ? tabSize / 2 : barHeight / 2

    // Reapply opening placement on show; dragging remains free afterward.
    property string openingPosition: "bottom"
    property real openingCenterBias: 0
    property bool _placed: false
    onShownChanged: {
        if (shown && parent) {
            const left = tabSize / 2;
            const height = Math.max(barHeight, tabSize);
            const point = ControllerPlacement.position(parent.width, parent.height,
                barWidth + left, height, openingPosition, controller.dp(120), openingCenterBias);
            x = point.x + left;
            y = point.y + height / 2;
            _placed = true;
        }
    }

    function windowIcon(n) { return "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/window/" + n }

    // Centred, colourised vector icon with a click area. Sized for the compact 99-px-tall bar.
    component IconBtn: Item {
        id: ib
        property url icon
        signal clicked()
        implicitWidth: Math.max(controller.metric("fullscreenButtonSize", 24), controller.metric("fullscreenIconSize", 16))
        implicitHeight: implicitWidth
        VectorImage {
            anchors.centerIn: parent
            width: controller.metric("fullscreenIconSize", 16)
            height: width
            source: ib.icon
            preferredRendererType: VectorImage.CurveRenderer
            layer.enabled: true
            layer.effect: MultiEffect { colorization: 1.0; colorizationColor: DsTheme.surfaceText }
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: ib.clicked() }
    }

    // Collapse tab — centred on the controller origin (0,0); never moves when toggling.
    Item {
        id: tab
        Item {
            anchors.fill: parent
            z: 100
            PointHandler {
                id: tabPress
                acceptedButtons: Qt.AllButtons
                onPointChanged: if (active) controller.wake()
            }
        }
        HoverHandler {
            blocking: true
            property point lastPosition: Qt.point(-1, -1)
            onPointChanged: {
                if (!hovered || !controller.enabled
                        || (point.scenePosition.x === lastPosition.x && point.scenePosition.y === lastPosition.y))
                    return;
                lastPosition = point.scenePosition;
                // Keep the viewer's hover position current while this bar covers it.
                // Otherwise fading the bar out can look like fresh movement underneath.
                if (controller.viewer && typeof controller.viewer.hoverAt === "function")
                    controller.viewer.hoverAt(point.scenePosition);
                controller.wake();
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: event => { controller.wake(); event.accepted = true }
        }
        MultiPointTouchArea {
            anchors.fill: parent
            mouseEnabled: false
            onGestureStarted: gesture => { if (gesture.touchPoints.length > 1) gesture.grab() }
        }
        width: controller.tabSize
        height: controller.tabSize
        x: -width / 2
        y: -height / 2
        z: 1   // on top of the bar where they overlap

        DsGlassBackground {
            anchors.fill: parent
            context: controller.glassContext
            fallbackColor: DsTheme.scrim
            topLeftRadius: controller.tabRadius
            topRightRadius: controller.tabRadius
            bottomLeftRadius: controller.tabRadius
            bottomRightRadius: controller.tabRadius
        }
        IconBtn {
            anchors.fill: parent
            icon: controller.collapsed ? controller.windowIcon("controller_expand.svg")
                                       : controller.windowIcon("controller_collapse.svg")
            onClicked: {
                controller.collapsed = !controller.collapsed;
                controller.wake();
            }
        }
        DragHandler {
            id: tabDrag
            target: controller
            xAxis.minimum: controller._left
            xAxis.maximum: controller.parent ? controller.parent.width - controller._right : 0
            yAxis.minimum: controller._vert
            yAxis.maximum: controller.parent ? controller.parent.height - controller._vert : 0
        }
    }

    // Main bar — left edge at the origin (= the tab's centre), vertically centred on it.
    Item {
        id: bar
        Item {
            anchors.fill: parent
            z: 100
            PointHandler {
                id: barPress
                acceptedButtons: Qt.AllButtons
                onPointChanged: if (active) controller.wake()
            }
        }
        HoverHandler {
            blocking: true
            property point lastPosition: Qt.point(-1, -1)
            onPointChanged: {
                if (!hovered || !controller.enabled
                        || (point.scenePosition.x === lastPosition.x && point.scenePosition.y === lastPosition.y))
                    return;
                lastPosition = point.scenePosition;
                // Keep the viewer's hover position current while this bar covers it.
                // Otherwise fading the bar out can look like fresh movement underneath.
                if (controller.viewer && typeof controller.viewer.hoverAt === "function")
                    controller.viewer.hoverAt(point.scenePosition);
                controller.wake();
            }
        }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: event => { controller.wake(); event.accepted = true }
        }
        MultiPointTouchArea {
            anchors.fill: parent
            mouseEnabled: false
            onGestureStarted: gesture => { if (gesture.touchPoints.length > 1) gesture.grab() }
        }
        visible: !controller.collapsed
        width: controller.barWidth
        height: controller.barHeight
        x: 0
        y: -height / 2

        DsGlassBackground {
            anchors.fill: parent
            context: controller.glassContext
            fallbackColor: DsTheme.scrim
            topLeftRadius: controller.barRadius
            topRightRadius: controller.barRadius
            bottomLeftRadius: controller.barRadius
            bottomRightRadius: controller.barRadius
        }

        // Drag the controller by any non-interactive part of the bar — the title, the gaps, or the
        // whole controls area when the media type has no controls (e.g. an image). The actual
        // controls (sliders/buttons) sit on top and take their own input.
        DragHandler {
            id: barDrag
            target: controller
            xAxis.minimum: controller._left
            xAxis.maximum: controller.parent ? controller.parent.width - controller._right : 0
            yAxis.minimum: controller._vert
            yAxis.maximum: controller.parent ? controller.parent.height - controller._vert : 0
        }

        ColumnLayout {
            id: barContent
            anchors.fill: parent
            anchors.margins: controller.metric("fullscreenPadding", 10)
            anchors.leftMargin: controller._contentLeftPadding
            spacing: controller.metric("fullscreenRowSpacing", 6)

            // Title row.
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(controller.metric("fullscreenTitleHeight", 24), titleText.implicitHeight)
                Text {
                    id: titleText
                    objectName: "fullscreenViewerTitle"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text: controller.model && controller.model.title ? controller.model.title : "Media"
                    color: DsTheme.surfaceText
                    font.family: "Roboto"
                    font.weight: 100
                    font.pixelSize: controller.fontMetric("viewerTitleFontSize", 16)
                    elide: Text.ElideRight
                }
            }

            // Media-controls row: the per-type controls (transport / page / nav) + window buttons.
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: controller.metric("fullscreenSpacing", 8)

                DsMediaControls {
                    id: fsMedia
                    baseSizing: controller.sizing
                    Layout.minimumWidth: 0
                    Layout.minimumHeight: implicitHeight
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    chrome: false
                    // The controller owns visibility for the entire bar.
                    opacity: 1
                    signalObject: controller.viewer
                    onInteracted: if (controller.enabled) controller.wake()
                }
                // Empty, draggable space when there are no media controls (e.g. image); also pushes
                // the window buttons to the right.
                Item { Layout.fillWidth: true; visible: !fsMedia.visible }

                IconBtn {
                    Layout.minimumWidth: implicitWidth; Layout.preferredWidth: implicitWidth
                    Layout.minimumHeight: implicitHeight; Layout.preferredHeight: implicitHeight
                    Layout.alignment: Qt.AlignVCenter
                    icon: controller.windowIcon("fullscreen.svg")
                    onClicked: if (controller.viewer) controller.viewer.toggleFullscreen()
                }
                IconBtn {
                    Layout.minimumWidth: implicitWidth; Layout.preferredWidth: implicitWidth
                    Layout.minimumHeight: implicitHeight; Layout.preferredHeight: implicitHeight
                    Layout.alignment: Qt.AlignVCenter
                    icon: controller.windowIcon("close.svg")
                    onClicked: if (controller.viewer) controller.viewer.closeRequested()
                }
            }
        }
    }
}

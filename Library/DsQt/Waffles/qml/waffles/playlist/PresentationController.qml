pragma ComponentBehavior: Bound

import QtQuick
import "../ControllerPlacement.js" as ControllerPlacement
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.VectorImage
import Dsqt.Core
import Dsqt.Waffles

// Movable, collapsible on-screen controls for a playing playlist (DsPlaylistViewer) — mirrors the
// FullscreenController's tab+bar layout, but drives a playlist rather than a fullscreen media
// viewer (a playlist is not media and has no fullscreen state). Bar: prev · play/pause · "i / N" ·
// next · close.
//
// Origin (0,0) = the collapse-tab centre; the bar's LEFT EDGE sits at the origin so the tab
// straddles the bar's left edge and stays put when collapsing. Positioned by x/y on each
// show, draggable thereafter, clamped to the parent. Panels are a solid frosted tint (a playlist
// is full-stage opaque content, so there's no cross-layer glass to sample like the FS controller).
Item {
    id: pc
    objectName: "presentationController"

    property var  playlist: null     // the DsPlaylistViewer this controls (set by the stage)
    property bool shown: false
    property bool collapsed: false
    signal closeRequested()

    property DsSizing baseSizing: null
    property real uiScale: 1
    property real textScale: 1
    property real fontSizeOffset: 0
    property var metrics: ({})
    DsSizing { id: globalSizing }
    readonly property DsSizing sizing: DsSizing {
        baseSizing: pc.baseSizing || globalSizing
        uiScale: pc.uiScale
        fontScale: pc.textScale
        fontSizeOffset: pc.fontSizeOffset
        metrics: pc.metrics
    }

    // Public dimensions are resolved pixels. The defaults inherit stage sizing.
    property int tabSize: Math.max(sizing.metric("presentationTabSize", 30),
        sizing.metric("presentationTabIconSize", sizing.metricValue("presentationIconSize", 20)))
    property int barWidth: Math.min(Math.max(sizing.metric("presentationBarWidth", 300),
        controlRow.implicitWidth + leftPadding + rightPadding),
        parent ? Math.max(1, parent.width - _left) : Infinity)
    property int barHeight: Math.max(sizing.metric("presentationBarHeight", 56),
        controlRow.implicitHeight + 2 * sizing.metric("presentationVerticalPadding", 6))
    property int barRadius: sizing.metric("presentationBarRadius", 20)
    property int tabRadius: sizing.metric("presentationTabRadius", 8)
    readonly property real leftPadding: Math.max(tabSize / 2, sizing.metric("presentationLeftPadding", 24))
    readonly property real rightPadding: sizing.metric("presentationRightPadding", 12)
    readonly property real borderWidth: sizing.metric("presentationBorderWidth", DsTheme.glassBorderWidth)

    readonly property int  _index:  pc.playlist ? pc.playlist.index : 0
    readonly property int  _count:  pc.playlist ? pc.playlist.count : 0
    readonly property bool _paused: pc.playlist ? (pc.playlist.paused === true) : false

    // Content extents from the origin (tab centre / bar left edge), for drag clamping.
    readonly property real _left:  tabSize / 2
    readonly property real _right: collapsed ? tabSize / 2 : barWidth
    readonly property real _vert:  collapsed ? tabSize / 2 : barHeight / 2

    visible: opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }

    // Reapply opening placement on show; dragging remains free afterward.
    property string openingPosition: "bottom"
    property real openingCenterBias: 0
    property bool _placed: false
    onShownChanged: {
        if (shown && parent) {
            const left = tabSize / 2;
            const height = Math.max(barHeight, tabSize);
            const point = ControllerPlacement.position(parent.width, parent.height,
                barWidth + left, height, openingPosition, sizing.metric("presentationBottomMargin", 120), openingCenterBias);
            x = point.x + left;
            y = point.y + height / 2;
            _placed = true;
        }
        keepInBounds();
    }

    function keepInBounds() {
        if (!pc._placed || !pc.parent) return;
        pc.x = Math.max(pc._left, Math.min(pc.parent.width - pc._right, pc.x));
        pc.y = Math.max(pc._vert, Math.min(pc.parent.height - pc._vert, pc.y));
    }
    on_LeftChanged: Qt.callLater(pc.keepInBounds)
    on_RightChanged: Qt.callLater(pc.keepInBounds)
    on_VertChanged: Qt.callLater(pc.keepInBounds)
    Connections {
        target: pc.parent
        function onWidthChanged() { Qt.callLater(pc.keepInBounds); }
        function onHeightChanged() { Qt.callLater(pc.keepInBounds); }
    }

    function media(n) { return "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/media/" + n }
    function win(n)   { return "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/window/" + n }

    component IconBtn: Item {
        id: ib
        property url icon
        property string role: ""
        property bool active: false
        signal clicked()
        readonly property real iconSize: pc.sizing.metric("presentation" + role + "IconSize",
            pc.sizing.metricValue("presentationIconSize", 20))
        implicitWidth: Math.max(iconSize, pc.sizing.metric("presentation" + role + "ButtonSize",
            pc.sizing.metricValue("presentationButtonSize", 32)))
        implicitHeight: implicitWidth
        VectorImage {
            anchors.centerIn: parent
            width: ib.iconSize; height: width
            source: ib.icon
            preferredRendererType: VectorImage.CurveRenderer
            layer.enabled: true
            layer.effect: MultiEffect { colorization: 1.0; colorizationColor: ib.active ? DsTheme.accent : DsTheme.surfaceText }
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: ib.clicked() }
    }

    // Collapse tab — centred on the origin; never moves when toggling.
    Item {
        id: tab
        HoverHandler { blocking: true }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: event => { event.accepted = true }
        }
        MultiPointTouchArea {
            anchors.fill: parent
            mouseEnabled: false
            onGestureStarted: gesture => { if (gesture.touchPoints.length > 1) gesture.grab() }
        }
        width: pc.tabSize; height: pc.tabSize
        x: -width / 2; y: -height / 2
        z: 1
        Rectangle {
            anchors.fill: parent
            radius: pc.tabRadius
            color: Qt.rgba(DsTheme.surface.r, DsTheme.surface.g, DsTheme.surface.b, 0.92)
            border.color: DsTheme.stroke
            border.width: pc.borderWidth
        }
        IconBtn {
            anchors.fill: parent
            role: "Tab"
            icon: pc.collapsed ? pc.win("controller_expand.svg") : pc.win("controller_collapse.svg")
            onClicked: pc.collapsed = !pc.collapsed
        }
        DragHandler {
            target: pc
            xAxis.minimum: pc._left
            xAxis.maximum: pc.parent ? pc.parent.width - pc._right : 0
            yAxis.minimum: pc._vert
            yAxis.maximum: pc.parent ? pc.parent.height - pc._vert : 0
        }
    }

    // Bar — left edge at the origin, vertically centred on it.
    Item {
        id: bar
        HoverHandler { blocking: true }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: event => { event.accepted = true }
        }
        MultiPointTouchArea {
            anchors.fill: parent
            mouseEnabled: false
            onGestureStarted: gesture => { if (gesture.touchPoints.length > 1) gesture.grab() }
        }
        visible: !pc.collapsed
        width: pc.barWidth; height: pc.barHeight
        x: 0; y: -height / 2
        Rectangle {
            anchors.fill: parent
            radius: pc.barRadius
            color: Qt.rgba(DsTheme.surface.r, DsTheme.surface.g, DsTheme.surface.b, 0.92)
            border.color: DsTheme.stroke
            border.width: pc.borderWidth
        }
        // In a narrow bar the viewport owns horizontal swipes. The tab still moves the bar.
        DragHandler {
            enabled: !viewport.interactive
            target: pc
            xAxis.minimum: pc._left
            xAxis.maximum: pc.parent ? pc.parent.width - pc._right : 0
            yAxis.minimum: pc._vert
            yAxis.maximum: pc.parent ? pc.parent.height - pc._vert : 0
        }
        Flickable {
            id: viewport
            objectName: "presentationControlsViewport"
            anchors.fill: parent
            anchors.leftMargin: Math.min(pc.leftPadding, bar.width / 2)
            anchors.rightMargin: Math.min(pc.rightPadding, bar.width / 4)
            contentWidth: controlRow.width
            contentHeight: height
            interactive: contentWidth > width
            boundsBehavior: Flickable.StopAtBounds
            flickableDirection: Flickable.HorizontalFlick
            clip: interactive
            ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
            RowLayout {
                id: controlRow
                width: Math.max(viewport.width, implicitWidth)
                height: viewport.height
                spacing: pc.sizing.metric("presentationButtonSpacing", 8)
                IconBtn {
                    role: "Previous"
                    Layout.alignment: Qt.AlignVCenter
                    icon: pc.media("arrow_left.svg")
                    onClicked: if (pc.playlist) pc.playlist.prev()
                }
                IconBtn {
                    role: "Play"
                    Layout.alignment: Qt.AlignVCenter
                    icon: pc._paused ? pc.media("play.svg") : pc.media("pause.svg")
                    onClicked: if (pc.playlist) pc.playlist.paused = !pc.playlist.paused
                }
                Text {
                    objectName: "presentationCounter"
                    Layout.fillWidth: true
                    Layout.minimumWidth: implicitWidth
                    Layout.alignment: Qt.AlignVCenter
                    text: (pc._count > 0) ? ((pc._index + 1) + " / " + pc._count) : "—"
                    color: DsTheme.surfaceText
                    font.family: "Roboto"
                    font.pixelSize: pc.sizing.fontMetric("presentationCounterFontSize", 14)
                    horizontalAlignment: Text.AlignHCenter
                }
                IconBtn {
                    objectName: "presentationNextButton"
                    role: "Next"
                    Layout.alignment: Qt.AlignVCenter
                    icon: pc.media("arrow_right.svg")
                    onClicked: if (pc.playlist) pc.playlist.next()
                }
                IconBtn {
                    role: "Close"
                    Layout.alignment: Qt.AlignVCenter
                    icon: pc.win("close.svg")
                    onClicked: pc.closeRequested()
                }
            }
        }
    }
}

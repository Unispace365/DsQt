pragma ComponentBehavior: Bound

import QtQuick
import Dsqt.Waffles

// Floating, draggable virtual keyboard for text entry over viewers that aren't the launcher
// (primarily the web viewer). Wraps DsVirtualKeyboard in a dark rounded frame with a drag bar and
// a close button. Toggled via DsWaffleStage.floatingKeyboardShown and hosted on the stage's
// modal3 (top) layer so it floats above everything and isn't clipped.
//
// The default width matches the launcher's docked search keyboard. The InputPanel derives its
// height from that width. The frame is shown as soon as it's toggled on so the user can tap a field; keys
// route once a control (e.g. a web input) takes focus.
//
// NOTE: shares the single global InputContext with the launcher's docked keyboard, so only one
// should be active at a time — the launcher gates its docked panel off while this is shown.
Item {
    id: fkb

    property alias baseSizing: kbd.baseSizing
    property alias stage: kbd.stage
    property alias textScale: kbd.textScale
    property alias fontSizeOffset: kbd.fontSizeOffset
    property alias metrics: kbd.metrics
    readonly property DsSizing sizing: kbd.sizing
    // Public width is resolved; the metric is authored at the base UI size.
    property real maximumWidth: Infinity
    property int kbWidth: Math.min(maximumWidth, sizing.metric("keyboardFloatingWidth", 437))
    signal closeRequested()

    width: kbWidth
    height: frameCol.implicitHeight
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

    // Initial placement comes from the host Loader's anchors (bottom-centre of the stage); the
    // drag bar then repositions from there. Sizing to the keyboard's implicit size means the host
    // Loader must NOT be given an explicit size, else it would resize this item.

    // Dark rounded frame. (A blurred glass frame would need the cross-layer slot source plumbed
    // in like the viewers/launcher; the keyboard style already paints its own dark surface, so a
    // flat tinted frame reads fine here. Upgradeable later — see backlog.)
    Rectangle {
        anchors.fill: parent
        radius: fkb.sizing.dp(20)
        color: Qt.rgba(DsTheme.surface.r, DsTheme.surface.g, DsTheme.surface.b, 0.92)
        border.color: DsTheme.stroke
        border.width: fkb.sizing.dp(DsTheme.glassBorderWidth)
    }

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

    Column {
        id: frameCol
        width: parent.width

        // Drag bar + close button.
        Item {
            width: parent.width
            height: Math.max(fkb.sizing.dp(44), titleLabel.implicitHeight + fkb.sizing.dp(8), closeButton.height)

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
            DragHandler { target: fkb }

            Text {
                id: titleLabel
                anchors.left: parent.left
                anchors.leftMargin: fkb.sizing.dp(20)
                anchors.right: closeButton.left
                anchors.rightMargin: fkb.sizing.dp(8)
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Keyboard")
                elide: Text.ElideRight
                color: DsTheme.surfaceText
                font.family: "Roboto"
                font.weight: 100
                font.pixelSize: fkb.sizing.fontMetric("keyboardTitleFontSize", 16)
            }

            Rectangle {
                id: closeButton
                anchors.right: parent.right
                anchors.rightMargin: fkb.sizing.dp(12)
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(fkb.sizing.dp(28), closeGlyph.implicitWidth + fkb.sizing.dp(8))
                height: Math.max(fkb.sizing.dp(28), closeGlyph.implicitHeight + fkb.sizing.dp(8))
                radius: fkb.sizing.dp(8)
                color: DsTheme.surfaceVariant
                Text {
                    id: closeGlyph
                    anchors.centerIn: parent
                    text: "✕"
                    color: DsTheme.surfaceText
                    font.pixelSize: fkb.sizing.fontMetric("keyboardCloseFontSize", 14)
                }
                TapHandler {
                    gesturePolicy: TapHandler.ReleaseWithinBounds
                    onTapped: fkb.closeRequested()
                }
            }
        }

        DsVirtualKeyboard {
            id: kbd
            width: parent.width
        }
    }
}

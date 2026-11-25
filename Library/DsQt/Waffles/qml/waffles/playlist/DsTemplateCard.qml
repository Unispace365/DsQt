pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import Dsqt.Waffles

Item {
    id: root
    property Item stage: null
    property real radius: 60
    layer.enabled: true
    layer.smooth: true
    layer.effect: MultiEffect {
        maskEnabled: true
        maskSource: roundedMask
    }
    default property alias contentData: body.data
    DsGlassBackground {
        anchors.fill: parent
        source: root.stage ? root.stage.glassBackdrop : null
        viewerItem: root
        tint: DsTheme.surface
        tintOpacity: DsTheme.glassTintOpacity
        blur: DsTheme.glassBlur
        blurMax: DsTheme.glassBlurMax
        borderColor: DsTheme.stroke
        borderWidth: DsTheme.glassBorderWidth
        topLeftRadius: root.radius
        topRightRadius: root.radius
        bottomLeftRadius: root.radius
        bottomRightRadius: root.radius
    }
    HoverHandler {
        blocking: true
    }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
    }
    Item {
        id: body
        anchors.fill: parent
    }
    Item {
        id: roundedMask
        parent: root
        width: root.width
        height: root.height
        visible: false
        layer.enabled: true
        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: "black"
        }
    }
}

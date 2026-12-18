pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import QtQuick.VectorImage
import Dsqt.Waffles

// Theme-aware SVG visual shared by the launcher and its replaceable components.
Item {
    id: dlIcon
    property url source
    property color color: DsTheme.surfaceText
    property int sourceSize: DsTheme.dp(20)
    width: sourceSize
    height: sourceSize
    VectorImage {
        anchors.fill: parent
        source: dlIcon.source
        preferredRendererType: VectorImage.CurveRenderer
        layer.enabled: true
        layer.effect: MultiEffect {
            colorization: 1.0
            colorizationColor: dlIcon.color
        }
    }
}


pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    // Keep the large particle buffers in their own renderer. Animated foreground
    // controls can otherwise cause expensive rebuilding of the shared scene graph.
    layer.enabled: root.animated
    layer.smooth: true
    property bool animated: true
    property color backgroundColor: cfg.getColor("backgroundColor", "#000000")
    property var colors: cfg.getList("colors", ["#ffffff"])
    property int particleCount: cfg.getInt("particleCount", 450000)
    property real particleSize: cfg.getFloat("particleSize", 1.2)
    property real flowSpeed: cfg.getFloat("flowSpeed", 0.5)
    property real brightness: cfg.getFloat("brightness", 1.0)
    property real colorTransitionSeconds: cfg.getFloat("colorTransitionSeconds", 8.0)
    property real depthStrength: cfg.getFloat("depthStrength", 1.35)
    property real swarmScale: cfg.getFloat("swarmScale", 1.15)
    DsSettingsProxy { id: cfg; target: "app_settings"; prefix: "waffles.particles" }
    Rectangle { anchors.fill: parent; color: root.backgroundColor }
    DsShaderParticleField {
        objectName: "shaderParticleField"
        anchors.fill: parent
        visible: root.animated
        running: root.animated && root.visible
        colors: root.colors
        particleCount: root.particleCount
        particleSize: root.particleSize
        flowSpeed: root.flowSpeed
        brightness: root.brightness
        colorTransitionSeconds: root.colorTransitionSeconds
        depthStrength: root.depthStrength
        swarmScale: root.swarmScale
        Accessible.ignored: true
    }
}

pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    // Keep the large particle buffers in their own renderer. Animated foreground
    // controls can otherwise cause expensive rebuilding of the shared scene graph.
    layer.enabled: root.animated || root.flowOwner !== null
    layer.smooth: true
    readonly property real _layerPixelScale: Math.min(
        (root.Window.width || root.width) / Math.max(1, root.width),
        (root.Window.height || root.height) / Math.max(1, root.height)) * root.Screen.devicePixelRatio
    layer.textureSize: Qt.size(Math.max(1, Math.ceil(root.width * root._layerPixelScale)),
                               Math.max(1, Math.ceil(root.height * root._layerPixelScale)))
    property bool animated: true
    property bool suspended: false
    property alias field: field
    property Item flowOwner: null
    property color backgroundColor: cfg.getColor("backgroundColor", "#000000")
    property var colors: cfg.getList("colors", ["#ffffff"])
    property int particleCount: cfg.getInt("particleCount", 450000)
    property real particleSize: cfg.getFloat("particleSize", 1.2)
    property real flowSpeed: cfg.getFloat("flowSpeed", 0.12)
    property real brightness: cfg.getFloat("brightness", 1.0)
    property real colorTransitionSeconds: cfg.getFloat("colorTransitionSeconds", 8.0)
    property real depthStrength: cfg.getFloat("depthStrength", 1.35)
    property real swarmScale: cfg.getFloat("swarmScale", 1.15)
    DsSettingsProxy { id: cfg; target: "app_settings"; prefix: "waffles.particles" }
    Rectangle {
        anchors.fill: parent
        color: root.flowOwner
            ? Qt.rgba(root.flowOwner.backgroundColor.r, root.flowOwner.backgroundColor.g, root.flowOwner.backgroundColor.b, 1)
            : root.backgroundColor
    }
    DsShaderParticleField {
        id: field
        objectName: root.flowOwner ? "particleTextField" : "shaderParticleField"
        anchors.fill: parent
        visible: root.flowOwner ? root.flowOwner._flowVisible : root.animated && !root.suspended
        running: root.flowOwner
            ? root.flowOwner.visible && !root.flowOwner.playbackSuspended
                && (root.flowOwner._exiting || (root.flowOwner.active && !root.flowOwner.paused))
            : root.animated && !root.suspended && root.visible
        colors: root.flowOwner ? root.flowOwner.colors : root.colors
        particleCount: root.flowOwner ? root.flowOwner.particleCount : root.particleCount
        particleSize: root.flowOwner ? root.flowOwner.particleSize : root.particleSize
        flowSpeed: root.flowOwner ? root.flowOwner.flowSpeed : root.flowSpeed
        brightness: root.flowOwner ? root.flowOwner.brightness : root.brightness
        colorTransitionSeconds: root.flowOwner ? root.flowOwner.colorTransitionSeconds : root.colorTransitionSeconds
        depthStrength: root.flowOwner ? root.flowOwner.depthStrength : root.depthStrength
        swarmScale: root.flowOwner ? root.flowOwner.swarmScale : root.swarmScale
        text: root.flowOwner ? root.flowOwner.text : ""
        font: root.flowOwner ? root.flowOwner.textFont : Qt.font({pixelSize:320, weight:Font.Bold})
        textColor: root.flowOwner ? root.flowOwner.textColor : "white"
        formationDelaySeconds: root.flowOwner ? root.flowOwner._effectiveFormationDelay : 0
        formationSeconds: root.flowOwner ? root.flowOwner.formationSeconds : 4
        dissolveSeconds: root.flowOwner ? root.flowOwner.dissolveSeconds : 1.5
        particleDensity: root.flowOwner ? root.flowOwner.particleDensity : 1
        solidFillEnabled: root.flowOwner ? root.flowOwner.solidFillEnabled : true
        solidFillStart: root.flowOwner ? root.flowOwner.solidFillStart : 0.75
        solidFillEnd: root.flowOwner ? root.flowOwner.solidFillEnd : 1
        Accessible.ignored: true
    }
}

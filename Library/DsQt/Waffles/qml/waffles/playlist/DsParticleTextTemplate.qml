pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    layer.enabled: true
    layer.smooth: true
    property var slide: null
    property bool active: true
    property bool paused: false
    property bool playbackSuspended: false
    // The playlist supplies -1 for manual playback and the remaining ambient hold otherwise.
    property real remainingSeconds: -1
    property real formationSeconds: cfg.getFloat("formationSeconds", 4.0)
    property real dissolveSeconds: cfg.getFloat("dissolveSeconds", 1.5)
    property real dissolveLeadSeconds: cfg.getFloat("dissolveLeadSeconds", 1.5)
    property color backgroundColor: particlesCfg.getColor("backgroundColor", "#000000")
    property color textColor: cfg.getColor("textColor", "#ffffff")
    property var colors: particlesCfg.getList("colors", ["#ffffff"])
    property int particleCount: particlesCfg.getInt("particleCount", 450000)
    property real particleSize: particlesCfg.getFloat("particleSize", 1.2)
    property real flowSpeed: particlesCfg.getFloat("flowSpeed", 0.5)
    property real brightness: particlesCfg.getFloat("brightness", 1.0)
    property real colorTransitionSeconds: particlesCfg.getFloat("colorTransitionSeconds", 8.0)
    property real depthStrength: particlesCfg.getFloat("depthStrength", 1.35)
    property real swarmScale: particlesCfg.getFloat("swarmScale", 1.15)
    property font textFont: Qt.font({
        family: cfg.getString("fontFamily", "Roboto"),
        pixelSize: cfg.getInt("fontPixelSize", 320),
        weight: Font.Bold
    })
    readonly property real minimumHoldSeconds: Math.max(0.05, root.formationSeconds)
        + Math.max(0, root.dissolveLeadSeconds)
    readonly property string text: root.slide && root.slide.record
        ? String(root.slide.record.particle_text || "") : ""
    readonly property bool formed: field.phase === DsShaderParticleField.Formed
    readonly property var glyphCompletion: field.glyphCompletion
    property bool _started: false
    property bool _exiting: false

    DsSettingsProxy { id: particlesCfg; target: "app_settings"; prefix: "waffles.particles" }
    DsSettingsProxy { id: cfg; target: "app_settings"; prefix: "waffles.particleText" }
    function startIfReady() {
        if (root.active && !root._started && root.text.length > 0) {
            root._started = true;
            field.form();
        }
    }
    function beginExit() {
        root._exiting = true;
        return field.dissolve() * 1000;
    }
    onActiveChanged: Qt.callLater(root.startIfReady)
    onTextChanged: {
        root._started = false;
        root._exiting = false;
        Qt.callLater(root.startIfReady);
    }
    function checkScheduledDissolve() {
        if (root.active && !root.paused && !root.playbackSuspended
                && field.phase === DsShaderParticleField.Formed
                && root.dissolveLeadSeconds > 0 && root.remainingSeconds >= 0
                && root.remainingSeconds <= root.dissolveLeadSeconds)
            field.dissolve();
    }
    onRemainingSecondsChanged: root.checkScheduledDissolve()
    Component.onCompleted: Qt.callLater(root.startIfReady)

    Rectangle {
        objectName: "particleTextBackground"
        anchors.fill: parent
        color: Qt.rgba(root.backgroundColor.r, root.backgroundColor.g, root.backgroundColor.b, 1)
    }
    DsShaderParticleField {
        id: field
        objectName: "particleTextField"
        anchors.fill: parent
        running: root.visible && (root._exiting || (root.active && !root.paused && !root.playbackSuspended))
        text: root.text
        font: root.textFont
        textColor: root.textColor
        colors: root.colors
        particleCount: root.particleCount
        particleSize: root.particleSize
        flowSpeed: root.flowSpeed
        brightness: root.brightness
        colorTransitionSeconds: root.colorTransitionSeconds
        depthStrength: root.depthStrength
        swarmScale: root.swarmScale
        formationSeconds: root.formationSeconds
        dissolveSeconds: root.dissolveSeconds
        onPhaseChanged: {
            if (field.phase === DsShaderParticleField.Formed)
                Qt.callLater(root.checkScheduledDissolve);
        }
        Accessible.ignored: true
    }
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text
}

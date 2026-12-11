pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    layer.enabled: !root._sharedFlow
    layer.smooth: true
    readonly property real _layerPixelScale: Math.min(
        (root.Window.width || root.width) / Math.max(1, root.width),
        (root.Window.height || root.height) / Math.max(1, root.height)) * root.Screen.devicePixelRatio
    layer.textureSize: Qt.size(Math.max(1, Math.ceil(root.width * root._layerPixelScale)),
                               Math.max(1, Math.ceil(root.height * root._layerPixelScale)))
    property Item stage: null
    property bool adjustFontSize: slide?.adjustFontSize === true
    DsSizing { id: typography; baseSizing: root.stage?.sizing ?? null }
    function authoredFontSize(size) {
        return root.adjustFontSize ? typography.offsetFontSize(size) : size;
    }
    property bool _ownsParticleFlow: false
    readonly property bool _sharedFlow: root.stage !== null && "particleBackground" in root.stage && root.stage.particleBackground !== null
        && "flowOwner" in root.stage.particleBackground
    readonly property bool continuousParticleFlow: root._sharedFlow && root._ownsParticleFlow
    readonly property Item field: root._sharedFlow
        ? (root._ownsParticleFlow ? root.stage.particleBackground.field : null) : localField.item
    readonly property bool exitComplete: !root.field || root.field.phase === DsShaderParticleField.Flow
    readonly property bool _managedFlow: root.stage !== null
    readonly property bool _flowVisible: !root._managedFlow || root._ownsParticleFlow
    readonly property bool _canOwnFlow: root.visible && !root.playbackSuspended
        && (root.active || (root._exiting && root._ownsParticleFlow))
    property var slide: null
    property bool active: true
    property bool paused: false
    property bool playbackSuspended: false
    // The playlist supplies -1 for manual playback and the remaining ambient hold otherwise.
    property real remainingSeconds: -1
    property real formationDelaySeconds: cfg.getFloat("formationDelaySeconds", 0.0)
    readonly property real _effectiveFormationDelay: isFinite(root.formationDelaySeconds)
        ? Math.max(0, Math.min(300, root.formationDelaySeconds)) : 0
    property real _activationDelaySeconds: 0
    property real formationSeconds: cfg.getFloat("formationSeconds", 4.0)
    property real dissolveSeconds: cfg.getFloat("dissolveSeconds", 1.5)
    property real particleDensity: cfg.getFloat("particleDensity", 1.0)
    property bool solidFillEnabled: cfg.getBool("solidFillEnabled", true)
    property real solidFillStart: cfg.getFloat("solidFillStart", 0.75)
    property real solidFillEnd: cfg.getFloat("solidFillEnd", 1.0)
    property real dissolveLeadSeconds: cfg.getFloat("dissolveLeadSeconds", 1.5)
    property color backgroundColor: particlesCfg.getColor("backgroundColor", "#000000")
    property color textColor: cfg.getColor("textColor", "#ffffff")
    property var colors: particlesCfg.getList("colors", ["#ffffff"])
    property int particleCount: particlesCfg.getInt("particleCount", 450000)
    property real particleSize: particlesCfg.getFloat("particleSize", 1.2)
    property real flowSpeed: particlesCfg.getFloat("flowSpeed", 0.12)
    property real brightness: particlesCfg.getFloat("brightness", 1.0)
    property real colorTransitionSeconds: particlesCfg.getFloat("colorTransitionSeconds", 8.0)
    property real depthStrength: particlesCfg.getFloat("depthStrength", 1.35)
    property real swarmScale: particlesCfg.getFloat("swarmScale", 1.15)
    property font textFont: Qt.font({
        family: cfg.getString("fontFamily", "Roboto"),
        pixelSize: root.authoredFontSize(cfg.getInt("fontPixelSize", 320)),
        weight: Font.Bold
    })
    readonly property real minimumHoldSeconds: (root._started ? root._activationDelaySeconds : root._effectiveFormationDelay)
        + Math.max(0.05, root.formationSeconds)
        + Math.max(0, root.dissolveLeadSeconds)
    readonly property string _slideText: root.slide && root.slide.record
        ? String(root.slide.record.particle_text || "") : ""
    // Keep the outgoing destinations until their particles have rejoined the field.
    property string _displayText: ""
    readonly property string text: root._displayText
    property bool _changingSlide: false
    signal slideChangeFinished()
    readonly property bool formed: root.field !== null && root.field.phase === DsShaderParticleField.Formed
    readonly property var glyphCompletion: root.field ? root.field.glyphCompletion : []
    property bool _started: false
    property bool _exiting: false

    DsSettingsProxy { id: particlesCfg; target: "app_settings"; prefix: "waffles.particles" }
    DsSettingsProxy { id: cfg; target: "app_settings"; prefix: "waffles.particleText" }
    Timer {
        id: ownershipSync
        interval: 0
        onTriggered: {
            root.syncParticleOwnership();
            root.checkScheduledDissolve();
        }
    }
    Timer {
        id: slideSync
        interval: 0
        onTriggered: {
            if (!root._changingSlide) return;
            root._changingSlide = false;
            root._exiting = false;
            root._started = false;
            root._displayText = root._slideText;
            ownershipSync.restart();
            root.slideChangeFinished();
        }
    }
    on_SlideTextChanged: {
        if (!root._changingSlide) root._displayText = root._slideText;
    }
    function syncParticleOwnership() {
        if (!root._managedFlow) { root.startIfReady(); return; }
        if (root._canOwnFlow && !root._ownsParticleFlow) {
            const state = root.stage.acquireParticleFlow(root);
            if (state !== null) {
                root._ownsParticleFlow = true;
                if (!root._sharedFlow && root.field) root.field.restoreFlowState(state);
            }
        } else if (!root._canOwnFlow && root._ownsParticleFlow) {
            const state = root.field ? root.field.flowState() : {};
            if (root._sharedFlow) root._started = false;
            root._ownsParticleFlow = false;
            root.stage.releaseParticleFlow(root, state);
        }
        root.startIfReady();
    }
    on_CanOwnFlowChanged: ownershipSync.restart()
    onStageChanged: ownershipSync.restart()
    Connections {
        target: root.stage
        function on_ParticleFlowOwnerChanged() { ownershipSync.restart(); }
    }
    Component.onDestruction: {
        if (root.stage && root._ownsParticleFlow)
            root.stage.releaseParticleFlow(root, root.field ? root.field.flowState() : {});
    }
    function startIfReady() {
        if (!root._exiting && root.field && root.active && root._flowVisible && !root._started && root.text.length > 0) {
            root._activationDelaySeconds = root._effectiveFormationDelay;
            root._started = true;
            root.field.form();
        }
    }
    // The playlist updates slide after this call; defer even an already-free field to the next tick.
    function beginSlideChange() {
        slideSync.stop();
        root._changingSlide = true;
        root._exiting = true;
        if (!root.field || root.field.dissolve() <= 0) slideSync.restart();
    }
    function beginExit() {
        root._changingSlide = false;
        slideSync.stop();
        root._exiting = true;
        return root.field ? root.field.dissolve() * 1000 : 0;
    }
    onActiveChanged: ownershipSync.restart()
    onTextChanged: {
        root._started = false;
        root._exiting = false;
        ownershipSync.restart();
    }
    function checkScheduledDissolve() {
        if (root.active && !root.paused && !root.playbackSuspended
                && root.field && root.field.phase === DsShaderParticleField.Formed
                && root.dissolveLeadSeconds > 0 && root.remainingSeconds >= 0
                && root.remainingSeconds <= root.dissolveLeadSeconds)
            root.field.dissolve();
    }
    onRemainingSecondsChanged: root.checkScheduledDissolve()
    Component.onCompleted: {
        root._displayText = root._slideText;
        ownershipSync.restart();
    }

    Rectangle {
        objectName: "particleTextBackground"
        anchors.fill: parent
        color: Qt.rgba(root.backgroundColor.r, root.backgroundColor.g, root.backgroundColor.b, 1)
    }
    Connections {
        target: root.field
        function onPhaseChanged() {
            if (root._changingSlide && root.field.phase === DsShaderParticleField.Flow)
                slideSync.restart();
            if (root.field.phase === DsShaderParticleField.Formed)
                ownershipSync.restart();
        }
    }
    Loader {
        id: localField
        anchors.fill: parent
        active: !root._sharedFlow
        sourceComponent: Component {
            DsShaderParticleField {
                objectName: "particleTextField"
                anchors.fill: parent
                visible: root._flowVisible
                running: root.visible && root._flowVisible && !root.playbackSuspended
                    && (root._exiting || (root.active && !root.paused))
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
                formationDelaySeconds: root._effectiveFormationDelay
                formationSeconds: root.formationSeconds
                dissolveSeconds: root.dissolveSeconds
                particleDensity: root.particleDensity
                solidFillEnabled: root.solidFillEnabled
                solidFillStart: root.solidFillStart
                solidFillEnd: root.solidFillEnd
                Accessible.ignored: true
            }
        }
    }
    Accessible.role: Accessible.StaticText
    Accessible.name: root.text
}

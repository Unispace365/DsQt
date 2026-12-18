pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    // Isolate the static particle buffers from animated foreground controls.
    layer.enabled: true
    layer.smooth: true
    readonly property real layerPixelScale: Math.min(1, (root.Window.width || root.width) / Math.max(1, root.width), (root.Window.height || root.height) / Math.max(1, root.height)) * root.Screen.devicePixelRatio
    layer.textureSize: Qt.size(Math.max(1, Math.ceil(width * layerPixelScale)), Math.max(1, Math.ceil(height * layerPixelScale)))
    property var media: null
    property bool active: true
    property bool paused: false
    property bool playbackSuspended: false
    property bool autoplay: true
    property bool loop: false
    property real volume: .5
    property real remainingSeconds: -1
    property real dissolveLeadSeconds: cfg.getFloat("dissolveLeadSeconds", 1.5)
    property int particleCount: cfg.getInt("particleCount", 135000)
    property real particleSize: cfg.getFloat("particleSize", .8)
    property real flockStrength: cfg.getFloat("flockStrength", 1)
    readonly property bool video: media && String(media.type).toLowerCase() === "video"
    readonly property bool playbackEnabled: active && !paused && !playbackSuspended
    property bool _exiting: false
    readonly property real minimumHoldSeconds: field.formationSeconds + Math.max(0, dissolveLeadSeconds)
    function beginExit() {
        root._exiting = true;
        return field.dissolve() * 1000;
    }
    function syncPlayback() {
        const player = sourceViewer.mediaItem;
        if (!player)
            return;
        if (sourceViewer.videoItem) {
            if (root.playbackEnabled && root.autoplay)
                player.play();
            else
                player.pause();
        }
    }
    function start() {
        if (root.active && sourceViewer.loadState === "ready") {
            root._exiting = false;
            field.form();
        }
    }
    onMediaChanged: Qt.callLater(root.start)
    onActiveChanged: {
        if (active)
            Qt.callLater(root.start);
    }
    onPlaybackEnabledChanged: Qt.callLater(root.syncPlayback)
    onRemainingSecondsChanged: {
        if (root.playbackEnabled && field.phase === DsParticleMediaField.Formed && root.remainingSeconds >= 0 && root.dissolveLeadSeconds > 0 && root.remainingSeconds <= root.dissolveLeadSeconds)
            field.dissolve();
    }
    DsSettingsProxy {
        id: cfg
        target: "app_settings"
        prefix: "waffles.particleMedia"
    }
    DsMediaViewer {
        id: sourceViewer
        objectName: "particleMediaSource"
        anchors.fill: parent
        enabled: false
        media: root.media
        fillMode: Image.PreserveAspectFit
        autoPlay: root.playbackEnabled && root.autoplay
        playbackSuspended: !root.playbackEnabled
        loops: root.loop ? -1 : 1
        onMediaLoaded: {
            root.syncPlayback();
            Qt.callLater(root.start);
        }
        onMediaItemChanged: Qt.callLater(root.syncPlayback)
    }
    Binding {
        target: sourceViewer.videoItem
        property: "volume"
        value: root.volume
        when: sourceViewer.videoItem !== null
    }
    ShaderEffectSource {
        id: sourceTexture
        objectName: "particleMediaTexture"
        anchors.fill: parent
        sourceItem: sourceViewer
        hideSource: true
        live: root.visible && !root.paused && !root.playbackSuspended && (root.playbackEnabled || root._exiting)
        opacity: root.video ? 0 : field.solidOpacity
        smooth: true
        readonly property real scaleLimit: Math.min(1, 2048 / Math.max(1, width), 2048 / Math.max(1, height))
        textureSize: Qt.size(Math.max(1, Math.ceil(width * scaleLimit)), Math.max(1, Math.ceil(height * scaleLimit)))
    }
    DsParticleMediaField {
        id: field
        objectName: "particleMediaField"
        anchors.fill: parent
        sourceItem: sourceTexture
        running: root.visible && !root.paused && !root.playbackSuspended && (root._exiting || root.active) && (root.video || field.phase !== DsParticleMediaField.Formed)
        video: root.video
        particleCount: root.particleCount
        particleSize: root.particleSize
        flockStrength: root.flockStrength
        formationSeconds: cfg.getFloat("formationSeconds", 2.5)
        dissolveSeconds: cfg.getFloat("dissolveSeconds", 1.5)
        z: -1
    }
    DsContentState {
        anchors.fill: parent
        viewer: sourceViewer
    }
}

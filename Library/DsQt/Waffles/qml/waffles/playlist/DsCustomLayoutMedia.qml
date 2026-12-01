pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    required property var item
    property bool active: true
    property bool paused: false
    property bool playbackSuspended: false
    readonly property bool _playbackEnabled: root.active && !root.paused && !!root.item.autoplay

    function moveTo(rect, duration) {
        placementAnimation.stop();
        if (duration <= 0) {
            root.scale = 1;
            root.rotation = 0;
            root.x = rect.x;
            root.y = rect.y;
            root.width = rect.width;
            root.height = rect.height;
            return;
        }
        moveX.to = rect.x;
        moveY.to = rect.y;
        moveW.to = rect.width;
        moveH.to = rect.height;
        placementAnimation.durationMs = Math.max(0, duration);
        placementAnimation.start();
    }
    function dismiss(duration) {
        root.active = false;
        placementAnimation.stop();
        exitAnimation.duration = Math.max(0, duration);
        exitAnimation.start();
    }
    ParallelAnimation {
        id: placementAnimation
        property int durationMs: 0
        NumberAnimation { target: root; property: "scale"; to: 1; duration: placementAnimation.durationMs; easing.type: Easing.InOutQuad }
        NumberAnimation { target: root; property: "rotation"; to: 0; duration: placementAnimation.durationMs; easing.type: Easing.InOutQuad }
        NumberAnimation { id: moveX; target: root; property: "x"; duration: placementAnimation.durationMs; easing.type: Easing.InOutQuad }
        NumberAnimation { id: moveY; target: root; property: "y"; duration: placementAnimation.durationMs; easing.type: Easing.InOutQuad }
        NumberAnimation { id: moveW; target: root; property: "width"; duration: placementAnimation.durationMs; easing.type: Easing.InOutQuad }
        NumberAnimation { id: moveH; target: root; property: "height"; duration: placementAnimation.durationMs; easing.type: Easing.InOutQuad }
    }
    NumberAnimation {
        id: exitAnimation
        target: root
        property: "opacity"
        to: 0
        onFinished: root.destroy()
    }

    function _syncPlayback() {
        const player = mediaView.mediaItem;
        if (!player) return;
        if (root.playbackSuspended && root._playbackEnabled) return;
        if (mediaView.videoItem) {
            if (root._playbackEnabled) player.play();
            else player.pause();
        } else if ("playing" in player && "paused" in player) {
            // AnimatedImage.paused preserves its frame; playing=false would restart it.
            player.paused = !root._playbackEnabled;
            if (root._playbackEnabled) player.playing = true;
        }
    }
    on_PlaybackEnabledChanged: Qt.callLater(root._syncPlayback)

    readonly property var media: root._mediaDescriptor
    property var _mediaDescriptor: null
    function _syncMediaDescriptor() {
        const next = root.item ? root.item.media : null;
        if (JSON.stringify(root._mediaDescriptor) !== JSON.stringify(next))
            root._mediaDescriptor = next;
    }
    onItemChanged: root._syncMediaDescriptor()
    Component.onCompleted: root._syncMediaDescriptor()
    readonly property var hotspots: item && item.hotspots ? item.hotspots : []
    readonly property bool movable: !!(item && item.touchEvents)
    readonly property real cropX: media && media.crop ? media.crop[0] : 0
    readonly property real cropY: media && media.crop ? media.crop[1] : 0
    readonly property real cropW: media && media.crop ? Math.max(0.0001, media.crop[2]) : 1
    readonly property real cropH: media && media.crop ? Math.max(0.0001, media.crop[3]) : 1
    readonly property real mediaAspect: media && media.width > 0 && media.height > 0
                                        ? media.width * cropW / (media.height * cropH) : width / Math.max(1, height)
    readonly property real paintedWidth: Math.min(width, height * mediaAspect)
    readonly property real paintedHeight: paintedWidth / Math.max(0.0001, mediaAspect)
    signal contentRequested(var target)
    objectName: item ? "customMedia:" + item.uid : "customMedia"

    DsMediaViewer {
        id: mediaView
        objectName: "viewer"
        anchors.fill: parent
        media: root.media
        fillMode: Image.PreserveAspectFit
        autoPlay: root._playbackEnabled
        playbackSuspended: root.playbackSuspended
        loops: root.item.loop ? -1 : 1
        page: root.item.pageNumber || 1
        onMediaItemChanged: Qt.callLater(root._syncPlayback)
        onMediaLoaded: root._syncPlayback()
    }
    DsContentState { anchors.fill: parent; viewer: mediaView }
    Binding {
        target: mediaView.videoItem
        property: "volume"
        value: root.item.volume === undefined ? 0.5 : root.item.volume
        when: mediaView.videoItem !== null
    }

    DragHandler {
        id: drag
        objectName: "customMediaDrag"
        target: root
        enabled: root.active && root.movable
        maximumPointCount: 1
        xAxis.minimum: -root.width / 2
        xAxis.maximum: root.parent ? root.parent.width - root.width / 2 : 0
        yAxis.minimum: -root.height / 2
        yAxis.maximum: root.parent ? root.parent.height - root.height / 2 : 0
    }
    PinchHandler {
        objectName: "customMediaPinch"
        target: root
        enabled: root.active && root.movable
        minimumScale: 0.25
        maximumScale: 4
        minimumRotation: 0
        maximumRotation: 0
    }

    Item {
        id: imageArea
        objectName: "customMediaImageArea"
        anchors.centerIn: parent
        width: root.paintedWidth
        height: root.paintedHeight
        clip: true
        Repeater {
            model: root.hotspots
            Item {
                id: hotspot
                required property var modelData
                objectName: "hotspot:" + modelData.uid
                x: (modelData.x - root.cropX) / root.cropW * imageArea.width
                y: (modelData.y - root.cropY) / root.cropH * imageArea.height
                width: modelData.w / root.cropW * imageArea.width
                height: modelData.h / root.cropH * imageArea.height
                enabled: root.active
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title || qsTr("Open content")
                Accessible.onPressAction: root.contentRequested(hotspot.modelData.target)
                Keys.onReturnPressed: root.contentRequested(hotspot.modelData.target)
                Keys.onSpacePressed: root.contentRequested(hotspot.modelData.target)
                Rectangle {
                    anchors.fill: parent
                    color: tap.pressed ? "#33ffffff" : "transparent"
                    border.width: hover.hovered || hotspot.activeFocus ? 2 : 0
                    border.color: DsTheme.accent
                }
                HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                TapHandler {
                    id: tap
                    gesturePolicy: TapHandler.DragThreshold
                    onTapped: root.contentRequested(hotspot.modelData.target)
                }
            }
        }
    }
}

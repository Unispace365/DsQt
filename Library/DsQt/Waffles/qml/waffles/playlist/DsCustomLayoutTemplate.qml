pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    property var slide: null
    property Item stage: null
    property bool adjustFontSize: slide?.adjustFontSize === true
    DsSizing { id: typography; baseSizing: root.stage?.sizing ?? null }
    function authoredFontSize(size) {
        return root.adjustFontSize ? typography.offsetFontSize(size) : size;
    }
    property bool managesStageViewers: true
    property int slideChangeDuration: 500
    property bool active: true
    property bool paused: false
    property bool playbackSuspended: false
    readonly property bool _playbackEnabled: root.active && !root.paused && !root.missingFrame

    function _syncPlayback() {
        const player = background.mediaItem;
        if (!player) return;
        if (root.playbackSuspended && root._playbackEnabled) return;
        if (background.videoItem) {
            if (root._playbackEnabled) player.play();
            else player.pause();
        } else if ("playing" in player && "paused" in player) {
            // AnimatedImage.paused preserves its frame; playing=false would restart it.
            player.paused = !root._playbackEnabled;
            if (root._playbackEnabled) player.playing = true;
        }
    }
    on_PlaybackEnabledChanged: Qt.callLater(root._syncPlayback)

    // Explicit application frame selection is strict. Empty selects the closest authored aspect.
    property string frameUid: root.layout ? root.layout.frameUid || "" : ""
    readonly property var layout: slide ? slide.layout : null
    readonly property var frames: layout && layout.frames ? layout.frames : []
    readonly property var frame: {
        let best = null, distance = Infinity;
        const aspect = width / Math.max(1, height);
        for (const candidate of root.frames) {
            if (root.frameUid && candidate.uid === root.frameUid) return candidate;
            const delta = Math.abs(Math.log(aspect / (candidate.width / candidate.height)));
            if (delta < distance) { best = candidate; distance = delta; }
        }
        return root.frameUid ? null : best;
    }
    readonly property bool missingFrame: !!root.layout && !!root.frameUid && !root.frame
    property string _reportedMissingFrame: ""
    function _reportMissingFrame() {
        const key = root.missingFrame ? ((root.slide ? root.slide.uid : "") + ":" + root.frameUid) : "";
        if (key && key !== root._reportedMissingFrame)
            console.warn("[DsCustomLayoutTemplate] No authored content for frame", root.frameUid,
                         "on slide", root.slide ? root.slide.uid : "");
        root._reportedMissingFrame = key;
    }
    onMissingFrameChanged: Qt.callLater(root._reportMissingFrame)
    onFrameUidChanged: Qt.callLater(root._reportMissingFrame)
    onSlideChanged: {
        Qt.callLater(root._reportMissingFrame);
        Qt.callLater(root._syncMedia);
    }
    property var _mediaItems: []
    property bool _changingSlide: false
    property bool _ready: false
    signal slideChangeFinished()
    function beginSlideChange() {
        changeFinished.stop();
        root._changingSlide = true;
    }
    Timer {
        id: changeFinished
        onTriggered: {
            root._changingSlide = false;
            root.slideChangeFinished();
        }
    }
    function _mediaKey(media) {
        return media && media.filepath ? JSON.stringify([String(media.filepath), media.type || ""]) : "";
    }
    function _syncMedia() {
        if (!root._ready) return;
        const entries = root.frame ? root.frame.items : [];
        const duration = root._changingSlide || root.stage ? root.slideChangeDuration : 0;
        const floating = root.managesStageViewers && root.active && root.stage && typeof root.stage.syncSlideViewers === "function"
            ? root.stage.syncSlideViewers(entries, canvas, duration) : [];
        const available = root._mediaItems.slice();
        const next = [];
        for (let i = 0; i < entries.length; ++i) {
            if (floating.indexOf(i) >= 0) continue;
            const entry = entries[i];
            const key = root._mediaKey(entry.media);
            const found = available.findIndex(viewer => viewer && key && root._mediaKey(viewer.item.media) === key);
            let viewer = found >= 0 ? available.splice(found, 1)[0] : null;
            const rect = Qt.rect(entry.x * canvas.width, entry.y * canvas.height,
                                 entry.w * canvas.width, entry.h * canvas.height);
            if (viewer) {
                viewer.item = entry;
                viewer.moveTo(rect, duration);
            } else {
                viewer = mediaComponent.createObject(canvas, {item: entry,
                    x: rect.x, y: rect.y, width: rect.width, height: rect.height});
                if (!viewer) {
                    console.warn("[DsCustomLayoutTemplate] Failed to create media", entry.uid);
                    continue;
                }
            }
            viewer.z = i;
            next.push(viewer);
        }
        root._mediaItems = next;
        for (const viewer of available)
            if (viewer) viewer.dismiss(duration);
        if (root._changingSlide) {
            changeFinished.interval = Math.max(1, duration);
            changeFinished.restart();
        }
    }
    onFrameChanged: Qt.callLater(root._syncMedia)
    onStageChanged: Qt.callLater(root._syncMedia)
    Component.onCompleted: {
        root._ready = true;
        root._syncMedia();
    }
    Component {
        id: mediaComponent
        DsCustomLayoutMedia {
            active: root.active && !root.missingFrame
            paused: root.paused
            playbackSuspended: root.playbackSuspended
            onContentRequested: target => root.contentRequested(target)
        }
    }
    readonly property bool hasBackground: !!(layout && layout.background && layout.background.filepath)
    signal contentRequested(var target)

    DsContentState {
        anchors.fill: parent
        visible: root.missingFrame
        title: qsTr("Layout unavailable")
        message: qsTr("This content has no layout for this display.")
    }

    Item {
        id: canvas
        objectName: "customLayoutCanvas"
        visible: !root.missingFrame
        anchors.centerIn: parent
        width: root.frame ? Math.min(root.width, root.height * root.frame.width / root.frame.height) : root.width
        height: root.frame ? width * root.frame.height / root.frame.width : root.height
        clip: true

        DsMediaViewer {
            id: background
            playbackSuspended: root.playbackSuspended
            objectName: "background"
            anchors.fill: parent
            media: root.hasBackground ? root.layout.background : null
            visible: root.hasBackground
            fillMode: Image.PreserveAspectCrop
            autoPlay: root._playbackEnabled
            loops: -1
            onMediaItemChanged: Qt.callLater(root._syncPlayback)
            onMediaLoaded: root._syncPlayback()
        }
        DsContentState {
            anchors.fill: parent
            viewer: background
            visible: root.hasBackground && contentState !== "ready"
        }
        Binding {
            target: background.videoItem
            property: "volume"
            value: 0
            when: background.videoItem !== null
        }

        Column {
            objectName: "customLayoutHeader"
            visible: !root.hasBackground
            x: canvas.width * 0.045
            y: canvas.height * 0.05
            width: canvas.width * 0.85
            spacing: canvas.height * 0.008
            Text {
                width: parent.width
                text: root.layout ? root.layout.tagline : ""
                visible: text.length > 0
                font.family: "Roboto"
                font.pixelSize: root.authoredFontSize(Math.max(12, canvas.height * 0.021))
                font.letterSpacing: 2
                color: DsTheme.accent
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Text {
                width: parent.width
                text: root.layout ? root.layout.headline : ""
                font.family: "Roboto"
                font.pixelSize: root.authoredFontSize(Math.max(22, canvas.height * 0.057))
                font.weight: Font.Medium
                color: DsTheme.surfaceText
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
            Text {
                width: parent.width
                text: root.layout ? root.layout.subHeadline : ""
                visible: text.length > 0
                font.family: "Roboto"
                font.pixelSize: root.authoredFontSize(Math.max(14, canvas.height * 0.025))
                color: DsTheme.surfaceText
                textFormat: Text.PlainText
                wrapMode: Text.Wrap
            }
        }

        onWidthChanged: root._syncMedia()
        onHeightChanged: root._syncMedia()
    }
}

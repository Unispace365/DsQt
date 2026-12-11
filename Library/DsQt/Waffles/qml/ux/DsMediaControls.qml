pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import QtMultimedia
import Dsqt.Core
import Dsqt.Waffles

// Per-media-type controls (video/audio, pdf, web; image has none). Reused in two places:
//   - docked at the viewer's bottom-inner edge (windowed), drawing its own glass pill (chrome)
//   - inside the fullscreen controller bar (chrome off)
// Excludes fullscreen/close (those are the viewer's corner buttons / the fullscreen controller).
DsControlSet {
    id: mc
    edge: DsControlSet.Edge.BottomInner
    // Draw the standalone glass pill (windowed). Turned off when embedded in the fullscreen bar.
    property bool chrome: true

    readonly property var    viewer: signalObject
    readonly property var    mv:     viewer ? viewer.mediaViewer : null
    readonly property string mtype:  mv ? mv.mediaType : ""
    readonly property var    item:   mv ? mv.mediaItem : null
    readonly property bool   hasControls: mtype === "video" || mtype === "pdf" || mtype === "web"

    // Sized to Figma's pill spec (37 px tall). Parent Layouts (the FS controller's RowLayout)
    // can override with Layout.fillHeight; nothing else hardcodes the height.
    implicitHeight: Math.max(mc.metric("mediaControlsHeight", 37),
        (controlRow.item ? controlRow.item.implicitHeight : 0) + mc.metric("mediaVerticalPadding", 13))
    readonly property real minimumContentWidth: controlRow.item ? controlRow.item.minimumWidth : 0
    // Visible only when the media type has controls and not faded out (so it doesn't take input
    // while hidden). In the fullscreen bar its opacity is forced to 1 and the whole bar fades.
    visible: hasControls && opacity > 0

    // Media and window icons are bundled in the Waffles QRC for every consumer.
    function media(n) { return "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/media/" + n }
    function win(n)   { return "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/window/" + n }

    // Figma pill widths per type. Used only in `chrome:true` (windowed) mode; when embedded in
    // the fullscreen controller (`chrome:false`) the pill fills its parent layout width.
    readonly property int _pillWidthForType: (mtype === "video") ? mc.metric("videoControlsWidth", 356)
                                            : (mtype === "pdf")   ? mc.metric("pdfControlsWidth", 268)
                                            : (mtype === "web")   ? mc.metric("webControlsWidth", 172)
                                            : 0
    // Notify the host (viewer / fullscreen controller) that the user is interacting, so the
    // controls' idle auto-hide is reset.
    function poke()   { mc.interacted() }

    // Mouse over the controls keeps them awake.
    HoverHandler { onPointChanged: mc.poke() }

    component MediaButton: DsCtrlIcon {
        id: button
        property string actionName
        objectName: "media" + actionName + "Button"
        iconSize: mc.metric(actionName + "IconSize", mc.metricValue("mediaIconSize", 16))
        implicitWidth: Math.max(mc.metric(actionName + "ButtonSize", mc.metricValue("mediaButtonSize", 24)),
            mc.metric("mediaMinimumButtonSize", 24), iconSize)
        implicitHeight: implicitWidth
        Layout.minimumWidth: implicitWidth
        Layout.minimumHeight: implicitHeight
        Layout.preferredWidth: implicitWidth
        Layout.preferredHeight: implicitHeight
        Layout.alignment: Qt.AlignVCenter
    }
    component MediaSlider: Slider {
        padding: mc.metric("mediaSliderPadding", 6)
        implicitHeight: Math.max(mc.metric("mediaSliderHeight", 24), mc.metric("sliderHandleSize", 12) + 2 * padding)
        Layout.minimumHeight: implicitHeight
        Layout.minimumWidth: Math.max(mc.metric("scrubberMinimumWidth", 24), mc.metric("sliderHandleSize", 12) + 2 * padding)
    }

    // Slider track/handle styling shared by the scrubber / page / volume sliders. Per Figma the
    // active fill is white (surfaceText), NOT accent — only the loop icon uses accent (when on).
    component Track: Rectangle {
        property Slider slider
        x: slider.leftPadding
        y: slider.topPadding + slider.availableHeight / 2 - height / 2
        width: slider.availableWidth
        height: mc.metric("sliderTrackHeight", 4)
        radius: height / 2
        color: DsTheme.track
        Rectangle { width: slider.visualPosition * parent.width; height: parent.height; radius: height / 2; color: DsTheme.surfaceText }
    }
    component Handle: Rectangle {
        property Slider slider
        x: slider.leftPadding + slider.visualPosition * (slider.availableWidth - width)
        y: slider.topPadding + slider.availableHeight / 2 - height / 2
        width: mc.metric("sliderHandleSize", 12); height: width; radius: width / 2; color: DsTheme.surfaceText
    }

    // Pill — per-type Figma width when standalone, fills the parent when embedded in the FS bar.
    Flickable {
        id: viewport
        objectName: "mediaControlsViewport"
        anchors.fill: parent
        contentWidth: Math.max(width, pill.width)
        contentHeight: height
        clip: true
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds

        Item {
            id: pill
            height: parent ? parent.height : mc.dp(37)
            width: mc.chrome ? Math.max(mc._pillWidthForType,
                mc.minimumContentWidth + 2 * mc.metric("mediaHorizontalPadding", 12)) : Math.max(mc.width, mc.minimumContentWidth)
            x: Math.max(0, (viewport.width - width) / 2)

            DsGlassBackground {
                anchors.fill: parent
                visible: mc.chrome
                fallbackColor: DsTheme.scrim
                borderColor: DsTheme.stroke
                borderWidth: DsTheme.glassBorderWidth
                topLeftRadius: mc.dp(20)
                topRightRadius: mc.dp(20)
                bottomLeftRadius: mc.dp(20)
                bottomRightRadius: mc.dp(20)
            }

            Loader {
                id: controlRow
                anchors.fill: parent
                anchors.leftMargin: mc.chrome ? mc.metric("mediaHorizontalPadding", 12) : 0
                anchors.rightMargin: mc.chrome ? mc.metric("mediaHorizontalPadding", 12) : 0
                sourceComponent: mc.mtype === "video" ? videoComp
                               : mc.mtype === "pdf"   ? pdfComp
                               : mc.mtype === "web"   ? webComp : null
            }
        }
    }

    // VIDEO / AUDIO
    Component {
        id: videoComp
        RowLayout {
            readonly property real minimumWidth: playButton.implicitWidth + loopButton.implicitWidth
                + muteButton.implicitWidth + scrub.Layout.minimumWidth + vol.Layout.minimumWidth + 4 * spacing
            spacing: mc.metric("mediaSpacing", 8)
            MediaButton {
                id: playButton
                actionName: "play"
                iconName: (mc.item && mc.item.playbackState === MediaPlayer.PlayingState) ? mc.media("pause.svg") : mc.media("play.svg")
                onClicked: {
                    mc.poke();
                    if (!mc.item) return;
                    if (mc.item.playbackState === MediaPlayer.PlayingState) mc.item.pause(); else mc.item.play();
                }
            }
            MediaSlider {
                id: scrub
                Layout.fillWidth: true; Layout.alignment: Qt.AlignVCenter
                from: 0; to: (mc.item && mc.item.duration > 0) ? mc.item.duration : 1
                onMoved: { mc.poke(); if (mc.item && mc.item.seekable) mc.item.position = value }
                onPressedChanged: mc.poke()
                Connections { target: mc.item; enabled: mc.item !== null; function onPositionChanged() { if (!scrub.pressed) scrub.value = mc.item.position } }
                background: Track { slider: scrub }
                handle: Handle { slider: scrub }
            }
            MediaButton {
                id: loopButton
                actionName: "loop"
                iconName: mc.media("loop.svg")
                active: mc.item && mc.item.loops === MediaPlayer.Infinite
                onClicked: { mc.poke(); if (mc.item) mc.item.loops = (mc.item.loops === MediaPlayer.Infinite ? 1 : MediaPlayer.Infinite) }
            }
            MediaButton {
                id: muteButton
                actionName: "mute"
                iconName: mc.media("volume.svg")
                active: mc.item && mc.item.muted
                onClicked: { mc.poke(); if (mc.item) mc.item.muted = !mc.item.muted }
            }
            MediaSlider {
                id: vol
                Layout.preferredWidth: mc.metric("volumeSliderWidth", 80); Layout.minimumWidth: Layout.preferredWidth; Layout.alignment: Qt.AlignVCenter
                from: 0; to: 1; value: mc.item ? mc.item.volume : 1
                onMoved: { mc.poke(); if (mc.item) mc.item.volume = value }
                onPressedChanged: mc.poke()
                background: Track { slider: vol }
                handle: Handle { slider: vol }
            }
        }
    }

    // PDF
    Component {
        id: pdfComp
        RowLayout {
            readonly property real minimumWidth: pageCounter.Layout.minimumWidth + pdfBack.implicitWidth
                + pageSlider.Layout.minimumWidth + pdfNext.implicitWidth + pdfReset.implicitWidth + pdfLock.implicitWidth + 5 * spacing
            spacing: mc.metric("mediaSpacing", 8)
            Text {
                id: pageCounter
                objectName: "mediaPageCounter"
                Layout.preferredWidth: Math.max(mc.metric("pageCountWidth", 48), implicitWidth); Layout.minimumWidth: Layout.preferredWidth; Layout.alignment: Qt.AlignVCenter
                text: mc.item ? ((mc.item.currentPage + 1) + "/" + mc.item.pageCount) : "0/0"
                color: DsTheme.surfaceText
                font.family: "Roboto"; font.pixelSize: mc.fontMetric("pageCountFontSize", 12); font.letterSpacing: 0.6
                horizontalAlignment: Text.AlignHCenter
            }
            MediaButton {
                id: pdfBack
                actionName: "previousPage"
                iconName: mc.media("arrow_left.svg")
                enabled: mc.item && mc.item.currentPage > 0
                onClicked: { mc.poke(); if (mc.item) mc.item.goToPage(mc.item.currentPage - 1) }
            }
            MediaSlider {
                id: pageSlider
                Layout.fillWidth: true; Layout.alignment: Qt.AlignVCenter
                from: 0; to: (mc.item && mc.item.pageCount > 1) ? mc.item.pageCount - 1 : 0
                stepSize: 1; snapMode: Slider.SnapAlways
                onMoved: { mc.poke(); if (mc.item) mc.item.goToPage(Math.round(value)) }
                onPressedChanged: mc.poke()
                Connections { target: mc.item; enabled: mc.item !== null; function onCurrentPageChanged() { if (!pageSlider.pressed) pageSlider.value = mc.item.currentPage } }
                background: Track { slider: pageSlider }
                handle: Handle { slider: pageSlider }
            }
            MediaButton {
                id: pdfNext
                actionName: "nextPage"
                iconName: mc.media("arrow_right.svg")
                enabled: mc.item && mc.item.currentPage < mc.item.pageCount - 1
                onClicked: { mc.poke(); if (mc.item) mc.item.goToPage(mc.item.currentPage + 1) }
            }
            MediaButton {
                actionName: "resetPdf"
                id: pdfReset
                objectName: "pdfResetControl"
                iconName: mc.media("reload.svg")
                enabled: mc.item && mc.item.pageCount > 0
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Reset PDF view")
                Accessible.onPressAction: pdfReset.clicked()
                Keys.onReturnPressed: pdfReset.clicked()
                Keys.onSpacePressed: pdfReset.clicked()
                HoverHandler { id: resetHover }
                ToolTip.visible: resetHover.hovered || pdfReset.activeFocus
                ToolTip.text: qsTr("Reset PDF view")
                onClicked: { mc.poke(); if (mc.item) mc.item.resetView() }
            }
            MediaButton {
                id: pdfLock
                actionName: "lockPdf"
                iconName: (mc.viewer && mc.viewer.contentLocked) ? mc.win("locked.svg") : mc.win("lock.svg")
                active: mc.viewer && mc.viewer.contentLocked
                onClicked: { mc.poke(); if (mc.viewer) mc.viewer.contentLocked = !mc.viewer.contentLocked }
            }
        }
    }

    // WEB
    Component {
        id: webComp
        RowLayout {
            readonly property real minimumWidth: webKeyboard.implicitWidth + webBack.implicitWidth
                + webForward.implicitWidth + webReload.implicitWidth + webLock.implicitWidth + 5 * spacing
            spacing: mc.metric("mediaSpacing", 8)
            MediaButton {
                id: webKeyboard
                actionName: "keyboard"
                iconName: mc.media("keyboard.svg")
                // Toggle the stage's floating virtual keyboard (for typing into web inputs).
                readonly property var _stage: mc.viewer ? mc.viewer.stage : null
                active: _stage ? _stage.floatingKeyboardShown : false
                onClicked: { mc.poke(); if (_stage) _stage.floatingKeyboardShown = !_stage.floatingKeyboardShown; }
            }
            MediaButton {
                id: webBack
                actionName: "back"
                iconName: mc.media("arrow_left.svg")
                enabled: mc.item && mc.item.canGoBack
                onClicked: { mc.poke(); if (mc.item) mc.item.goBack() }
            }
            MediaButton {
                id: webForward
                actionName: "forward"
                iconName: mc.media("arrow_right.svg")
                enabled: mc.item && mc.item.canGoForward
                onClicked: { mc.poke(); if (mc.item) mc.item.goForward() }
            }
            MediaButton {
                id: webReload
                actionName: "reload"
                iconName: mc.media("reload.svg")
                onClicked: { mc.poke(); if (mc.item) mc.item.reload() }
            }
            Item { Layout.fillWidth: true }
            MediaButton {
                id: webLock
                actionName: "lockWeb"
                iconName: (mc.viewer && mc.viewer.contentLocked) ? mc.win("locked.svg") : mc.win("lock.svg")
                active: mc.viewer && mc.viewer.contentLocked
                onClicked: { mc.poke(); if (mc.viewer) mc.viewer.contentLocked = !mc.viewer.contentLocked }
            }
        }
    }
}

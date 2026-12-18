pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    property var slide: null
    property bool active: true
    property bool paused: false
    property bool playbackSuspended: false
    property Item stage: null
    property bool adjustFontSize: slide?.adjustFontSize === true
    DsSizing { id: typography; baseSizing: root.stage?.sizing ?? null }
    function authoredFontSize(size) {
        return root.adjustFontSize ? typography.offsetFontSize(size) : size;
    }
    property bool headerVisible: true
    property real headerZ: 0
    property real headerLeft: root.width * .04
    property real headerTop: root.height * .045
    property real headerWidth: root.width * .88
    property real headerSpacing: 30 * root.unit
    property real headlinePixelSize: 130 * root.unit
    property int headlineWeight: Font.Light
    property real headlineHeight: headline.implicitHeight
    property real subheadlinePixelSize: 46 * root.unit
    property real contentLeft: root.width * .04
    property real contentTop: root.headerVisible ? Math.max(root.height * .23, header.y + header.height + 50 * root.unit) : root.height * .04
    property real contentWidth: root.width * .92
    property real contentBottom: root.height * .05
    readonly property var record: slide && slide.record ? slide.record : ({})
    readonly property var templateData: slide && slide.templateData ? slide.templateData : ({})
    readonly property var items: templateData.items || []
    readonly property real unit: Math.max(.35, height / 2160) * DsTheme.uiScale
    readonly property string fontFamily: cfg.getString("fontFamily", "Roboto")
    readonly property bool playbackEnabled: active && !paused && !playbackSuspended
    default property alias contentData: area.data
    readonly property alias contentArea: area
    signal contentRequested(var target)
    signal mediaRequested(var item, var placement)
    function openMedia(item, placement) {
        if (root.active && item && item.media)
            root.mediaRequested(item, placement || ({}));
    }
    DsSettingsProxy {
        id: cfg
        target: "app_settings"
        prefix: "waffles.templates"
    }
    HoverHandler {
        blocking: true
        enabled: root.active
    }
    MouseArea {
        anchors.fill: parent
        enabled: root.active
        acceptedButtons: Qt.AllButtons
        hoverEnabled: true
        onWheel: wheel => {
            wheel.accepted = true;
        }
    }
    MultiPointTouchArea {
        anchors.fill: parent
        enabled: root.active
        mouseEnabled: false
        onGestureStarted: gesture => {
            if (gesture.touchPoints.length > 1)
                gesture.grab();
        }
    }
    Column {
        id: header
        z: root.headerZ
        x: root.headerLeft
        y: root.headerTop
        width: root.headerWidth
        visible: root.headerVisible
        spacing: root.headerSpacing
        Text {
            id: headline
            objectName: "templateHeadline"
            width: parent.width
            height: root.headlineHeight
            text: root.templateData.headline || root.record.headline || ""
            color: DsTheme.surfaceText
            font.family: root.fontFamily
            font.pixelSize: root.authoredFontSize(root.headlinePixelSize)
            font.weight: root.headlineWeight
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
        Text {
            width: parent.width
            objectName: "templateSubheadline"
            text: root.templateData.subHeadline || root.record.sub_headline || ""
            visible: text.length > 0
            color: DsTheme.surfaceText
            font.family: root.fontFamily
            font.pixelSize: root.authoredFontSize(root.subheadlinePixelSize)
            font.weight: Font.Medium
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
    }
    Item {
        id: area
        objectName: "templateContentArea"
        x: root.contentLeft
        width: root.contentWidth
        y: root.contentTop
        height: Math.max(1, root.height - root.contentBottom - y)
        enabled: root.active
    }
}

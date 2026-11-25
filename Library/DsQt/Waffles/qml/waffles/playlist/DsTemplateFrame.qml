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
    property bool headerVisible: true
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
        x: root.width * .04
        y: root.height * .045
        width: root.width * .88
        visible: root.headerVisible
        spacing: 30 * root.unit
        Text {
            width: parent.width
            text: root.templateData.headline || root.record.headline || ""
            color: DsTheme.surfaceText
            font.family: root.fontFamily
            font.pixelSize: 130 * root.unit
            font.weight: Font.Light
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
        Text {
            width: parent.width
            text: root.templateData.subHeadline || root.record.sub_headline || ""
            visible: text.length > 0
            color: DsTheme.surfaceText
            font.family: root.fontFamily
            font.pixelSize: 46 * root.unit
            font.weight: Font.Medium
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
    }
    Item {
        id: area
        objectName: "templateContentArea"
        x: root.width * .04
        width: root.width * .92
        y: root.headerVisible ? Math.max(root.height * .23, header.y + header.height + 50 * root.unit) : root.height * .04
        height: Math.max(1, root.height * .95 - y)
        enabled: root.active
    }
}

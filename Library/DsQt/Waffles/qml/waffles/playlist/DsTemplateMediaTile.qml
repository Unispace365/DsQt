pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import QtQuick.Controls.Basic
import Dsqt.Core
import Dsqt.Waffles

Button {
    id: root
    property var item: null
    property bool captionVisible: true
    property real unit: 1
    property string fontFamily: "Roboto"
    property var authoredFontSize: size => size
    readonly property string thumbnail: item ? item.thumbnail || "" : ""
    padding: 0
    Accessible.name: item ? item.title || qsTr("Open media") : qsTr("Open media")
    background: Item {}
    contentItem: Column {
        spacing: 22 * root.unit
        Rectangle {
            width: root.width
            height: root.captionVisible ? root.width : root.height
            radius: 55 * root.unit
            color: DsTheme.surface
            clip: true
            layer.enabled: true
            layer.smooth: true
            layer.effect: MultiEffect {
                maskEnabled: true
                maskSource: thumbnailMask
            }
            Image {
                anchors.fill: parent
                source: root.thumbnail ? Ds.env.expandUrl(root.thumbnail) : ""
                sourceSize: Qt.size(Math.ceil(width), Math.ceil(height))
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                visible: status === Image.Ready
            }
            Text {
                anchors.centerIn: parent
                visible: !root.thumbnail
                text: root.item && root.item.media ? String(root.item.media.type || "").toUpperCase() : qsTr("Media")
                color: DsTheme.surfaceText
                font.pixelSize: root.authoredFontSize(36 * root.unit)
            }
        }
        Text {
            width: root.width
            height: 115 * root.unit
            visible: root.captionVisible
            text: root.item ? root.item.title || "" : ""
            font.family: root.fontFamily
            font.pixelSize: root.authoredFontSize(32 * root.unit)
            color: DsTheme.surfaceText
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
            textFormat: Text.PlainText
        }
    }
    Item {
        id: thumbnailMask
        parent: root
        width: root.width
        height: root.captionVisible ? root.width : root.height
        visible: false
        layer.enabled: true
        Rectangle {
            anchors.fill: parent
            radius: 55 * root.unit
            color: "black"
        }
    }
}

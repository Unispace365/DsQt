pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Core
import Dsqt.Waffles

DsTemplateCard {
    id: root
    required property var item
    property real unit: 1
    property string fontFamily: "Roboto"
    property var authoredFontSize: size => size
    property bool assetsOpen: false
    signal mediaRequested(var item)
    radius: 65 * unit
    readonly property var record: item.record || ({})
    Button {
        id: cover
        x: 45 * root.unit
        y: x
        width: root.width - x * 2
        height: root.height * .44
        padding: 0
        Accessible.name: qsTr("Open %1").arg(root.item.title || qsTr("media"))
        background: Rectangle {
            color: DsTheme.surfaceVariant
            radius: 30 * root.unit
        }
        contentItem: Image {
            source: root.item.thumbnail ? Ds.env.expandUrl(root.item.thumbnail) : ""
            sourceSize: Qt.size(Math.ceil(width), Math.ceil(height))
            asynchronous: true
            fillMode: Image.PreserveAspectCrop
        }
        onClicked: root.mediaRequested(root.item)
    }
    Flickable {
        anchors.top: cover.bottom
        anchors.bottom: assets.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 45 * root.unit
        contentHeight: copy.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        Column {
            id: copy
            width: parent.width
            spacing: 12 * root.unit
            Text {
                width: parent.width
                text: root.record.headline || root.record.card_headline || ""
                font.family: root.fontFamily
                font.pixelSize: root.authoredFontSize(34 * root.unit)
                font.bold: true
                color: DsTheme.accent
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                textFormat: Text.PlainText
            }
            Text {
                width: parent.width
                text: root.record.sub_headline || ""
                font.family: root.fontFamily
                font.pixelSize: root.authoredFontSize(32 * root.unit)
                color: DsTheme.surfaceText
                wrapMode: Text.Wrap
                textFormat: Text.PlainText
            }
            Text {
                width: parent.width
                text: root.record.carousel_card_body || root.record.card_body || ""
                font.family: root.fontFamily
                font.pixelSize: root.authoredFontSize(32 * root.unit)
                color: DsTheme.surfaceText
                wrapMode: Text.Wrap
                textFormat: Text.MarkdownText
            }
        }
        ScrollBar.vertical: ScrollBar {}
    }
    Button {
        id: assets
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 35 * root.unit
        width: 85 * root.unit
        height: 75 * root.unit
        visible: !!(root.item.assets && root.item.assets.length)
        icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/assets.svg"
        icon.color: "transparent"
        background: Rectangle {
            radius: width / 2
            color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
        }
        Accessible.name: qsTr("Show supporting media")
        onClicked: root.assetsOpen = true
    }
    Loader {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: parent.height * .55
        active: root.assetsOpen
        sourceComponent: Component {
            DsTemplateAssetPanel {
                stage: root.stage
                unit: root.unit
                authoredFontSize: root.authoredFontSize
                items: root.item.assets || []
                onOpenRequested: item => root.mediaRequested(item)
                onCloseRequested: root.assetsOpen = false
            }
        }
    }
}

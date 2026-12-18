pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Core
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    property int mediaIndex: 0
    property int textIndex: 0
    readonly property var mediaItems: templateData.mediaItems || []
    readonly property var cards: templateData.cards || []
    readonly property var currentMedia: mediaItems[Math.min(mediaIndex, mediaItems.length - 1)] || null
    readonly property var currentText: cards[Math.min(textIndex, cards.length - 1)] || ({
            record: {}
        })
    onSlideChanged: {
        mediaIndex = 0;
        textIndex = 0;
    }
    Item {
        id: mediaPanel
        width: parent.width * .54
        height: parent.height * .85
        anchors.verticalCenter: parent.verticalCenter
        DsMediaViewer {
            id: viewer
            anchors.fill: parent
            media: root.currentMedia ? root.currentMedia.media : null
            fillMode: root.currentMedia && root.currentMedia.record.display_mode === "fill" ? Image.PreserveAspectCrop : Image.PreserveAspectFit
            autoPlay: root.playbackEnabled
            playbackSuspended: !root.playbackEnabled
        }
        DsContentState {
            anchors.fill: parent
            viewer: viewer
        }
        MouseArea {
            anchors.fill: parent
            enabled: root.active
            onClicked: root.openMedia(root.currentMedia)
        }
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.bottom
            width: 192 * root.unit
            height: 34 * root.unit
            visible: root.mediaItems.length > 1
            Image {
                anchors.fill: parent
                source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/previous.svg"
                fillMode: Image.PreserveAspectFit
            }
            Button {
                anchors.right: parent.horizontalCenter
                width: parent.width / 2
                height: Math.max(parent.height, 80 * root.unit)
                anchors.verticalCenter: parent.verticalCenter
                background: Item {}
                contentItem: Item {}
                Accessible.name: qsTr("Previous case study media")
                onClicked: root.mediaIndex = (root.mediaIndex + root.mediaItems.length - 1) % root.mediaItems.length
            }
            Button {
                anchors.left: parent.horizontalCenter
                width: parent.width / 2
                height: Math.max(parent.height, 80 * root.unit)
                anchors.verticalCenter: parent.verticalCenter
                background: Item {}
                contentItem: Item {}
                Accessible.name: qsTr("Next case study media")
                onClicked: root.mediaIndex = (root.mediaIndex + 1) % root.mediaItems.length
            }
        }
    }
    DsTemplateCard {
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * .42
        height: parent.height * .94
        stage: root.stage
        radius: 60 * root.unit
        Flickable {
            anchors.fill: parent
            anchors.margins: 80 * root.unit
            anchors.bottomMargin: root.cards.length > 1 ? 150 * root.unit : 80 * root.unit
            clip: true
            contentHeight: copy.height
            boundsBehavior: Flickable.StopAtBounds
            Column {
                id: copy
                width: parent.width
                spacing: 65 * root.unit
                Text {
                    width: parent.width
                    text: root.currentText.record.headline || ""
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(62 * root.unit)
                    font.weight: Font.Light
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: DsTheme.surfaceText
                }
                Text {
                    width: parent.width
                    text: root.currentText.record.sub_headline || ""
                    visible: text.length > 0
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(38 * root.unit)
                    wrapMode: Text.Wrap
                    textFormat: Text.PlainText
                    color: DsTheme.surfaceText
                }
                Text {
                    width: parent.width
                    text: root.currentText.record.body_text || ""
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(38 * root.unit)
                    wrapMode: Text.Wrap
                    textFormat: Text.MarkdownText
                    color: DsTheme.surfaceText
                }
            }
            ScrollBar.vertical: ScrollBar {}
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 25 * root.unit
            visible: root.cards.length > 1
            Button {
                icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/media/arrow_left.svg"
                icon.color: "transparent"
                Accessible.name: qsTr("Previous text panel")
                onClicked: root.textIndex = (root.textIndex + root.cards.length - 1) % root.cards.length
            }
            Button {
                icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/media/arrow_right.svg"
                icon.color: "transparent"
                Accessible.name: qsTr("Next text panel")
                onClicked: root.textIndex = (root.textIndex + 1) % root.cards.length
            }
        }
    }
}

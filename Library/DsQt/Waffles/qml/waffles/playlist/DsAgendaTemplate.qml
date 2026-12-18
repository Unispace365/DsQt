pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    property var _assetItems: []
    ListView {
        id: list
        anchors.fill: parent
        clip: true
        orientation: ListView.Horizontal
        spacing: 90 * root.unit
        model: root.items
        readonly property real cardWidth: Math.min(width / 2, Math.max(650 * root.unit, (width - 3 * spacing) / 4))
        leftMargin: Math.max(0, (width - count * cardWidth - Math.max(0, count - 1) * spacing) / 2)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: ScrollBar {}
        delegate: DsTemplateCard {
            id: card
            required property var modelData
            readonly property var record: modelData.record || ({})
            width: list.cardWidth
            height: list.height * .95
            stage: root.stage
            radius: 60 * root.unit
            Text {
                id: timeLabel
                x: 45 * root.unit
                y: 65 * root.unit
                width: card.width - x * 2
                text: card.record.time_label || ""
                textFormat: Text.PlainText
                font.family: root.fontFamily
                font.pixelSize: root.authoredFontSize(64 * root.unit)
                font.weight: Font.Light
                color: DsTheme.surfaceText
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
            }
            Text {
                id: title
                anchors.top: timeLabel.bottom
                anchors.topMargin: 90 * root.unit
                x: 50 * root.unit
                width: card.width - x * 2
                text: card.record.headline || ""
                textFormat: Text.PlainText
                font.family: root.fontFamily
                font.pixelSize: root.authoredFontSize(62 * root.unit)
                color: DsTheme.surfaceText
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.Wrap
                maximumLineCount: 4
                elide: Text.ElideRight
            }
            Flickable {
                anchors.top: title.bottom
                anchors.bottom: buttons.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 55 * root.unit
                anchors.topMargin: 70 * root.unit
                contentHeight: copy.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: copy
                    width: parent.width
                    spacing: 30 * root.unit
                    Text {
                        width: parent.width
                        text: card.record.location || ""
                        textFormat: Text.PlainText
                        font.family: root.fontFamily
                        font.pixelSize: root.authoredFontSize(32 * root.unit)
                        font.weight: Font.Light
                        color: DsTheme.surfaceText
                        wrapMode: Text.Wrap
                    }
                    Text {
                        width: parent.width
                        text: card.record.body_text || ""
                        textFormat: Text.MarkdownText
                        font.family: root.fontFamily
                        font.pixelSize: root.authoredFontSize(32 * root.unit)
                        color: DsTheme.surfaceText
                        wrapMode: Text.Wrap
                    }
                }
                ScrollBar.vertical: ScrollBar {}
            }
            Row {
                id: buttons
                anchors.left: parent.left
                anchors.bottom: parent.bottom
                anchors.margins: 35 * root.unit
                spacing: 20 * root.unit
                height: 80 * root.unit
                Button {
                    width: 80 * root.unit
                    height: width
                    icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/assets.svg"
                    icon.color: "transparent"
                    background: Rectangle {
                        radius: width / 2
                        color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
                    }
                    Accessible.name: qsTr("Show agenda media")
                    visible: !!(card.modelData.assets && card.modelData.assets.length)
                    onClicked: root._assetItems = card.modelData.assets
                }
                Button {
                    width: 80 * root.unit
                    height: width
                    icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/link.svg"
                    icon.color: "transparent"
                    background: Rectangle {
                        radius: width / 2
                        color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
                    }
                    Accessible.name: qsTr("Open agenda destination")
                    visible: !!card.modelData.destination
                    onClicked: root.contentRequested(card.modelData.destination)
                }
            }
        }
    }
    Loader {
        anchors.centerIn: parent
        width: Math.min(parent.width * .7, 1200 * root.unit)
        height: Math.min(parent.height * .8, width * .85)
        active: root._assetItems.length > 0
        sourceComponent: Component {
            DsTemplateAssetPanel {
                stage: root.stage
                unit: root.unit
                authoredFontSize: root.authoredFontSize
                items: root._assetItems
                onOpenRequested: item => root.openMedia(item)
                onCloseRequested: root._assetItems = []
            }
        }
    }
}

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateCard {
    id: root
    property var items: []
    property real unit: 1
    property var authoredFontSize: size => size
    signal openRequested(var item)
    signal closeRequested
    radius: 55 * unit
    GridView {
        id: grid
        anchors.fill: parent
        anchors.margins: 45 * root.unit
        anchors.bottomMargin: 110 * root.unit
        clip: true
        cellWidth: width / 3
        cellHeight: cellWidth
        model: root.items
        ScrollBar.vertical: ScrollBar {}
        delegate: DsTemplateMediaTile {
            required property var modelData
            width: grid.cellWidth - 18 * root.unit
            height: width
            item: modelData
            unit: root.unit
            authoredFontSize: root.authoredFontSize
            captionVisible: false
            onClicked: root.openRequested(modelData)
        }
    }
    Button {
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.margins: 30 * root.unit
        icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/close.svg"
        icon.color: "transparent"
        background: Rectangle {
            radius: width / 2
            color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
        }
        Accessible.name: qsTr("Close media assets")
        width: 80 * root.unit
        height: width
        onClicked: root.closeRequested()
    }
}

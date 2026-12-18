pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    GridView {
        id: grid
        anchors.fill: parent
        clip: true
        readonly property int columns: Math.min(6, Math.max(1, root.items.length))
        cellWidth: width / columns
        cellHeight: Math.min(cellWidth, height * .48) + 145 * root.unit
        model: root.items
        ScrollBar.vertical: ScrollBar {}
        delegate: DsTemplateMediaTile {
            required property var modelData
            width: Math.min(grid.cellWidth - 65 * root.unit, grid.cellHeight - 145 * root.unit)
            height: width + 145 * root.unit
            x: (grid.cellWidth - width) / 2
            item: modelData
            unit: root.unit
            fontFamily: root.fontFamily
            authoredFontSize: root.authoredFontSize
            onClicked: root.openMedia(modelData)
        }
    }
}

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    ListView {
        id: list
        anchors.fill: parent
        orientation: ListView.Horizontal
        spacing: 65 * root.unit
        clip: true
        readonly property real cardHeight: Math.min(height * .92, width * .34)
        readonly property real cardWidth: cardHeight * .71
        readonly property real totalWidth: count * cardWidth + Math.max(0, count - 1) * spacing
        leftMargin: Math.max(0, (width - totalWidth) / 2)
        model: root.items
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: ScrollBar {}
        delegate: DsBaseballCard {
            required property var modelData
            width: list.cardWidth
            height: list.cardHeight
            item: modelData
            stage: root.stage
            unit: root.unit
            fontFamily: root.fontFamily
            authoredFontSize: root.authoredFontSize
            onMediaRequested: item => root.openMedia(item)
        }
    }
}

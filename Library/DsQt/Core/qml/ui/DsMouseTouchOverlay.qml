pragma ComponentBehavior: Bound
import QtQuick

Item {
    id: root
    property var points: []
    Accessible.ignored: true

    Repeater {
        model: root.points.length
        Rectangle {
            id: marker
            required property int index
            readonly property point scenePosition: root.points[index] ?? Qt.point(0, 0)
            readonly property point center: root.mapFromItem(null, scenePosition)
            objectName: "mouseTouchPoint" + marker.index
            x: marker.center.x - width / 2
            y: marker.center.y - height / 2
            width: 30
            height: 30
            radius: width / 2
            color: "#B0142430"
            border.width: 2
            border.color: "#35D5FF"
            Accessible.ignored: true

            Text {
                anchors.centerIn: parent
                text: marker.index + 1
                color: "white"
                font.pixelSize: 13
                font.weight: Font.DemiBold
                Accessible.ignored: true
            }
        }
    }
}

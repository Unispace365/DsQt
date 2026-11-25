pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    property string openedCollection: ""
    function toggleCollection(item, index) {
        if (!item || !item.assets)
            return;
        if (root.openedCollection === item.uid) {
            root.mediaRequested(null, {
                closeGroup: item.uid
            });
            root.openedCollection = "";
            return;
        }
        if (root.openedCollection)
            root.mediaRequested(null, { closeGroup: root.openedCollection });
        root.openedCollection = item.uid;
        const assets = item.assets;
        for (let i = 0; i < assets.length; ++i) {
            const angle = (i / Math.max(1, assets.length)) * Math.PI * 2;
            root.openMedia(assets[i], {
                collectionUid: item.uid,
                x: root.width * (.34 + .18 * Math.cos(angle)),
                y: root.height * (.4 + .17 * Math.sin(angle)),
                viewerWidth: Math.min(root.width * .25, 1000 * root.unit),
                viewerHeight: Math.min(root.height * .3, 650 * root.unit)
            });
        }
    }
    ListView {
        id: list
        anchors.fill: parent
        orientation: ListView.Horizontal
        clip: true
        spacing: 180 * root.unit
        model: root.items
        readonly property real cell: Math.min(height * .55, width * .23)
        leftMargin: Math.max(0, (width - count * cell - Math.max(0, count - 1) * spacing) / 2)
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.horizontal: ScrollBar {}
        delegate: Item {
            id: collection
            required property var modelData
            required property int index
            width: list.cell
            height: list.height
            Repeater {
                model: (collection.modelData.assets || []).slice(1, 3)
                DsTemplateMediaTile {
                    required property var modelData
                    required property int index
                    x: (35 - index * 20) * root.unit
                    y: (70 + index * 25) * root.unit
                    width: collection.width * .9
                    height: width
                    item: modelData
                    unit: root.unit
                    captionVisible: false
                    enabled: false
                    rotation: index ? -4 : 5
                }
            }
            DsTemplateMediaTile {
                y: 120 * root.unit
                width: parent.width * .9
                height: width + 160 * root.unit
                item: collection.modelData
                unit: root.unit
                fontFamily: root.fontFamily
                onClicked: root.toggleCollection(collection.modelData, collection.index)
            }
            Button {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 25 * root.unit
                visible: root.openedCollection === collection.modelData.uid
                width: 80 * root.unit
                height: width
                icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/close.svg"
                icon.color: "transparent"
                background: Rectangle {
                    radius: width / 2
                    color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
                }
                Accessible.name: qsTr("Close collection media")
                onClicked: root.toggleCollection(collection.modelData, collection.index)
            }
        }
    }
}

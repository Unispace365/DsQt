pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Core
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    readonly property real collectionScale: Math.min(root.width / 3840, root.height / 2160) * DsTheme.uiScale
    property string openedCollection: ""
    property int openedIndex: -1
    property int expansionDuration: 350
    property real _closedContentX: 0
    headerZ: 1
    headerLeft: 124 * collectionScale
    headerTop: 103 * collectionScale
    headerWidth: root.width - 2 * root.headerLeft
    headerSpacing: 37 * collectionScale
    headlinePixelSize: 140 * collectionScale
    headlineWeight: Font.Thin
    headlineHeight: 169 * collectionScale
    subheadlinePixelSize: 50 * collectionScale
    contentLeft: 0
    contentTop: 0
    contentWidth: width
    contentBottom: 0

    function closeCollection() {
        if (!root.openedCollection) return;
        root.mediaRequested(null, {closeGroup: root.openedCollection});
        root.openedCollection = "";
        root.openedIndex = -1;
        scrollSelection.stop();
        const end = Math.max(-list.leftMargin,
            root.items.length * (627 + 167) * root.collectionScale - 167 * root.collectionScale
            - list.width + list.rightMargin);
        scrollSelection.to = Math.max(-list.leftMargin, Math.min(end, root._closedContentX));
        scrollSelection.start();
    }
    function toggleCollection(item, index) {
        if (!root.active || !item || !item.assets) return;
        if (root.openedCollection === item.uid) {
            root.closeCollection();
            return;
        }
        if (root.openedCollection)
            root.mediaRequested(null, {closeGroup: root.openedCollection});
        else root._closedContentX = list.contentX;
        root.openedCollection = item.uid;
        root.openedIndex = index;
        scrollSelection.stop();
        scrollSelection.to = index * (627 + 167) * root.collectionScale - list.leftMargin;
        scrollSelection.start();
    }
    function openCollectionAsset(item, index) {
        const offset = (index % 3) * 80;
        const position = root.mapToItem(root.stage || root,
            (1700 + offset) * root.collectionScale, (750 + offset) * root.collectionScale);
        root.openMedia(item, {
            collectionUid: root.openedCollection,
            x: position.x, y: position.y,
            viewerWidth: Math.min(root.width * .3, 1000 * root.collectionScale),
            viewerHeight: Math.min(root.height * .6, 650 * root.collectionScale)
        });
    }
    onItemsChanged: root.closeCollection()
    NumberAnimation {
        id: scrollSelection
        target: list
        property: "contentX"
        duration: root.expansionDuration
        easing.type: Easing.InOutQuad
    }

    component Thumbnail: Button {
        id: thumbnail
        required property var asset
        property real cornerRadius: 0
        readonly property string preview: thumbnail.asset ? thumbnail.asset.thumbnail
            || (thumbnail.asset.media && thumbnail.asset.media.type === "image" ? thumbnail.asset.media.filepath : "") : ""
        padding: 0
        Accessible.name: thumbnail.asset ? thumbnail.asset.title || qsTr("Open media") : qsTr("Open collection")
        contentItem: Item {}
        background: DsTemplateCard {
            enabled: false
            stage: root.stage
            radius: thumbnail.cornerRadius
            Image {
                anchors.fill: parent
                source: thumbnail.preview ? Ds.env.expandUrl(thumbnail.preview) : ""
                sourceSize: Qt.size(Math.ceil(width), Math.ceil(height))
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
            }
        }
    }

    ListView {
        id: list
        objectName: "collectionsList"
        anchors.fill: parent
        orientation: ListView.Horizontal
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        spacing: 167 * root.collectionScale
        leftMargin: 467 * root.collectionScale
        rightMargin: 124 * root.collectionScale
        cacheBuffer: width
        model: root.items
        onDraggingChanged: if (dragging) scrollSelection.stop()
        ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
        delegate: Item {
            id: collection
            required property var modelData
            required property int index
            readonly property var assets: collection.modelData.assets || []
            readonly property bool expanded: root.openedCollection === collection.modelData.uid
            property real expansion: collection.expanded ? 1 : 0
            readonly property real extraWidth: Math.max(1830, 750 + Math.ceil(Math.max(0, collection.assets.length - 4) / 4) * 450)
            objectName: "collection:" + collection.modelData.uid
            width: (627 + collection.expansion * collection.extraWidth) * root.collectionScale
            height: list.height
            z: collection.expanded ? 1 : 0
            Behavior on expansion {
                NumberAnimation { duration: root.expansionDuration; easing.type: Easing.InOutQuad }
            }
            Image {
                objectName: "collectionGlow:" + collection.modelData.uid
                x: -969 * root.collectionScale
                y: -198 * root.collectionScale
                width: 2555 * root.collectionScale
                height: width
                source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/collections-open-glow.svg"
                sourceSize: Qt.size(Math.ceil(width), Math.ceil(height))
                opacity: collection.expansion
                visible: opacity > 0
                asynchronous: true
            }
            Item {
                id: stack
                objectName: "collectionStack:" + collection.modelData.uid
                x: (collection.assets.length ? 50 : 89) * root.collectionScale
                y: (collection.assets.length ? 753 : 812) * root.collectionScale
                width: 520 * root.collectionScale
                height: 523 * root.collectionScale
                opacity: 1 - collection.expansion
                visible: opacity > 0
                enabled: !collection.expanded
                Repeater {
                    model: collection.assets.length ? Math.min(4, collection.assets.length) : 3
                    Thumbnail {
                        required property int index
                        asset: collection.assets[index] || null
                        enabled: false
                        x: (collection.assets.length ? [33.7, 41.96, 16.81, 33.7][index] : [8, 0, 0][index]) * root.collectionScale
                        y: (collection.assets.length ? [7.74, 31.23, 32.15, 62.94][index] : [0, 1.3, 43][index]) * root.collectionScale
                        width: (collection.assets.length ? 460 : 396) * root.collectionScale
                        height: (collection.assets.length ? 460 : 404) * root.collectionScale
                        rotation: collection.assets.length ? [1.96, 4.11, -4.36, 0][index] : [0, 4.43, 0][index]
                        cornerRadius: (collection.assets.length ? 40 : 60) * root.collectionScale
                    }
                }
                TapHandler { onTapped: root.toggleCollection(collection.modelData, collection.index) }
            }
            Button {
                id: titleButton
                objectName: "collectionTitle:" + collection.modelData.uid
                x: 25 * collection.expansion * root.collectionScale
                y: (1310 - 355 * collection.expansion) * root.collectionScale
                width: 627 * root.collectionScale
                height: 231 * root.collectionScale
                visible: !!collection.modelData.title
                padding: 0
                Accessible.name: collection.modelData.title || qsTr("Open collection")
                background: DsTemplateCard {
                    enabled: false
                    stage: root.stage
                    radius: 60 * root.collectionScale
                }
                contentItem: Text {
                    text: collection.modelData.title || ""
                    textFormat: Text.PlainText
                    color: DsTheme.surfaceText
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(60 * root.collectionScale)
                    font.weight: Font.Thin
                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment: Text.AlignVCenter
                    leftPadding: 70 * root.collectionScale
                    rightPadding: 70 * root.collectionScale
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                onClicked: root.toggleCollection(collection.modelData, collection.index)
            }
            Repeater {
                model: collection.expanded || collection.expansion > 0 ? collection.assets : []
                Thumbnail {
                    required property var modelData
                    required property int index
                    readonly property var placement: [
                        [-13, 476, 402, 226], [-427, 954, 376, 213],
                        [-343, 679, 400, 226], [-291, 1288, 404, 227]
                    ]
                    readonly property var rect: index < 4 ? placement[index]
                        : [750 + Math.floor((index - 4) / 4) * 450, 476 + ((index - 4) % 4) * 272, 402, 226]
                    objectName: "collectionAsset:" + collection.modelData.uid + ":" + modelData.uid
                    asset: modelData
                    readonly property real stackedX: 50 + [33.7, 41.96, 16.81, 33.7][Math.min(index, 3)]
                    readonly property real stackedY: 753 + [7.74, 31.23, 32.15, 62.94][Math.min(index, 3)]
                    x: (stackedX + (rect[0] - stackedX) * collection.expansion) * root.collectionScale
                    y: (stackedY + (rect[1] - stackedY) * collection.expansion) * root.collectionScale
                    width: (460 + (rect[2] - 460) * collection.expansion) * root.collectionScale
                    height: (460 + (rect[3] - 460) * collection.expansion) * root.collectionScale
                    rotation: [1.96, 4.11, -4.36, 0][Math.min(index, 3)] * (1 - collection.expansion)
                    cornerRadius: 40 * (1 - collection.expansion) * root.collectionScale
                    enabled: collection.expanded
                    opacity: collection.expansion
                    onClicked: root.openCollectionAsset(modelData, index)
                }
            }
            Button {
                objectName: "collectionClose:" + collection.modelData.uid
                x: (25 + (627 - 60) / 2) * root.collectionScale
                y: 1156 * root.collectionScale
                width: 60 * root.collectionScale
                height: width
                visible: collection.expanded
                padding: 10 * root.collectionScale
                icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/close.svg"
                icon.width: 40 * root.collectionScale
                icon.height: 40 * root.collectionScale
                icon.color: "transparent"
                background: Rectangle { radius: 17.368 * root.collectionScale; color: DsTheme.stroke }
                Accessible.name: qsTr("Close collection media")
                onClicked: root.closeCollection()
            }
        }
    }
}

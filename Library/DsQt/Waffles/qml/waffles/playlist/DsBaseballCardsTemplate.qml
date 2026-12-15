pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    property var _flippedByUid: ({})
    property string _refreshAnchorUid: ""
    property real _refreshAnchorOffset: 0
    property real _refreshContentX: 0
    function rememberFlip(uid, flipped) {
        if (!uid || (root._flippedByUid[uid] === true) === flipped) return;
        const states = Object.assign({}, root._flippedByUid);
        if (flipped) states[uid] = true;
        else delete states[uid];
        root._flippedByUid = states;
    }
    function prepareContentRefresh() {
        const anchor = Math.max(0, Math.floor(list.contentX / (list.cardWidth + list.spacing)));
        root._refreshAnchorUid = root.items[anchor]?.uid || "";
        root._refreshAnchorOffset = list.contentX - anchor * (list.cardWidth + list.spacing);
        root._refreshContentX = list.contentX;
    }
    function finishContentRefresh() { Qt.callLater(root._restoreBrowsePosition); }
    function _restoreBrowsePosition() {
        list.forceLayout();
        const anchor = root._refreshAnchorUid ? root.items.findIndex(item => item.uid === root._refreshAnchorUid) : -1;
        const wanted = anchor >= 0 ? anchor * (list.cardWidth + list.spacing) + root._refreshAnchorOffset : root._refreshContentX;
        list.contentX = Math.max(-list.leftMargin, Math.min(Math.max(-list.leftMargin, list.contentWidth - list.width + list.rightMargin), wanted));
    }
    ListView {
        id: list
        objectName: "baseballCardsList"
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
            id: card
            required property var modelData
            readonly property string stateUid: modelData?.uid || ""
            property bool stateReady: false
            flipped: root._flippedByUid[card.stateUid] === true
            onStateUidChanged: {
                if (!card.stateReady) return;
                card.stateReady = false;
                card.flipped = root._flippedByUid[card.stateUid] === true;
                card.stateReady = true;
            }
            Component.onCompleted: card.stateReady = true
            onFlippedChanged: if (card.stateReady) root.rememberFlip(card.stateUid, card.flipped)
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

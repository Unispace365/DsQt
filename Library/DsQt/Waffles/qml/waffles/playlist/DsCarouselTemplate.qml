pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    readonly property real controllerClearance: stage ? 180 * unit : 0
    PathView {
        id: carousel
        objectName: "templateCarousel"
        anchors.fill: parent
        anchors.bottomMargin: 100 * root.unit + root.controllerClearance
        model: root.items
        pathItemCount: Math.min(5, count)
        preferredHighlightBegin: .5
        preferredHighlightEnd: .5
        highlightRangeMode: PathView.StrictlyEnforceRange
        highlightMoveDuration: 350
        readonly property real cardWidth: Math.min(width * .31, height * .68)
        readonly property real cardHeight: Math.min(height * .94, cardWidth * 1.45)
        path: Path {
            startX: 0
            startY: carousel.height * .5
            PathAttribute {
                name: "cardScale"
                value: .48
            }
            PathAttribute {
                name: "cardOpacity"
                value: .4
            }
            PathAttribute {
                name: "cardDepth"
                value: 0
            }
            PathLine {
                x: carousel.width * .5
                y: carousel.height * .5
            }
            PathAttribute {
                name: "cardScale"
                value: 1
            }
            PathAttribute {
                name: "cardOpacity"
                value: 1
            }
            PathAttribute {
                name: "cardDepth"
                value: 10
            }
            PathLine {
                x: carousel.width
                y: carousel.height * .5
            }
            PathAttribute {
                name: "cardScale"
                value: .48
            }
            PathAttribute {
                name: "cardOpacity"
                value: .4
            }
            PathAttribute {
                name: "cardDepth"
                value: 0
            }
        }
        delegate: DsCarouselCard {
            id: card
            required property var modelData
            required property int index
            item: modelData
            stage: root.stage
            unit: root.unit
            fontFamily: root.fontFamily
            authoredFontSize: root.authoredFontSize
            width: carousel.cardWidth
            height: carousel.cardHeight
            scale: PathView.cardScale === undefined ? 1 : PathView.cardScale
            opacity: PathView.cardOpacity === undefined ? 1 : PathView.cardOpacity
            z: PathView.cardDepth === undefined ? 0 : PathView.cardDepth
            enabled: PathView.isCurrentItem
            onMediaRequested: item => root.openMedia(item)
        }
        Keys.onLeftPressed: decrementCurrentIndex()
        Keys.onRightPressed: incrementCurrentIndex()
    }
    Item {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.controllerClearance
        width: 214 * root.unit
        height: 102 * root.unit
        Image {
            anchors.fill: parent
            source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/next.svg"
            fillMode: Image.PreserveAspectFit
        }
        Button {
            objectName: "carouselPrevious"
            width: parent.width / 2
            height: parent.height
            background: Item {}
            contentItem: Item {}
            Accessible.name: qsTr("Previous card")
            enabled: carousel.count > 1
            onClicked: carousel.decrementCurrentIndex()
        }
        Button {
            objectName: "carouselNext"
            anchors.right: parent.right
            width: parent.width / 2
            height: parent.height
            background: Item {}
            contentItem: Item {}
            Accessible.name: qsTr("Next card")
            enabled: carousel.count > 1
            onClicked: carousel.incrementCurrentIndex()
        }
        Label {
            anchors.left: parent.right
            anchors.leftMargin: 25 * root.unit
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("%1 / %2").arg(carousel.count ? carousel.currentIndex + 1 : 0).arg(carousel.count)
            color: DsTheme.surfaceText
            font.pixelSize: root.authoredFontSize(30 * root.unit)
        }
    }
}

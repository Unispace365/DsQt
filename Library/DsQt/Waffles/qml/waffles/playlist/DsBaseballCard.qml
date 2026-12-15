pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: root
    required property var item
    property Item stage: null
    property real unit: 1
    property string fontFamily: "Roboto"
    property var authoredFontSize: size => size
    property bool flipped: false
    signal mediaRequested(var item)
    readonly property var record: item.record || ({})
    readonly property var backMedia: record.back_media || item.media
    readonly property string frontCaption: record.card_headline || item.title || ""
    readonly property int captionBreak: frontCaption.indexOf("\n")
    readonly property bool separateFrontFields: record.card_sub_headline !== undefined && record.card_sub_headline !== null
    readonly property string frontHeadline: separateFrontFields || captionBreak < 0 ? frontCaption : frontCaption.slice(0, captionBreak)
    readonly property string frontSubheadline: separateFrontFields ? record.card_sub_headline : captionBreak >= 0 ? frontCaption.slice(captionBreak + 1).trim() : ""
    readonly property bool namedCaption: separateFrontFields || captionBreak >= 0 || (frontCaption.length > 0 && frontCaption === record.headline)
    property real angle: flipped ? 180 : 0
    Behavior on angle {
        NumberAnimation {
            duration: 380
            easing.type: Easing.InOutQuad
        }
    }
    Item {
        anchors.fill: parent
        transform: Rotation {
            origin.x: root.width / 2
            origin.y: root.height / 2
            axis.y: 1
            axis.z: 0
            distanceToPlane: Math.max(root.width, root.height) * 3
            angle: root.angle
        }
        DsTemplateCard {
            anchors.fill: parent
            stage: root.stage
            radius: 60 * root.unit
            visible: root.angle < 90
            Image {
                anchors.fill: parent
                source: root.item.media && root.item.media.filepath ? Ds.env.expandUrl(root.item.media.filepath) : ""
                sourceSize: Qt.size(Math.ceil(width), Math.ceil(height))
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
            }
            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: parent.height * .4
                gradient: Gradient {
                    GradientStop {
                        position: 0
                        color: "transparent"
                    }
                    GradientStop {
                        position: 1
                        color: DsTheme.surface
                    }
                }
            }
            Column {
                id: frontCaptionColumn
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 55 * root.unit
                anchors.rightMargin: 110 * root.unit
                spacing: 10 * root.unit
                Text {
                    objectName: "baseballCardFrontName"
                    width: frontCaptionColumn.width
                    text: root.frontHeadline
                    color: DsTheme.surfaceText
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(64 * root.unit)
                    font.weight: root.namedCaption ? Font.Medium : Font.Light
                    fontSizeMode: root.namedCaption ? Text.HorizontalFit : Text.FixedSize
                    minimumPixelSize: Math.max(1, root.authoredFontSize(48 * root.unit))
                    textFormat: Text.PlainText
                    wrapMode: root.namedCaption ? Text.NoWrap : Text.Wrap
                    maximumLineCount: root.namedCaption ? 1 : 3
                    elide: Text.ElideRight
                }
                Text {
                    objectName: "baseballCardFrontRole"
                    width: frontCaptionColumn.width
                    text: root.frontSubheadline
                    visible: text.length > 0
                    color: DsTheme.surfaceText
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(44 * root.unit)
                    font.weight: Font.Light
                    textFormat: Text.PlainText
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: root.flipped = true
                cursorShape: Qt.PointingHandCursor
            }
            Button {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 35 * root.unit
                width: 80 * root.unit
                height: width
                icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/flip.svg"
                icon.color: "transparent"
                background: Rectangle {
                    radius: width / 2
                    color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
                }
                flat: true
                Accessible.name: qsTr("Flip card")
                onClicked: root.flipped = true
            }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Flip %1").arg(root.frontHeadline)
            Accessible.onPressAction: root.flipped = true
        }
        DsTemplateCard {
            objectName: "baseballCardBack"
            anchors.fill: parent
            stage: root.stage
            radius: 60 * root.unit
            visible: root.angle >= 90
            transform: Rotation {
                origin.x: root.width / 2
                origin.y: root.height / 2
                axis.y: 1
                axis.z: 0
                distanceToPlane: Math.max(root.width, root.height) * 3
                angle: 180
            }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Show card front")
            Accessible.onPressAction: root.flipped = false
            Image {
                id: backImage
                objectName: "baseballCardMedia"
                anchors.top: parent.top
                width: parent.width
                height: parent.height * .36
                readonly property var crop: root.backMedia && root.backMedia.crop ? root.backMedia.crop : [0, 0, 1, 1]
                readonly property bool hasCrop: !!root.backMedia && root.backMedia.width > 0 && root.backMedia.height > 0
                    && crop.length >= 4 && crop[2] > 0 && crop[3] > 0
                    && (crop[0] !== 0 || crop[1] !== 0 || crop[2] !== 1 || crop[3] !== 1)
                source: root.backMedia && root.backMedia.filepath ? Ds.env.expandUrl(root.backMedia.filepath) : ""
                sourceSize: hasCrop ? Qt.size(root.backMedia.width, root.backMedia.height) : Qt.size(Math.ceil(width), Math.ceil(height))
                sourceClipRect: hasCrop ? Qt.rect(crop[0] * root.backMedia.width, crop[1] * root.backMedia.height,
                    crop[2] * root.backMedia.width, crop[3] * root.backMedia.height) : undefined
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
            }
            Flickable {
                id: backBody
                objectName: "baseballCardBody"
                anchors.top: backImage.bottom
                anchors.bottom: caption.top
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.margins: 48 * root.unit
                contentHeight: body.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Text {
                    id: body
                    width: parent.width
                    text: root.record.card_body || ""
                    textFormat: Text.MarkdownText
                    color: DsTheme.surfaceText
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(31 * root.unit)
                    wrapMode: Text.Wrap
                }
                Item {
                    width: backBody.width
                    height: Math.max(backBody.height, body.height)
                    TapHandler {
                        enabled: root.flipped
                        gesturePolicy: TapHandler.DragThreshold
                        onTapped: root.flipped = false
                    }
                }
                ScrollBar.vertical: ScrollBar {}
            }
            Column {
                id: caption
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 48 * root.unit
                anchors.rightMargin: 115 * root.unit
                spacing: 10 * root.unit
                Text {
                    width: parent.width
                    text: root.record.headline || root.record.card_headline || ""
                    color: DsTheme.surfaceText
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(36 * root.unit)
                    font.bold: true
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
                Text {
                    width: parent.width
                    text: root.record.sub_headline || ""
                    color: DsTheme.surfaceText
                    font.family: root.fontFamily
                    font.pixelSize: root.authoredFontSize(27 * root.unit)
                    wrapMode: Text.Wrap
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    textFormat: Text.PlainText
                }
            }
            Button {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 30 * root.unit
                icon.source: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/templates/flip.svg"
                icon.color: "transparent"
                background: Rectangle {
                    radius: width / 2
                    color: parent.down ? DsTheme.track : DsTheme.surfaceVariant
                }
                Accessible.name: qsTr("Show card front")
                width: 80 * root.unit
                height: width
                onClicked: root.flipped = false
            }
        }
    }
    Item {
        id: backTapSurface
        anchors.fill: parent
        enabled: root.flipped
        containmentMask: QtObject {
            function contains(point: point): bool {
                const local = backBody.mapFromItem(backTapSurface, point.x, point.y)
                return local.x < 0 || local.y < 0 || local.x >= backBody.width || local.y >= backBody.height
            }
        }
        TapHandler {
            gesturePolicy: TapHandler.DragThreshold
            onTapped: root.flipped = false
        }
    }
}

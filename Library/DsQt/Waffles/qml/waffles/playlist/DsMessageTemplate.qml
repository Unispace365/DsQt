pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    headerVisible: false
    DsMediaViewer {
        id: background
        parent: root
        anchors.fill: parent
        z: -1
        media: root.record.media || null
        visible: !!media
        autoPlay: root.playbackEnabled
        playbackSuspended: !root.playbackEnabled
        loops: root.record.loop ? -1 : 1
        fillMode: Image.PreserveAspectCrop
    }
    Binding {
        target: background.videoItem
        property: "volume"
        value: Math.max(0, Math.min(100, Number(root.record.volume) || 0)) / 100
        when: background.videoItem !== null
    }
    Text {
        x: parent.width * .025
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width * .82
        height: parent.height * .8
        text: root.record.text || ""
        color: DsTheme.surfaceText
        font.family: root.fontFamily
        font.pixelSize: root.authoredFontSize(280 * root.unit)
        minimumPixelSize: 44 * root.unit
        font.bold: true
        fontSizeMode: Text.Fit
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }
}

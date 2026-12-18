import QtQuick
import Dsqt.Waffles

DsControlSet {
    id: topButtons
    edge: DsControlSet.Edge.TopOuter
    model: ({})
    implicitHeight: Math.max(topButtons.metric("viewerTitleHeight", 43),
        titleText.implicitHeight + topButtons.metric("viewerTitleVerticalPadding", 16))
    height: implicitHeight

    DsGlassBackground {
        anchors.fill: parent
        z: -1
        context: topButtons.glass
        topLeftRadius: topButtons.glass ? topButtons.glass.radius : topButtons.metric("viewerTitleRadius", 12)
        topRightRadius: topButtons.glass ? topButtons.glass.radius : topButtons.metric("viewerTitleRadius", 12)
    }

    Text {
        id: titleText
        objectName: "viewerTitle"
        anchors.verticalCenter: parent.verticalCenter
        x: topButtons.metric("viewerTitlePadding", 20)
        width: Math.max(0, topButtons.width - 2 * x)
        font.family: "Roboto"
        font.pixelSize: topButtons.fontMetric("viewerTitleFontSize", 16)
        verticalAlignment: Text.AlignVCenter
        color: DsTheme.surfaceText
        text: topButtons.model ? topButtons.model.title ?? qsTr("Media") : qsTr("Media")
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }
}

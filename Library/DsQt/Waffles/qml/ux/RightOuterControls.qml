import QtQuick
import Dsqt.Waffles
import QtQuick.Layouts

DsControlSet {
    id: rightButtons
    edge: DsControlSet.Edge.RightOuter
    width: Math.max(fullscreenButton.implicitWidth, closeButton.implicitWidth)

    // Tiny media windows retain access to both buttons through vertical scrolling.
    Flickable {
        id: viewport
        objectName: "viewerButtonsViewport"
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, buttons.implicitHeight)
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.VerticalFlick
        clip: true

        ColumnLayout {
            id: buttons
            width: viewport.width
            height: viewport.contentHeight
            spacing: rightButtons.metric("viewerButtonSpacing", -1)
            Item { Layout.fillHeight: true }

            FullscreenButton {
                id: fullscreenButton
                sizing: rightButtons.sizing
                Layout.minimumWidth: implicitWidth
                Layout.minimumHeight: implicitHeight
                Layout.preferredWidth: implicitWidth
                Layout.preferredHeight: implicitHeight
                Layout.alignment: Qt.AlignRight | Qt.AlignBottom
                signalObject: rightButtons.signalObject
                edge: rightButtons.edge
                glass: rightButtons.glass
            }

            CloseButton {
                id: closeButton
                sizing: rightButtons.sizing
                Layout.minimumWidth: implicitWidth
                Layout.minimumHeight: implicitHeight
                Layout.preferredWidth: implicitWidth
                Layout.preferredHeight: implicitHeight
                Layout.alignment: Qt.AlignRight | Qt.AlignBottom
                signalObject: rightButtons.signalObject
                edge: rightButtons.edge
                glass: rightButtons.glass
            }
        }
    }
}

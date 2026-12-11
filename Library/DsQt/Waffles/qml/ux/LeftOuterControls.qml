import QtQuick
import Dsqt.Waffles
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.VectorImage

DsControlSet {
    id: leftButtons
    edge: DsControlSet.Edge.LeftOuter
    width: leftButtons.metric("viewerButtonSize", 37)

    //set visible to true to see the container
    visible: false

    ColumnLayout {
        anchors.fill: leftButtons
        spacing: -1
        Item {
            Layout.fillHeight: true
        }

        //add controls here
    }
}


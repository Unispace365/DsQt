import QtQuick

IconButton {
    objectName: "viewerCloseButton"
    metricPrefix: "close"
    iconSource: "file:///%APP%/data/images/waffles/window/close.svg"
    signal close()
    onPressed: {
        close()
        signalObject?.close?.()
    }
}

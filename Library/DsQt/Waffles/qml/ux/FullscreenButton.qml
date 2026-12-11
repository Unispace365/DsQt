import QtQuick

IconButton {
    objectName: "viewerFullscreenButton"
    metricPrefix: "fullscreen"
    iconSource: "file:///%APP%/data/images/waffles/window/fullscreen.svg"
    signal toggleFullscreen()
    onPressed: {
        toggleFullscreen();
        signalObject?.toggleFullscreen?.()
    }
}

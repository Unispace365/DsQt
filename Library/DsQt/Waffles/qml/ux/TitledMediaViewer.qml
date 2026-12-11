import QtQuick
import Dsqt.Waffles
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.VectorImage

DsTitledMediaViewer {
            id: viewer

            controls: [
                TopOuterControls {
                    id: controlRoot
                    signalObject: viewer.signalObject
                    model: viewer.model
                    DragHandler {
                        target: viewer
                        enabled: viewer.viewerDragEnabled
                    }
                },
                RightOuterControls {
                    id: rightButtons
                    signalObject: viewer.signalObject
                },
                DsMediaControls {
                    id: mediaControls
                    edge: DsControlSet.Edge.BottomInner
                    offset: metric("mediaControlsOffset", 40)
                    signalObject: viewer.signalObject
                }
            ]
        }


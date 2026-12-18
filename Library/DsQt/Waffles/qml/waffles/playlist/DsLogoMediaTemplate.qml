pragma ComponentBehavior: Bound
import QtQuick
import Dsqt.Core
import Dsqt.Waffles

DsTemplateFrame {
    id: root
    headerVisible: false
    property real remainingSeconds: -1
    readonly property bool particles: root.record.effect === "particles"
    readonly property real minimumHoldSeconds: particleLoader.item ? particleLoader.item.minimumHoldSeconds : 0
    function beginExit() {
        return particleLoader.item ? particleLoader.item.beginExit() : 0;
    }
    Item {
        id: bounds
        anchors.centerIn: parent
        width: root.width * Math.max(.01, Math.min(1, Number(root.record.max_width_percent || 70) / 100))
        height: root.height * Math.max(.01, Math.min(1, Number(root.record.max_height_percent || 60) / 100))
        Loader {
            id: particleLoader
            anchors.fill: parent
            active: root.particles
            sourceComponent: Component {
                DsParticleMedia {
                    media: root.slide ? root.slide.media : null
                    active: root.active
                    paused: root.paused
                    playbackSuspended: root.playbackSuspended
                    autoplay: root.record.autoplay !== false
                    loop: !!root.record.loop
                    volume: Math.max(0, Math.min(100, Number(root.record.volume) || 0)) / 100
                    remainingSeconds: root.remainingSeconds
                }
            }
        }
        Loader {
            anchors.fill: parent
            active: !root.particles
            sourceComponent: Component {
                DsMediaTemplate {
                    slide: root.slide
                    active: root.active
                    paused: root.paused
                    playbackSuspended: root.playbackSuspended
                }
            }
        }
    }
}

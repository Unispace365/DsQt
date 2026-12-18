import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Effects
import QtQuick.VectorImage
import Dsqt.Core
import Dsqt.Waffles

Button {
    id: root
    property DsSizing sizing: null
    property var metrics: ({})
    property string metricPrefix: "viewer"
    property DsSizing _globalSizing: DsSizing {}
    readonly property DsSizing _elementSizing: DsSizing {
        baseSizing: root.sizing || root._globalSizing
        metrics: root.metrics
    }
    function metric(name, fallback) { return root._elementSizing.metric(name, fallback); }
    function metricValue(name, fallback) { return root._elementSizing.metricValue(name, fallback); }
    implicitWidth: Math.max(root.metric(root.metricPrefix + "ButtonSize", root.metricValue("viewerButtonSize", 37)),
        root.metric("viewerMinimumButtonSize", 24), root._icon + 2 * root._pad)
    implicitHeight: implicitWidth
    height: implicitHeight
    width: implicitWidth
    padding: 0
    property var signalObject: null
    property string iconSource: ""
    property int edge: DsControlSet.Edge.RightOuter

    // The same resolved metrics position the glyph and size its interaction target.
    readonly property real _icon: root.metric(root.metricPrefix + "IconSize", root.metricValue("viewerIconSize", 16))
    readonly property real _pad: root.metric("viewerIconPadding", 6)
    // Glass context from the owning control set (set by the viewer). When present and enabled
    // the button background is glass; otherwise it keeps its own solid look.
    property var glass: null

    readonly property real _tlr: edge === DsControlSet.Edge.LeftOuter ||
                                 edge === DsControlSet.Edge.TopOuter ||
                                 edge === DsControlSet.Edge.BottomInner ||
                                 edge === DsControlSet.Edge.RightInner ? root.metric("viewerButtonRadius", 20) : 0
    readonly property real _trr: edge === DsControlSet.Edge.RightOuter ||
                                 edge === DsControlSet.Edge.TopOuter ||
                                 edge === DsControlSet.Edge.BottomInner ||
                                 edge === DsControlSet.Edge.LeftInner ? root.metric("viewerButtonRadius", 20) : 0
    readonly property real _blr: edge === DsControlSet.Edge.LeftOuter ||
                                 edge === DsControlSet.Edge.BottomOuter ||
                                 edge === DsControlSet.Edge.TopInner ||
                                 edge === DsControlSet.Edge.RightInner ? root.metric("viewerButtonRadius", 20) : 0
    readonly property real _brr: edge === DsControlSet.Edge.RightOuter ||
                                 edge === DsControlSet.Edge.BottomOuter ||
                                 edge === DsControlSet.Edge.TopInner ||
                                 edge === DsControlSet.Edge.LeftInner ? root.metric("viewerButtonRadius", 20) : 0

    // Button background uses the same glass element + context as the viewer/control sets; it
    // self-samples its own slice from the context's slot. Controls keep their own off-state colour.
    background: DsGlassBackground {
        id: bg
        context: root.glass
        fallbackColor: DsTheme.surface
        topLeftRadius: root._tlr
        topRightRadius: root._trr
        bottomLeftRadius: root._blr
        bottomRightRadius: root._brr
    }
    Item {
        x: {
            switch(edge){
                case DsControlSet.Edge.TopOuter:
                case DsControlSet.Edge.TopInner:
                case DsControlSet.Edge.BottomOuter:
                case DsControlSet.Edge.BottomInner:
                    return (parent.width - root._icon)/2;
                    break;
                case DsControlSet.Edge.RightOuter:
                case DsControlSet.Edge.LeftInner:
                    return root._pad;
                    break;
                case DsControlSet.Edge.LeftOuter:
                case DsControlSet.Edge.RightInner:
                    return parent.width - root._icon - root._pad;
                    break;
            }
        }

        y: {
            switch(edge){
                case DsControlSet.Edge.LeftOuter:
                case DsControlSet.Edge.LeftInner:
                case DsControlSet.Edge.RightOuter:
                case DsControlSet.Edge.RightInner:
                    return (parent.height - root._icon)/2;
                    break;
                case DsControlSet.Edge.TopOuter:
                case DsControlSet.Edge.BottomInner:
                    return parent.height - root._icon - root._pad;
                    break;
                case DsControlSet.Edge.BottomOuter:
                case DsControlSet.Edge.TopInner:
                    return root._pad;
                    break;
            }
        }
        width: root._icon
        height: root._icon

        VectorImage {
            id:icon
            anchors.fill: parent
            source: Ds.env.expandUrl(iconSource)
            preferredRendererType: VectorImage.CurveRenderer
            layer.enabled: false
            layer.live: true
            layer.effect: MultiEffect  {
                colorization: 1.0
                colorizationColor: DsTheme.surfaceText
            }
        }



    }

}

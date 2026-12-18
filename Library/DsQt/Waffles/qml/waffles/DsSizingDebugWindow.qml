pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Dsqt.Waffles

ApplicationWindow {
    id: root
    property DsWaffleStage stage: null
    readonly property DsSizing sizing: stage ? stage.sizing : null
    title: qsTr("Waffles Sizing")
    font.family: "Segoe UI"
    font.pixelSize: 16
    width: 560
    height: 660
    minimumWidth: 460
    minimumHeight: 420
    visible: true

    function preview(key, value) {
        if (root.sizing)
            root.sizing.debugOverrides = Object.assign({}, root.sizing.debugOverrides, {[key]: value});
    }
    function resetPreview() { if (root.sizing) root.sizing.debugOverrides = ({}); }

    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth
        ColumnLayout {
            width: parent.width
            spacing: 12
            Label {
                Layout.fillWidth: true
                Layout.margins: 16
                text: qsTr("Stage sizing · live preview")
                font.pixelSize: 22
            }
            Label {
                Layout.fillWidth: true
                Layout.leftMargin: 16; Layout.rightMargin: 16
                text: qsTr("Changes apply to this stage for this session. Reset restores its configured values. This window keeps its own size.")
                wrapMode: Text.WordWrap
            }
            GridLayout {
                columns: 3
                enabled: root.sizing !== null
                Layout.fillWidth: true
                Layout.margins: 16
                Label { text: qsTr("UI scale") }
                Slider {
                    objectName: "sizingUiScale"
                    Layout.fillWidth: true
                    from: 0.5; to: 3; stepSize: 0.05
                    value: root.sizing ? root.sizing.resolvedUiScale : 1
                    onMoved: root.preview("uiScale", value)
                }
                Label { text: root.sizing ? root.sizing.resolvedUiScale.toFixed(2) + "×" : "—" }
                Label { text: qsTr("Font scale") }
                Slider {
                    objectName: "sizingFontScale"
                    Layout.fillWidth: true
                    from: 0.5; to: 3; stepSize: 0.05
                    value: root.sizing ? root.sizing.resolvedFontScale : 1
                    onMoved: root.preview("fontScale", value)
                }
                Label { text: root.sizing ? root.sizing.resolvedFontScale.toFixed(2) + "×" : "—" }
                Label { text: qsTr("Font +/−") }
                SpinBox {
                    objectName: "sizingFontOffset"
                    from: -24; to: 48; editable: true
                    value: root.sizing ? root.sizing.resolvedFontSizeOffset : 0
                    onValueModified: root.preview("fontSizeOffset", value)
                }
                Label { text: qsTr("px before UI scaling") }
                CheckBox {
                    objectName: "sizingCompensation"
                    Layout.columnSpan: 3
                    text: qsTr("Compensate for canvas fit")
                    checked: root.sizing ? root.sizing.resolvedCompensation : false
                    onToggled: root.preview("compensateCanvasScale", checked)
                }
                Label {
                    Layout.columnSpan: 3
                    Layout.fillWidth: true
                    text: root.sizing ? qsTr("Canvas fit: %1×   Effective UI scale: %2×")
                        .arg(root.sizing.canvasScale.toFixed(3)).arg(root.sizing.effectiveUiScale.toFixed(3))
                        : qsTr("No stage connected")
                }
            }
            GroupBox {
                title: qsTr("Individual element override")
                Layout.fillWidth: true
                Layout.leftMargin: 16; Layout.rightMargin: 16
                ColumnLayout {
                    anchors.fill: parent
                    Label { text: qsTr("Authored pixels, before stage scaling") }
                    ComboBox {
                        id: metric
                        Layout.fillWidth: true
                        editable: true
                        model: ["quickMenuCloseButtonSize", "quickMenuCloseIconSize", "quickMenuFontSize",
                            "quickMenuIconSize", "quickMenuInnerRadius", "quickMenuOuterRadius", "launcherButtonSize"]
                    }
                    RowLayout {
                        SpinBox {
                            id: amount
                            from: 0; to: 2000; editable: true
                            value: root.sizing ? Math.round(root.sizing.metricValue(metric.editText, 72)) : 72
                        }
                        Button {
                            text: qsTr("Apply")
                            enabled: root.sizing !== null && metric.editText.length > 0
                            onClicked: root.preview("metrics", Object.assign({}, root.sizing.debugOverrides.metrics,
                                {[metric.editText]: amount.value}))
                        }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WrapAnywhere
                        text: root.sizing ? JSON.stringify(root.sizing.debugOverrides.metrics ?? ({})) : ""
                    }
                }
            }
            Button {
                objectName: "sizingReset"
                Layout.margins: 16
                text: qsTr("Reset stage preview")
                onClicked: root.resetPreview()
            }
        }
    }
}

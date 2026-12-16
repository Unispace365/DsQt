pragma ComponentBehavior: Bound
import QtQuick
import "../waffles/ControllerPlacement.js" as ControllerPlacement
import QtQuick.Controls.Basic
import Dsqt.Waffles

DsControlSet {
    id: toolbar
    objectName: "whiteboardToolbar"
    edge: DsControlSet.RightInner
    offset: Math.min(metric("whiteboardEdgeMargin", 32), Math.max(0, (board ? board.width : width) - width))
    implicitWidth: tools.width + endControlsWidth + panelPadding * 2
    implicitHeight: controlHeight + panelPadding * 2
    readonly property DsWhiteboard board: signalObject as DsWhiteboard
    property var strokeSizes: [6, 18, 36]
    property var colors: ["#000000", "#ffffff", "#8f51f3", "#0fffa7",
                          "#0fbfff", "#ff3b0f", "#ff7b0f", "#ffd30f"]
    readonly property string iconRoot: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/whiteboard/"
    readonly property real panelPadding: metric("whiteboardPanelPadding", 16)
    readonly property real panelRadius: metric("whiteboardPanelRadius", 20)
    readonly property real toolSpacing: metric("whiteboardToolSpacing", 12)
    readonly property real minimumTarget: metric("whiteboardMinimumTarget", 44)
    readonly property real endControlsWidth: moveHandle.width + closeButton.width + toolSpacing * 2
    readonly property real controlHeight: Math.max(tools.height, moveHandle.height, closeButton.height)
    readonly property bool pinEnds: width >= endControlsWidth + panelPadding * 2 + controlHeight

    property string openingPosition: "right"
    property real openingCenterBias: 0
    function placeAtOpeningPosition() {
        if (!toolbar.board || !toolbar.board.shown) return;
        const point = ControllerPlacement.position(toolbar.board.width, toolbar.board.height,
            toolbar.width, toolbar.height, toolbar.openingPosition, toolbar.metric("whiteboardEdgeMargin", 32),
            toolbar.openingCenterBias);
        toolbar.moveTo(point.x, point.y);
    }
    Component.onCompleted: Qt.callLater(toolbar.placeAtOpeningPosition)

    // Move through the host's offsets so its placement bindings stay intact.
    function moveTo(nextX, nextY) {
        if (!toolbar.board) return;
        toolbar.horizontalOffset += Math.max(0, Math.min(toolbar.board.width - toolbar.width, nextX)) - toolbar.x;
        toolbar.verticalOffset += Math.max(0, Math.min(toolbar.board.height - toolbar.height, nextY)) - toolbar.y;
    }
    function keepInBounds() { toolbar.moveTo(toolbar.x, toolbar.y); }
    onWidthChanged: Qt.callLater(toolbar.keepInBounds)
    onHeightChanged: Qt.callLater(toolbar.keepInBounds)
    Connections {
        target: toolbar.board
        function onShownChanged() { if (toolbar.board.shown) Qt.callLater(toolbar.placeAtOpeningPosition); }
        function onWidthChanged() { Qt.callLater(toolbar.keepInBounds); }
        function onHeightChanged() { Qt.callLater(toolbar.keepInBounds); }
    }

    component ToolButton: Button {
        id: button
        property string glyph: ""
        property bool selected: false
        property string metricRole: ""
        property real defaultSize: 58
        property real defaultIconSize: 40
        property real decorationSize: glyph ? toolbar.metric("whiteboard" + metricRole + "IconSize",
            toolbar.metricValue("whiteboardIconSize", defaultIconSize)) : 0
        property real cornerRadius: toolbar.metric("whiteboardButtonRadius", 16)
        property bool flatBackground: false
        width: Math.max(toolbar.minimumTarget, toolbar.metric("whiteboard" + metricRole + "ButtonSize",
            toolbar.metricValue("whiteboardButtonSize", defaultSize)),
            decorationSize + 2 * toolbar.metric("whiteboardButtonPadding", 4))
        height: width
        padding: 0
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        Accessible.name: text
        ToolTip {
            visible: button.hovered
            text: button.text
            delay: 500
            font.pixelSize: toolbar.fontMetric("whiteboardTooltipFontSize", 14)
        }
        onActiveFocusChanged: if (activeFocus && viewport
            && !(toolbar.pinEnds && (button === moveHandle || button === closeButton))) {
            const left = button.mapToItem(viewport.contentItem, 0, 0).x;
            if (left < viewport.contentX)
                viewport.contentX = left;
            else if (left + width > viewport.contentX + viewport.width)
                viewport.contentX = Math.min(left, left + width - viewport.width);
        }
        onClicked: toolbar.interacted()
        background: Rectangle {
            radius: button.cornerRadius
            color: button.selected || button.down ? DsTheme.accent
                 : button.flatBackground ? "transparent" : DsTheme.surfaceVariant
            border.width: button.activeFocus ? toolbar.metric("whiteboardFocusBorderWidth", 2) : 0
            border.color: DsTheme.surfaceText
        }
        contentItem: Item {
            Image {
                anchors.centerIn: parent
                width: button.decorationSize
                height: width
                sourceSize: Qt.size(width, height)
                source: button.glyph ? toolbar.iconRoot + button.glyph + ".svg" : ""
                opacity: button.enabled ? 1 : 0.35
            }
        }
    }

    Item {
        id: panel
        anchors.fill: parent

        DsGlassBackground {
            anchors.fill: parent
            source: toolbar.board?.captureItem ?? null
            viewerItem: toolbar.board
            refresh: toolbar.x + toolbar.y
            topLeftRadius: toolbar.panelRadius
            topRightRadius: toolbar.panelRadius
            bottomLeftRadius: toolbar.panelRadius
            bottomRightRadius: toolbar.panelRadius
            tint: DsTheme.surface
            tintOpacity: DsTheme.glassTintOpacity
            fallbackColor: DsTheme.scrim
            borderColor: DsTheme.stroke
            borderWidth: toolbar.metric("whiteboardPanelBorderWidth", 1)
        }
        ToolButton {
            id: moveHandle
            objectName: "whiteboardDragHandle"
            metricRole: "Move"
            parent: toolbar.pinEnds ? panel : moveSlot
            x: toolbar.pinEnds ? toolbar.panelPadding : 0
            decorationSize: toolbar.metric("whiteboardHandleDotSize", 5) * 3
                + toolbar.metric("whiteboardHandleDotSpacing", 5) * 2
            text: qsTr("Move whiteboard toolbar")
            down: moveDrag.active
            HoverHandler { cursorShape: Qt.OpenHandCursor }
            contentItem: Item {
                Grid {
                    anchors.centerIn: parent
                    columns: 2
                    spacing: toolbar.metric("whiteboardHandleDotSpacing", 5)
                    Repeater {
                        model: 6
                        Rectangle {
                            width: toolbar.metric("whiteboardHandleDotSize", 5)
                            height: width
                            radius: width / 2
                            color: DsTheme.surfaceText
                        }
                    }
                }
            }
            readonly property real keyStep: toolbar.metric("whiteboardMoveStep", 20)
            Keys.onLeftPressed: toolbar.moveTo(toolbar.x - keyStep, toolbar.y)
            Keys.onRightPressed: toolbar.moveTo(toolbar.x + keyStep, toolbar.y)
            Keys.onUpPressed: toolbar.moveTo(toolbar.x, toolbar.y - keyStep)
            Keys.onDownPressed: toolbar.moveTo(toolbar.x, toolbar.y + keyStep)
            DragHandler {
                id: moveDrag
                target: null
                maximumPointCount: 1
                cursorShape: Qt.ClosedHandCursor
                property point startPosition
                onActiveChanged: if (active) {
                    moveDrag.startPosition = Qt.point(toolbar.x, toolbar.y);
                    toolbar.interacted();
                }
                onActiveTranslationChanged: {
                    if (!moveDrag.active || !toolbar.parent) return;
                    const current = toolbar.parent.mapFromItem(null, moveDrag.centroid.scenePosition);
                    const press = toolbar.parent.mapFromItem(null, moveDrag.centroid.scenePressPosition);
                    toolbar.moveTo(moveDrag.startPosition.x + current.x - press.x,
                                   moveDrag.startPosition.y + current.y - press.y);
                }
            }
        }
        Flickable {
            id: viewport
            objectName: "whiteboardToolsViewport"
            x: toolbar.panelPadding + (toolbar.pinEnds ? moveHandle.width + toolbar.toolSpacing : 0)
            width: Math.max(1, panel.width - toolbar.panelPadding * 2
                - (toolbar.pinEnds ? toolbar.endControlsWidth : 0))
            height: panel.height
            contentWidth: scrollRow.width
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentWidth > width
            clip: true
            ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }

            Row {
                id: scrollRow
                width: implicitWidth
                height: viewport.height
                spacing: toolbar.toolSpacing
                Item {
                    id: moveSlot
                    visible: !toolbar.pinEnds
                    width: moveHandle.width
                    height: scrollRow.height
                }
                Row {
                    id: tools
                    width: implicitWidth
                    height: implicitHeight
                    anchors.verticalCenter: scrollRow.verticalCenter
                    spacing: toolbar.toolSpacing
                    ToolButton {
                        objectName: "penButton"
                        metricRole: "Pen"
                        text: qsTr("Pen"); glyph: "pen"
                        selected: toolbar.board?.tool === DsWhiteboardTool.Pen
                        onClicked: if (toolbar.board) toolbar.board.tool = DsWhiteboardTool.Pen
                    }
                    ToolButton {
                        objectName: "highlighterButton"
                        metricRole: "Highlighter"
                        text: qsTr("Highlighter"); glyph: "highlighter"
                        selected: toolbar.board?.tool === DsWhiteboardTool.Highlighter
                        onClicked: if (toolbar.board) toolbar.board.tool = DsWhiteboardTool.Highlighter
                    }
                    ToolButton {
                        objectName: "eraserButton"
                        metricRole: "Eraser"
                        text: qsTr("Eraser"); glyph: "eraser"
                        selected: toolbar.board?.tool === DsWhiteboardTool.Eraser
                        onClicked: if (toolbar.board) toolbar.board.tool = DsWhiteboardTool.Eraser
                    }
                    Row {
                        anchors.verticalCenter: tools.verticalCenter
                        spacing: toolbar.toolSpacing
                        Repeater {
                            model: toolbar.strokeSizes
                            ToolButton {
                                id: sizeButton
                                required property int index
                                required property real modelData
                                metricRole: "Stroke"
                                defaultSize: 44
                                decorationSize: toolbar.metric("whiteboardStrokeDot" + (index + 1) + "Size",
                                    [11, 17, 27][Math.min(index, 2)])
                                cornerRadius: toolbar.metric("whiteboardStrokeButtonRadius", 10)
                                text: qsTr("Stroke size %1").arg(modelData)
                                selected: toolbar.board?.strokeWidth === modelData
                                onClicked: if (toolbar.board) toolbar.board.strokeWidth = modelData
                                contentItem: Item {
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: sizeButton.decorationSize
                                        height: width
                                        radius: width / 2
                                        color: DsTheme.surfaceText
                                    }
                                }
                            }
                        }
                    }
                    Row {
                        anchors.verticalCenter: tools.verticalCenter
                        spacing: toolbar.metric("whiteboardColorSpacing", 2)
                        Repeater {
                            model: toolbar.colors
                            ToolButton {
                                id: colorButton
                                required property color modelData
                                metricRole: "Color"
                                defaultSize: 44
                                decorationSize: toolbar.metric("whiteboardColorSwatchSize", 27)
                                text: qsTr("Color %1").arg(modelData)
                                selected: toolbar.board?.strokeColor === modelData
                                onClicked: if (toolbar.board) toolbar.board.strokeColor = modelData
                                background: Rectangle {
                                    radius: width / 2
                                    color: "transparent"
                                    border.width: colorButton.selected || colorButton.activeFocus
                                        ? toolbar.metric("whiteboardFocusBorderWidth", 2) : 0
                                    border.color: DsTheme.accent
                                }
                                contentItem: Item {
                                    Rectangle {
                                        anchors.centerIn: parent
                                        width: colorButton.decorationSize
                                        height: width
                                        radius: width / 2
                                        color: colorButton.modelData
                                    }
                                }
                            }
                        }
                    }
                    Divider {}
                    ToolButton {
                        objectName: "backgroundButton"
                        metricRole: "Background"
                        text: qsTr("White background"); glyph: "background"
                        selected: toolbar.board?.solidBackground ?? false
                        onClicked: if (toolbar.board) toolbar.board.solidBackground = !toolbar.board.solidBackground
                    }
                    Divider {}
                    ToolButton {
                        objectName: "undoButton"
                        metricRole: "Undo"
                        defaultSize: 44
                        defaultIconSize: 32
                        flatBackground: true
                        text: qsTr("Undo"); glyph: "undo"
                        enabled: toolbar.board?.canUndo ?? false
                        onClicked: toolbar.board.undo()
                    }
                    ToolButton {
                        objectName: "redoButton"
                        metricRole: "Redo"
                        defaultSize: 44
                        defaultIconSize: 32
                        flatBackground: true
                        text: qsTr("Redo"); glyph: "redo"
                        enabled: toolbar.board?.canRedo ?? false
                        onClicked: toolbar.board.redo()
                    }
                    ToolButton {
                        objectName: "saveButton"
                        metricRole: "Save"
                        text: qsTr("Save"); glyph: "save"
                        enabled: toolbar.board !== null && !toolbar.board.saving && !toolbar.board.drawing
                        onClicked: toolbar.board.requestSave()
                    }
                }
                Item {
                    id: closeSlot
                    visible: !toolbar.pinEnds
                    width: closeButton.width
                    height: scrollRow.height
                }
            }
        }
        ToolButton {
            id: closeButton
            objectName: "closeButton"
            parent: toolbar.pinEnds ? panel : closeSlot
            x: toolbar.pinEnds ? panel.width - toolbar.panelPadding - width : 0
            metricRole: "Close"
            defaultSize: 44
            defaultIconSize: 20
            cornerRadius: toolbar.metric("whiteboardCloseButtonRadius", 8)
            text: qsTr("Close"); glyph: "close"
            onClicked: if (toolbar.board) toolbar.board.close()
        }
    }

    component Divider: Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: toolbar.metric("whiteboardDividerWidth", 2)
        height: toolbar.metric("whiteboardDividerHeight", 58)
        color: DsTheme.stroke
    }
}

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Dsqt.Core

/// A log viewer: tails a text file, with text selection, search and a level filter.
///
/// Drag to select text, also across lines; double-click selects a line. Ctrl+C copies the
/// selection, Ctrl+A selects all shown lines. Ctrl+F goes to the search field; a search shows only
/// the lines containing it, ignoring case. Enter and F3 highlight the next of those lines,
/// Shift+Enter and Shift+F3 the previous one, Escape clears the search.
Window {
    id: viewer

    /// The file to show. It is read while the window is visible, and let go when it is hidden.
    property string file
    /// The DsTextFileModel behind the viewer.
    readonly property alias model: log
    /// The most lines kept; older lines are dropped as new ones arrive.
    property alias maximumLineCount: log.maximumLineCount

    width: 1000
    height: 560
    minimumWidth: 640
    minimumHeight: 260
    title: "Text Viewer"
    color: system.window

    // A normal, resizable window. DsAppBase registers it with DsToolWindows,
    // which keeps it above the application only and remembers where it was.
    flags: Qt.Window

    palette.window: system.window
    palette.windowText: system.windowText
    palette.base: system.base
    palette.alternateBase: system.alternateBase
    palette.text: system.text
    palette.button: system.button
    palette.buttonText: system.buttonText
    palette.highlight: system.highlight
    palette.highlightedText: system.highlightedText
    palette.accent: system.accent
    palette.light: system.light
    palette.midlight: system.midlight
    palette.mid: system.mid
    palette.dark: system.dark
    palette.placeholderText: system.placeholderText

    SystemPalette {
        id: system
    }

    // Colours, following the system theme. The level colours match the settings dialogs.
    QtObject {
        id: theme
        readonly property bool dark: system.window.hslLightness < 0.5
        readonly property color text: system.windowText
        readonly property color muted: Qt.rgba(text.r, text.g, text.b, 0.6)
        readonly property color faint: Qt.rgba(text.r, text.g, text.b, 0.45)
        readonly property color rule: Qt.rgba(text.r, text.g, text.b, 0.12)
        readonly property color border: Qt.rgba(text.r, text.g, text.b, 0.2)
        readonly property color control: Qt.rgba(text.r, text.g, text.b, dark ? 0.06 : 0.03)
        readonly property color controlHover: Qt.rgba(text.r, text.g, text.b, dark ? 0.11 : 0.07)
        readonly property color pill: Qt.rgba(text.r, text.g, text.b, dark ? 0.1 : 0.07)
        readonly property color accent: system.highlight
        readonly property color accentText: system.highlightedText
        readonly property color logBackground: dark ? Qt.darker(system.window, 1.25) : system.base
        readonly property color info: dark ? Qt.lighter(system.highlight, 1.35) : Qt.darker(system.highlight, 1.2)
        readonly property color warning: dark ? "#ffb74d" : "#b26a00"
        readonly property color error: dark ? "#ef5350" : "#c62828"

        function levelColor(level) {
            switch (level) {
            case DsTextFileModel.Error: return error
            case DsTextFileModel.Warning: return warning
            case DsTextFileModel.Info: return info
            default: return faint
            }
        }

        // The icon font Windows ships: Segoe Fluent Icons (Windows 11) or Segoe MDL2 Assets
        // (Windows 10). Elsewhere the icons fall back to plain characters.
        readonly property string iconFont: {
            const families = Qt.fontFamilies()
            if (families.indexOf("Segoe Fluent Icons") >= 0) return "Segoe Fluent Icons"
            if (families.indexOf("Segoe MDL2 Assets") >= 0) return "Segoe MDL2 Assets"
            return ""
        }
        function icon(glyph, fallback) { return iconFont.length > 0 ? glyph : fallback }
    }

    DsTextFileModel {
        id: log
        file: viewer.visible ? viewer.file : ""
        maximumLineCount: 200000
        // A search ignores case and shows only the lines that contain it.
        caseSensitive: false
        matchesOnly: true
        searchText: searchField.text.length > 0 ? searchDelay.pending : ""
    }

    QtObject {
        id: _

        // The selection, as line ids and columns. anchorLine is -1 when nothing is selected.
        property int anchorLine: -1
        property int anchorColumn: 0
        property int cursorLine: -1
        property int cursorColumn: 0

        readonly property bool hasSelection: anchorLine >= 0
                                             && (anchorLine !== cursorLine || anchorColumn !== cursorColumn)
        readonly property int firstLine: Math.min(anchorLine, cursorLine)
        readonly property int lastLine: Math.max(anchorLine, cursorLine)
        readonly property int firstColumn: anchorLine < cursorLine || (anchorLine === cursorLine && anchorColumn <= cursorColumn)
                                           ? anchorColumn : cursorColumn
        readonly property int lastColumn: anchorLine < cursorLine || (anchorLine === cursorLine && anchorColumn <= cursorColumn)
                                          ? cursorColumn : anchorColumn

        // The line at the top of the view before a reset, to return to.
        property int topLine: -1
        // The row of the last search hit, to continue from, which match it is, and its line,
        // which is highlighted.
        property int currentMatch: -1
        property int currentOrdinal: 0
        property int currentLine: -1
        readonly property real charWidth: metrics.averageCharacterWidth

        function clearSelection() {
            anchorLine = -1
            cursorLine = -1
        }

        function selectionStart(lineId, length) {
            if (lineId < firstLine || lineId > lastLine) return -1
            return lineId === firstLine ? Math.min(firstColumn, length) : 0
        }

        function selectionEnd(lineId, length) {
            if (lineId < firstLine || lineId > lastLine) return -1
            return lineId === lastLine ? Math.min(lastColumn, length) : length
        }

        function copy() {
            if (!hasSelection) return
            clipboard.text = log.textBetween(anchorLine, anchorColumn, cursorLine, cursorColumn)
            clipboard.selectAll()
            clipboard.copy()
        }

        function selectAll() {
            if (log.rowCount() === 0) return
            anchorLine = log.lineIdAt(0)
            anchorColumn = 0
            cursorLine = log.lineIdAt(log.rowCount() - 1)
            cursorColumn = 1 << 30
        }

        function find(backwards) {
            if (searchField.text.length === 0) return
            searchDelay.apply()
            let from = currentMatch
            if (from < 0) from = logView.indexAt(0, logView.contentY + 1)
            const row = log.findNext(from, !!backwards)
            currentMatch = row
            currentOrdinal = row < 0 ? 0 : log.matchOrdinal(row)
            currentLine = log.lineIdAt(row)
            if (row < 0) return
            logView.positionViewAtIndex(row, ListView.Contain)
        }

        function clearCurrent() {
            currentMatch = -1
            currentOrdinal = 0
            currentLine = -1
        }

        function scrollToEnd() {
            logView.positionViewAtEnd()
            // Once the rows at the end have their final height, make sure the view is there.
            settle.restart()
        }

        // A line as rich text: the header's timestamp dimmed and its level marked in the level's
        // colour. The characters are the same as the plain line, so positions and selections match.
        function styled(line, level) {
            let m = /^(\d\d\.\d\d\.\d{4} \d\d:\d\d:\d\d(?:\.\d+)?)( )(.)( )/.exec(line)   // DsQt
            let parts = null
            if (m) parts = [m[1], m[2], m[3], m[4]]
            else if ((m = /^(\[[^\]]*\] )(?:(\[[^\]]*\] ))?(\[\w+\])/.exec(line))) {          // spdlog
                if (/^\[\d/.test(line)) parts = [m[1] + (m[2] ?? ""), "", m[3], ""]
                else m = null
            }
            if (!m && (m = /^(\[[^\]]*\] )(DEBUG|INFO|WARN|ERROR|FATAL)(\s+[\d-]+ [\d:,.]+)/.exec(line)))  // log4net
                parts = [m[1], "", m[2], m[3]]
            const color = level === DsTextFileModel.Info ? theme.text : theme.levelColor(level)
            let html
            if (!parts) {
                html = span(escapeHtml(line), color)
            } else {
                const head = parts.join("")
                html = span(escapeHtml(parts[0] + parts[1]), theme.faint)
                     + span(escapeHtml(parts[2]), theme.levelColor(level), true)
                     + span(escapeHtml(parts[3]), theme.faint)
                     + span(escapeHtml(line.substring(head.length)), color)
            }
            // pre-wrap keeps runs of spaces, such as DsQt's debug marker.
            return "<div style=\"white-space:pre-wrap\">" + html + "</div>"
        }

        function escapeHtml(s) {
            return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
        }

        function span(s, color, bold) {
            // Rich text takes solid colours: blend translucent ones into the background.
            const solid = Qt.tint(theme.logBackground, color)
            return "<span style=\"color:" + solid + (bold ? ";font-weight:600" : "") + "\">" + s + "</span>"
        }
    }

    // Scrolls to the end once more after new rows were laid out; wrapped rows only get their
    // real height then.
    Timer {
        id: settle
        interval: 50
        onTriggered: logView.positionViewAtEnd()
    }

    // The search applies a moment after typing stops, so typing stays responsive on a large log.
    Timer {
        id: searchDelay
        property string pending: ""
        interval: 250
        onTriggered: pending = searchField.text
        function apply() { stop(); pending = searchField.text }
    }

    // Copies text to the clipboard. Hidden; TextEdit is the only clipboard access QML has.
    TextEdit {
        id: clipboard
        visible: false
        textFormat: TextEdit.PlainText
    }

    FontMetrics {
        id: metrics
        font: viewer.textFont
    }

    readonly property font textFont: DsToolWindows.fixedFont

    // ── Building blocks ─────────────────────────────────────────────────────────

    /// A glyph of the icon font.
    component Glyph: Text {
        property string glyph
        property string fallback
        text: theme.icon(glyph, fallback)
        font.family: theme.iconFont.length > 0 ? theme.iconFont : DsToolWindows.uiFont.family
        font.pixelSize: 14
        color: theme.text
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: Text.AlignHCenter
    }

    /// A rounded button with an optional icon; `primary` fills it with the accent colour.
    component ActionButton: AbstractButton {
        id: button
        property string glyph
        property string fallback
        property bool primary: false
        property string toolTip

        implicitHeight: 30
        implicitWidth: Math.max(implicitHeight, contentItem.implicitWidth + leftPadding + rightPadding)
        leftPadding: text.length > 0 ? 12 : 0
        rightPadding: text.length > 0 ? 14 : 0
        hoverEnabled: true
        opacity: enabled ? 1 : 0.45
        focusPolicy: Qt.NoFocus

        ToolTip.visible: toolTip.length > 0 && hovered
        ToolTip.text: toolTip
        ToolTip.delay: 600

        contentItem: Row {
            spacing: 8
            Glyph {
                anchors.verticalCenter: parent.verticalCenter
                width: button.text.length > 0 ? implicitWidth : button.width
                visible: button.glyph.length > 0
                glyph: button.glyph
                fallback: button.fallback
                color: button.primary ? theme.accentText : theme.text
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                visible: button.text.length > 0
                text: button.text
                color: button.primary ? theme.accentText : theme.text
            }
        }

        background: Rectangle {
            radius: 4
            color: button.primary ? (button.down ? Qt.darker(theme.accent, 1.15) : button.hovered ? Qt.lighter(theme.accent, 1.1) : theme.accent)
                                  : (button.down || button.hovered ? theme.controlHover : theme.control)
            border.width: 1
            border.color: button.primary ? Qt.darker(theme.accent, 1.1) : theme.border
        }
    }

    /// A checkbox in the given colour, with an optional count pill after its label.
    component Toggle: AbstractButton {
        id: toggle
        property color tint: theme.accent
        property int count: -1

        checkable: true
        hoverEnabled: true
        focusPolicy: Qt.NoFocus
        implicitHeight: 30
        implicitWidth: contentItem.implicitWidth + 6

        contentItem: Row {
            spacing: 8
            leftPadding: 3
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 16
                height: 16
                radius: 3
                color: toggle.checked ? toggle.tint : "transparent"
                border.width: 1
                border.color: toggle.checked ? toggle.tint : (toggle.hovered ? theme.muted : theme.border)
                Glyph {
                    anchors.centerIn: parent
                    visible: toggle.checked
                    glyph: "\uE73E"
                    fallback: "\u2713"
                    font.pixelSize: 11
                    color: theme.dark ? "#1b1b1b" : "white"
                }
            }
            Label {
                anchors.verticalCenter: parent.verticalCenter
                text: toggle.text
                color: theme.text
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                visible: toggle.count >= 0
                height: 18
                width: Math.max(22, countLabel.implicitWidth + 12)
                radius: 9
                color: theme.pill
                Label {
                    id: countLabel
                    anchors.centerIn: parent
                    text: toggle.count
                    color: theme.muted
                    font.pointSize: DsToolWindows.uiFont.pointSize * 0.9
                }
            }
        }
    }

    component Rule: Rectangle {
        color: theme.rule
        implicitHeight: 1
        implicitWidth: 1
    }

    // ── Layout ──────────────────────────────────────────────────────────────────

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // The tool window uses the system's UI font, not the application font.
        // Controls below inherit it from here.
        Control {
            Layout.fillWidth: true
            font: DsToolWindows.uiFont
            padding: 12
            bottomPadding: 10

            contentItem: RowLayout {
                spacing: 8

                TextField {
                    id: searchField
                    Layout.fillWidth: true
                    Layout.minimumWidth: 180
                    Layout.preferredHeight: 30
                    placeholderText: "Search logs"
                    placeholderTextColor: theme.faint
                    color: theme.text
                    selectByMouse: true
                    verticalAlignment: TextInput.AlignVCenter
                    leftPadding: 34
                    rightPadding: (clearButton.visible ? clearButton.width : shortcutBadge.width) + 10
                    onTextChanged: { _.clearCurrent(); searchDelay.restart() }

                    // Keep Escape here: the application quits on Escape otherwise.
                    Keys.onShortcutOverride: (event) => { event.accepted = (event.key === Qt.Key_Escape) }
                    Keys.onEscapePressed: { text = ""; searchDelay.apply() }
                    Keys.onReturnPressed: (event) => _.find(event.modifiers & Qt.ShiftModifier)
                    Keys.onEnterPressed: (event) => _.find(event.modifiers & Qt.ShiftModifier)

                    background: Rectangle {
                        radius: 4
                        color: theme.control
                        border.width: searchField.activeFocus ? 2 : 1
                        border.color: searchField.activeFocus ? theme.accent : theme.border
                    }

                    Glyph {
                        x: 11
                        anchors.verticalCenter: parent.verticalCenter
                        glyph: "\uE721"
                        fallback: "\u2315"
                        color: theme.muted
                    }

                    Rectangle {
                        id: shortcutBadge
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        visible: searchField.text.length === 0
                        width: badgeLabel.implicitWidth + 12
                        height: 20
                        radius: 3
                        color: theme.pill
                        Label {
                            id: badgeLabel
                            anchors.centerIn: parent
                            text: "Ctrl+F"
                            color: theme.muted
                            font.pointSize: DsToolWindows.uiFont.pointSize * 0.9
                        }
                    }

                    // Clears the search.
                    AbstractButton {
                        id: clearButton
                        anchors.right: parent.right
                        anchors.rightMargin: 4
                        anchors.verticalCenter: parent.verticalCenter
                        visible: searchField.text.length > 0
                        width: 24
                        height: 22
                        hoverEnabled: true
                        focusPolicy: Qt.NoFocus
                        ToolTip.visible: hovered
                        ToolTip.text: "Clear search (Escape)"
                        ToolTip.delay: 600
                        onClicked: {
                            searchField.text = ""
                            searchDelay.apply()
                            searchField.forceActiveFocus()
                        }
                        background: Rectangle {
                            radius: 3
                            color: clearButton.down || clearButton.hovered ? theme.controlHover : "transparent"
                        }
                        contentItem: Glyph {
                            glyph: ""
                            fallback: "✕"
                            font.pixelSize: 11
                            color: clearButton.hovered ? theme.text : theme.muted
                        }
                    }
                }

                ActionButton {
                    glyph: "\uE70E"
                    fallback: "\u25B2"
                    toolTip: "Previous line (Shift+F3)"
                    enabled: log.matchCount > 0
                    onClicked: _.find(true)
                }
                ActionButton {
                    glyph: "\uE70D"
                    fallback: "\u25BC"
                    toolTip: "Next line (F3)"
                    enabled: log.matchCount > 0
                    onClicked: _.find(false)
                }
                Label {
                    Layout.minimumWidth: 64
                    leftPadding: 4
                    color: log.searchText.length > 0 && log.matchCount === 0 ? theme.error : theme.muted
                    text: log.searchText.length === 0 ? ""
                        : log.matchCount === 0 ? "No matches"
                        : _.currentOrdinal > 0 ? _.currentOrdinal + " of " + log.matchCount + (log.matchCount === 1 ? " line" : " lines")
                        : log.matchCount === 1 ? "1 line" : log.matchCount + " lines"
                }

                Item { Layout.fillWidth: true; Layout.maximumWidth: 40 }

                ActionButton {
                    text: "Open folder"
                    glyph: "\uE838"
                    enabled: log.file.length > 0
                    onClicked: log.showInFolder()
                }
                ActionButton {
                    text: "Open in editor"
                    glyph: "\uE8A7"
                    primary: true
                    enabled: log.fileExists
                    onClicked: log.openFile()
                }
            }
        }

        Rule { Layout.fillWidth: true }

        Control {
            Layout.fillWidth: true
            font: DsToolWindows.uiFont
            leftPadding: 12
            rightPadding: 12
            topPadding: 6
            bottomPadding: 6

            contentItem: RowLayout {
                spacing: 14

                Repeater {
                    model: [
                        { name: "Debug", flag: DsTextFileModel.Debug },
                        { name: "Info", flag: DsTextFileModel.Info },
                        { name: "Warning", flag: DsTextFileModel.Warning },
                        { name: "Error", flag: DsTextFileModel.Error }
                    ]
                    delegate: Toggle {
                        required property var modelData
                        required property int index
                        text: modelData.name
                        count: log.levelCounts[index] ?? 0
                        tint: modelData.flag === DsTextFileModel.Warning ? theme.warning
                            : modelData.flag === DsTextFileModel.Error ? theme.error : theme.accent
                        checked: (log.levels & modelData.flag) !== 0
                        onToggled: log.levels = checked ? (log.levels | modelData.flag) : (log.levels & ~modelData.flag)
                    }
                }

                Rule { Layout.preferredHeight: 20 }

                Toggle {
                    id: wordWrap
                    text: "Word wrap"
                    checked: true
                }
                Toggle {
                    id: autoScroll
                    text: "Auto-scroll"
                    checked: true
                    onToggled: if (checked) _.scrollToEnd()
                }

                Item { Layout.fillWidth: true }
            }
        }

        Rule { Layout.fillWidth: true }

        // ── The log ─────────────────────────────────────────────────────────────

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: theme.logBackground

            ListView {
                id: logView
                anchors.fill: parent
                anchors.topMargin: 6
                clip: true
                model: log
                reuseItems: true
                boundsBehavior: Flickable.StopAtBounds
                // Mouse drags select text (the selector below keeps them); scroll with the wheel,
                // the scroll bars or the keyboard.
                focus: true

                // Without word wrap, rows are as wide as the longest one and the view scrolls sideways.
                flickableDirection: wordWrap.checked ? Flickable.VerticalFlick : Flickable.HorizontalAndVerticalFlick
                contentWidth: wordWrap.checked ? width : Math.max(width, log.longestRow * _.charWidth + 40)

                ScrollBar.vertical: ScrollBar { id: vbar; z: 2; policy: ScrollBar.AsNeeded }
                ScrollBar.horizontal: ScrollBar { id: hbar; z: 2; policy: ScrollBar.AsNeeded; visible: !wordWrap.checked }

                Keys.onPressed: (event) => {
                    if (event.matches(StandardKey.SelectAll)) { _.selectAll(); event.accepted = true }
                    else if (event.key === Qt.Key_End && (event.modifiers & Qt.ControlModifier)) { _.scrollToEnd(); event.accepted = true }
                    else if (event.key === Qt.Key_Home && (event.modifiers & Qt.ControlModifier)) { positionViewAtBeginning(); event.accepted = true }
                    else if (event.key === Qt.Key_PageDown) { scrollBy(height * 0.9); event.accepted = true }
                    else if (event.key === Qt.Key_PageUp) { scrollBy(-height * 0.9); event.accepted = true }
                    else if (event.key === Qt.Key_Down) { scrollBy(_.charWidth * 2.4); event.accepted = true }
                    else if (event.key === Qt.Key_Up) { scrollBy(-_.charWidth * 2.4); event.accepted = true }
                }

                function scrollBy(dy) {
                    contentY = Math.max(originY, Math.min(contentY + dy, originY + contentHeight - height))
                }

                delegate: Item {
                    id: row
                    required property int index
                    required property string display
                    required property int level
                    required property int lineId
                    readonly property alias textItem: line
                    readonly property bool flagged: level === DsTextFileModel.Warning || level === DsTextFileModel.Error

                    width: wordWrap.checked ? ListView.view.width : ListView.view.contentWidth
                    height: line.height + 2

                    // The line the search arrows went to.
                    Rectangle {
                        anchors.fill: parent
                        visible: row.lineId === _.currentLine
                        color: Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.28)
                        border.width: 1
                        border.color: theme.accent
                    }

                    // Warnings and errors: a tint and a bar in the level's colour.
                    Rectangle {
                        anchors.fill: parent
                        visible: row.flagged && row.lineId !== _.currentLine
                        color: Qt.rgba(tint.r, tint.g, tint.b, theme.dark ? 0.1 : 0.08)
                        readonly property color tint: theme.levelColor(row.level)
                        Rectangle {
                            width: 3
                            height: parent.height
                            color: parent.tint
                        }
                    }

                    // Search hits.
                    Repeater {
                        model: {
                            const needle = log.searchText
                            if (needle.length === 0) return []
                            const hay = log.caseSensitive ? row.display : row.display.toLowerCase()
                            const n = log.caseSensitive ? needle : needle.toLowerCase()
                            const hits = []
                            for (let i = hay.indexOf(n); i >= 0 && hits.length < 100; i = hay.indexOf(n, i + n.length))
                                hits.push(i)
                            return hits
                        }
                        delegate: Rectangle {
                            required property int modelData
                            readonly property rect from: line.positionToRectangle(modelData)
                            readonly property rect to: line.positionToRectangle(modelData + log.searchText.length)
                            x: line.x + from.x
                            y: line.y + from.y
                            width: to.y === from.y ? to.x - from.x : line.width - from.x
                            height: from.height
                            radius: 2
                            color: "#f5c518"
                            opacity: 0.45
                        }
                    }

                    TextEdit {
                        id: line
                        x: 14
                        y: 1
                        width: parent.width - 28
                        text: _.styled(row.display, row.level)
                        textFormat: TextEdit.RichText
                        readOnly: true
                        activeFocusOnPress: false
                        selectByMouse: false
                        persistentSelection: true
                        wrapMode: wordWrap.checked ? TextEdit.WrapAnywhere : TextEdit.NoWrap
                        font: viewer.textFont
                        selectionColor: theme.accent
                        selectedTextColor: theme.accentText
                        color: theme.text

                        readonly property int selStart: _.selectionStart(row.lineId, length)
                        readonly property int selEnd: _.selectionEnd(row.lineId, length)
                        onSelStartChanged: applySelection()
                        onSelEndChanged: applySelection()
                        onTextChanged: applySelection()
                        Component.onCompleted: applySelection()
                        function applySelection() {
                            if (selStart < 0 || selEnd <= selStart) deselect()
                            else select(selStart, selEnd)
                        }
                    }

                    ListView.onReused: line.applySelection()
                }

                // Text selection by mouse, across rows.
                MouseArea {
                    id: selector
                    parent: logView
                    anchors.fill: parent
                    anchors.rightMargin: vbar.visible ? vbar.width : 0
                    anchors.bottomMargin: hbar.visible ? hbar.height : 0
                    z: 1
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    // Keep the ListView from turning a selection drag into a flick.
                    preventStealing: true
                    cursorShape: Qt.IBeamCursor

                    property point last

                    // Returns the line id and column under (x, y), in this item's coordinates.
                    function hit(x, y) {
                        const count = logView.count
                        if (count === 0) return null
                        const p = mapToItem(logView.contentItem, x, y)
                        let index = logView.indexAt(p.x, p.y)
                        let atEnd = false
                        if (index < 0) {
                            // Above the first row or below the last one.
                            index = y < 0 || p.y < logView.originY ? logView.indexAt(p.x, logView.contentY + 1) : count - 1
                            atEnd = !(y < 0 || p.y < logView.originY)
                            if (index < 0) index = atEnd ? count - 1 : 0
                        }
                        const item = logView.itemAtIndex(index)
                        if (!item) return null
                        if (atEnd) return { line: item.lineId, column: item.textItem.length }
                        const t = mapToItem(item.textItem, x, y)
                        return { line: item.lineId, column: item.textItem.positionAt(t.x, Math.max(0, Math.min(t.y, item.textItem.height - 1))) }
                    }

                    onPressed: (mouse) => {
                        logView.forceActiveFocus()
                        if (mouse.button === Qt.RightButton) {
                            contextMenu.popup()
                            return
                        }
                        const h = hit(mouse.x, mouse.y)
                        if (!h) { _.clearSelection(); return }
                        if ((mouse.modifiers & Qt.ShiftModifier) && _.anchorLine >= 0) {
                            _.cursorLine = h.line; _.cursorColumn = h.column
                        } else {
                            _.anchorLine = h.line; _.anchorColumn = h.column
                            _.cursorLine = h.line; _.cursorColumn = h.column
                        }
                        last = Qt.point(mouse.x, mouse.y)
                    }
                    onPositionChanged: (mouse) => {
                        if (!(mouse.buttons & Qt.LeftButton)) return
                        last = Qt.point(mouse.x, mouse.y)
                        extend()
                    }
                    onDoubleClicked: (mouse) => {
                        if (mouse.button !== Qt.LeftButton) return
                        const h = hit(mouse.x, mouse.y)
                        if (!h) return
                        _.anchorLine = h.line; _.anchorColumn = 0
                        _.cursorLine = h.line; _.cursorColumn = 1 << 30
                    }
                    // Let the ListView scroll.
                    onWheel: (wheel) => { wheel.accepted = false }

                    function extend() {
                        const h = hit(last.x, last.y)
                        if (!h) return
                        _.cursorLine = h.line
                        _.cursorColumn = h.column
                    }

                    // Scrolls while dragging past the top or bottom edge.
                    Timer {
                        interval: 30
                        repeat: true
                        running: selector.pressed && (selector.last.y < 0 || selector.last.y > selector.height)
                        onTriggered: {
                            const dy = selector.last.y < 0 ? selector.last.y : selector.last.y - selector.height
                            logView.scrollBy(Math.max(-80, Math.min(80, dy)))
                            selector.extend()
                        }
                    }
                }

                Menu {
                    id: contextMenu
                    MenuItem { text: "Copy"; enabled: _.hasSelection; onTriggered: _.copy() }
                    MenuItem { text: "Select All"; onTriggered: _.selectAll() }
                    MenuSeparator {}
                    MenuItem { text: "Scroll to End"; onTriggered: _.scrollToEnd() }
                }
            }

            Label {
                anchors.centerIn: parent
                z: 3
                visible: logView.count === 0
                font: DsToolWindows.uiFont
                color: theme.muted
                text: log.loading ? "Loading\u2026"
                    : !log.fileExists ? "The file does not exist (yet)."
                    : log.lineCount > 0 ? "No lines match the filter." : "The file is empty."
            }

            // With auto-scroll on, show the newest line whenever lines are added.
            Connections {
                target: log
                function onModelAboutToBeReset() {
                    _.topLine = log.lineIdAt(logView.indexAt(0, logView.contentY + 1))
                }
                function onContentUpdated() {
                    if (autoScroll.checked) Qt.callLater(_.scrollToEnd)
                }
                function onModelReset() {
                    _.clearCurrent()
                    if (autoScroll.checked) Qt.callLater(_.scrollToEnd)
                    else if (_.topLine >= 0) {
                        // A filter change: keep the lines that were in view.
                        const row = log.rowForLineId(_.topLine)
                        Qt.callLater(() => logView.positionViewAtIndex(Math.min(row, logView.count - 1), ListView.Beginning))
                    }
                }
            }
        }

        Rule { Layout.fillWidth: true }

        // ── Status ──────────────────────────────────────────────────────────────

        Control {
            Layout.fillWidth: true
            font: DsToolWindows.uiFont
            padding: 8
            leftPadding: 12
            rightPadding: 14

            contentItem: RowLayout {
                spacing: 10
                Glyph {
                    glyph: !log.fileExists && !log.loading && log.file.length > 0 ? "\uE7BA" : "\uE8A5"
                    fallback: ""
                    color: !log.fileExists && !log.loading && log.file.length > 0 ? theme.error : theme.muted
                }
                Label {
                    Layout.fillWidth: true
                    elide: Text.ElideMiddle
                    color: !log.fileExists && !log.loading && log.file.length > 0 ? theme.error : theme.text
                    text: log.file.length === 0 ? "No file"
                        : log.loading ? "Loading " + log.file + "\u2026"
                        : !log.fileExists ? "File not found: " + log.file
                        : log.file
                }
                Label {
                    visible: log.fileExists && !log.loading
                    color: theme.muted
                    text: {
                        let s = logView.count + " of " + log.lineCount + " lines"
                        if (log.lineCount >= log.maximumLineCount) s += " (last " + log.maximumLineCount + ")"
                        return s
                    }
                }
            }
        }
    }

    Shortcut {
        sequences: [StandardKey.Find]
        onActivated: { searchField.forceActiveFocus(); searchField.selectAll() }
    }
    Shortcut {
        sequences: [StandardKey.FindNext]
        onActivated: _.find(false)
    }
    Shortcut {
        sequences: [StandardKey.FindPrevious]
        onActivated: _.find(true)
    }
    Shortcut {
        sequences: [StandardKey.Copy]
        enabled: !searchField.activeFocus
        onActivated: _.copy()
    }
}

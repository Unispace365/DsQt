pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import QtQuick.Layouts
import Dsqt.Core
import Dsqt.Waffles

// Reusable Content Launcher panel (Phase-2b.2 visuals).
//
// Bridge-agnostic: the launcher is driven entirely by a generic `model` object that exposes the
// adapter contract documented below. Apps provide their own adapter (e.g. `DsContentLauncherModel`
// from `Dsqt.Bridge`).
//
// Required `model` shape:
//   - displayedItems  : array of items { uid, title, kind, thumbnail, media, hasChildren, record }
//   - currentPlaylist : item or null (rendered at the top when present)
//   - path            : array of items (breadcrumb)
//   - atRoot          : bool
//   - enter(item)     : drill into a folder/playlist
//   - back()          : pop one level
//
// On a leaf-row tap the launcher emits `openRequested(item)` so the app can map it to the right
// viewer (image/video/pdf/web etc.) and call `stage.openViewer`. On a hasChildren-row tap it
// calls `model.enter(item)`, and the list re-binds to `model.displayedItems`.
//
// Standard icons are bundled with Waffles. Use iconDirectory or iconOverrides for branding.
DsViewer {
    id: root
    viewerType: DsViewer.ViewerType.Launcher

    // Stage reference, populated by the stage when it instantiates the launcher.
    required property var stage

    // The bridge-agnostic data adapter (see contract above).
    property var model: null
    property var searchFilters: root.model && root.model.searchFilters !== undefined
        ? root.model.searchFilters : [
            { label: qsTr("All") },
            { label: qsTr("Images"), kinds: ["image"] },
            { label: qsTr("Video"), kinds: ["video"] },
            { label: qsTr("PDF"), kinds: ["pdf"] },
            { label: qsTr("Web"), kinds: ["weblink"] },
            { label: qsTr("Folders"), kinds: ["folder", "playlist"] }
        ]

    // Emitted when a leaf (non-folder/non-playlist) row is tapped.
    signal openRequested(var item)

    // Show / hide. The close button hides; the stage's double-tap re-shows + repositions.
    property bool shown: true
    opacity: shown ? 1 : 0
    visible: opacity > 0
    Behavior on opacity { NumberAnimation { duration: 250; easing.type: Easing.OutCubic } }

    DsSettingsProxy {
        id: launcherSettings
        target: "app_settings"
        prefix: "waffles.launcher"
    }
    // Settings supply defaults; ordinary QML assignments override them per instance.
    property string title: launcherSettings.getString("title", qsTr("Content Launcher"))
    property string fontFamily: launcherSettings.getString("fontFamily", "Roboto")
    property real uiScale: launcherSettings.getFloat("uiScale", 1.0)
    property real textScale: launcherSettings.getFloat("textScale", 1.0)
    property real fontSizeOffset: launcherSettings.getFloat("fontSizeOffset", 0.0)
    // Named overrides are authored units; existing dimension properties remain resolved pixels.
    property var metrics: launcherSettings.getObj("metrics", ({}))
    property real rowHeight: metric("rowMinimumHeight", launcherSettings.getFloat("rowHeight", 52))
    property DsSizing _globalSizing: DsSizing {}
    readonly property DsSizing sizing: DsSizing {
        baseSizing: root.stage && root.stage.sizing ? root.stage.sizing : root._globalSizing
        uiScale: root.uiScale
        fontScale: isFinite(root.textScale) ? Math.max(0.5, root.textScale) : 1
        fontSizeOffset: root.fontSizeOffset
    }
    // Visibility only: either mode remains accessible through viewMode / stage.showLauncher().
    property bool contentTabVisible: launcherSettings.getBool("contentTabVisible", true)
    property bool searchTabVisible: launcherSettings.getBool("searchTabVisible", true)
    property string iconDirectory: launcherSettings.getString("iconDirectory", "")
    property var iconOverrides: launcherSettings.getObj("icons", ({}))
    property Component headerComponent: Component { DsLauncherHeader {} }
    property Component rowComponent: Component { DsLauncherRow {} }

    function fontSize(size) {
        return root.sizing.fontSize(size);
    }

    function dp(size) { return root.sizing.dp(size); }

    function metricValue(name, fallback) {
        const value = root.metrics ? root.metrics[name] : undefined;
        return typeof value === "number" && isFinite(value) && value >= 0 ? value : fallback;
    }

    function metric(name, fallback) { return root.dp(root.metricValue(name, fallback)); }
    function fontMetric(name, fallback) { return root.fontSize(root.metricValue(name, fallback)); }

    // Top-of-panel browsing/search toggle.
    property string viewMode: "content"

    // Panel dimensions follow the stage context and optional canvas-fit compensation.
    viewerWidth: root.dp(launcherSettings.getFloat("width", 453))
    viewerHeight: root.dp(launcherSettings.getFloat("height", 762))
    width: viewerWidth
    height: viewerHeight

    // Initial position — centred horizontally near the top of the stage.
    // Also re-establish the opacity binding: the stage's createObject(...) passes
    // {"opacity": 1, ...} when instantiating the launcher, which replaces the declarative
    // `opacity: shown ? 1 : 0` binding above with a constant. Without this re-bind the close
    // button's `shown = false` does nothing visible.
    Component.onCompleted: {
        if (parent) {
            x = Math.round(parent.width / 2 - width / 2);
            y = root.dp(100);
        }
        opacity = Qt.binding(() => root.shown ? 1 : 0);
    }

    // Glass config — defaults from the stage (which falls back to DsTheme). The launcher panel
    // uses a stronger tint than the media chrome (0.9 vs 0.8 per Figma).
    property bool  glassEnabled:     stage ? stage.glassEnabled : true
    property color glassTint:        stage ? stage.glassTint : DsTheme.surface
    property real  glassTintOpacity: 0.9
    property real  glassBlur:        stage ? stage.glassBlur : DsTheme.glassBlur
    property int   glassBlurMax:     stage ? stage.glassBlurMax : DsTheme.glassBlurMax
    property real  glassBlurMultiplier: stage ? stage.glassBlurMultiplier : DsTheme.glassBlurMultiplier
    property real  glassRadius:      root.dp(20)
    property color glassBorderColor: stage ? stage.glassBorderColor : DsTheme.stroke
    property real  glassBorderWidth: stage ? stage.glassBorderWidth : DsTheme.glassBorderWidth

    // Glass context — bundles `source: backdropSource` (the stage's slot, assigned by
    // DsWaffleStage.rebuildGlass) + the viewer's own coords so DsGlassBackground can self-sample
    // its slice via mapToItem. `refresh` re-triggers the slice computation when the launcher is
    // dragged.
    QtObject {
        id: glassContext
        property Item  source: root.backdropSource
        property Item  viewerItem: root
        property real  viewerX: root.x
        property real  viewerY: root.y
        property bool  enabled: root.glassEnabled
        property color tint: root.glassTint
        property real  tintOpacity: root.glassTintOpacity
        property real  blur: root.glassBlur
        property int   blurMax: root.glassBlurMax
        property real  blurMultiplier: root.glassBlurMultiplier
        property color borderColor: root.glassBorderColor
        property real  borderWidth: root.glassBorderWidth
        property real  radius: root.glassRadius
        property real  refresh: root.x + root.y + root.width + root.height
    }

    // Resolve an icon URL by short name (no extension).
    function iconSource(name) {
        const override = root.iconOverrides ? root.iconOverrides[name] : "";
        if (override) return Ds.env.expandUrl(override.toString());
        const directory = root.iconDirectory
            || "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/content_launcher";
        return Ds.env.expandUrl(directory.replace(/\/+$/, "") + "/" + name + ".svg");
    }

    // Map an item's kind to the leading icon name. Used when a drillable item has no thumbnail.
    // Falls back to "folder" so unmapped drillable kinds still render a sensible icon.
    function _leadingIconFor(kind) {
        if (kind === "folder")   return "folder";
        if (kind === "playlist") return "playlist";
        return "folder";
    }

    // Map an item's kind to the trailing type icon (for media leaves).
    function _typeIconFor(kind) {
        if (kind === "image")   return "image";
        if (kind === "video")   return "video";
        if (kind === "pdf")     return "pdf";
        if (kind === "weblink") return "weblink";
        return "";
    }

    // Order-insensitive equality for the search-filter kind arrays (drives chip active-state).
    function _kindsEqual(a, b) {
        const aa = (a || []).slice().sort();
        const bb = (b || []).slice().sort();
        if (aa.length !== bb.length) return false;
        for (let i = 0; i < aa.length; ++i) if (aa[i] !== bb[i]) return false;
        return true;
    }

    // -----------------------------------------------------------------------------------------
    // Reusable inline components.
    // -----------------------------------------------------------------------------------------

    // A search type-filter chip. Single-select: tapping sets the model's searchKinds to this
    // chip's `kinds` ([] for "All"); active when the model's current filter matches.
    component FilterChip: Rectangle {
        id: chip
        property string label
        property var kinds: []
        property var typeUids: []
        property var targetModel: null
        readonly property bool active: chip.targetModel
            ? root._kindsEqual(chip.targetModel.searchKinds, chip.kinds)
              && root._kindsEqual(chip.targetModel.searchTypeUids || [], chip.typeUids) : false
        implicitHeight: Math.max(root.dp(32), chipText.implicitHeight + root.dp(12))
        implicitWidth: Math.min(chipText.implicitWidth + root.dp(28), parent ? parent.width : Infinity)
        radius: root.dp(16)
        color: chip.active ? DsTheme.selectedSurface : DsTheme.surfaceVariant
        border.color: DsTheme.stroke
        border.width: chip.active ? 0 : 1
        Text {
            id: chipText
            anchors.centerIn: parent
            width: Math.max(0, parent.width - root.dp(28))
            elide: Text.ElideRight
            horizontalAlignment: Text.AlignHCenter
            text: chip.label
            color: chip.active ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
            font.family: root.fontFamily
            font.pixelSize: root.fontMetric("filterFontSize", 13)
        }
        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            // Let the list scroll, but keep background PDF handlers from stealing the tap.
            grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.ApprovesTakeOverByItems
            onTapped: {
                if (!chip.targetModel) return;
                if (typeof chip.targetModel.setSearchFilter === "function")
                    chip.targetModel.setSearchFilter({ kinds: chip.kinds, typeUids: chip.typeUids });
                else chip.targetModel.searchKinds = chip.kinds;
            }
        }
    }

    // The host retains input behavior when applications replace the row drawing.
    component LauncherRow: Item {
        id: lrow
        property var item: null
        property bool selected: false
        signal activated()
        implicitHeight: Math.max(root.rowHeight, rowVisual.status === Loader.Ready && rowVisual.item ? rowVisual.item.implicitHeight : 0)
        clip: true
        Loader {
            id: rowVisual
            anchors.fill: parent
            sourceComponent: root.rowComponent
            onLoaded: {
                if ("launcher" in item) item.launcher = Qt.binding(() => root);
                if ("entry" in item) item.entry = Qt.binding(() => lrow.item);
                if ("selected" in item) item.selected = Qt.binding(() => lrow.selected);
            }
        }
        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.ApprovesTakeOverByItems
            onTapped: lrow.activated()
        }
    }

    // -----------------------------------------------------------------------------------------
    // The panel.
    // -----------------------------------------------------------------------------------------

    // Panel input stays behind rows, fields, and the keyboard.
    HoverHandler { blocking: true }
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: event => { event.accepted = true }
    }
    MultiPointTouchArea {
        anchors.fill: parent
        mouseEnabled: false
        onGestureStarted: gesture => { if (gesture.touchPoints.length > 1) gesture.grab() }
    }

    DsGlassBackground {
        anchors.fill: parent
        context: glassContext
        topLeftRadius: root.dp(20)
        topRightRadius: root.dp(20)
        bottomLeftRadius: root.dp(20)
        bottomRightRadius: root.dp(20)
        fallbackColor: Qt.rgba(DsTheme.surface.r, DsTheme.surface.g, DsTheme.surface.b, 0.9)
    }

    // --- Header: title + tab pills + drag handle. -----------------------------------------------
    Item {
        id: header
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: headerVisual.status === Loader.Ready && headerVisual.item ? headerVisual.item.implicitHeight : 0

        // Keep multi-touch on replacement headers from reaching viewers underneath.
        PinchHandler {
            target: null
            minimumPointCount: 2
            maximumPointCount: 10
            grabPermissions: PointerHandler.CanTakeOverFromAnything
        }
        // Keep the entire header draggable, including padding, with any visual.
        DragHandler {
            target: root
            enabled: !panelDrag.enabled
        }
        Loader {
            id: headerVisual
            focus: true
            anchors.fill: parent
            sourceComponent: root.headerComponent
            onLoaded: if ("launcher" in item) item.launcher = Qt.binding(() => root)
        }
        Connections {
            target: headerVisual.item
            ignoreUnknownSignals: true
            function onViewModeRequested(mode) {
                if (mode === "content" || mode === "search") root.viewMode = mode;
            }
        }
    }

    // Drag from anywhere on the panel — PointerHandlers cooperate with the more-specific
    // TapHandlers (rows, tabs, close button) and the ListView's internal Flickable, so:
    //   - tap on a row / tab / close → that handler activates;
    //   - touch-drag inside the list → list scrolls;
    //   - touch-drag on any other empty space (header, section labels, breadcrumb, padding,
    //     gutters, around the close button) → the launcher itself drags.
    // Disabled while the docked keyboard is up: this root handler would otherwise steal the
    // press-hold-drag the virtual keyboard uses to pick alternate (long-press) keys, moving the
    // launcher instead of selecting the character. The header handler stays available.
    DragHandler {
        id: panelDrag
        target: root
        enabled: !(keyboardLoader.status === Loader.Ready && keyboardLoader.item && keyboardLoader.item.panelActive)
    }

    // --- Body: Loader between Content and Search panes. ----------------------------------------
    Item {
        id: bodyArea
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: keyboardArea.top
        anchors.topMargin: root.dp(16)
        anchors.bottomMargin: root.dp(12)

        Loader {
            anchors.fill: parent
            sourceComponent: (root.viewMode === "content") ? contentPane : searchPane
        }
    }

    // --- Docked virtual keyboard (search mode). -------------------------------------------------
    // Sits just above the close button; bodyArea's bottom anchors to its top so the results list
    // gives up space while the keyboard is up. Only loaded in search mode — all InputPanels in a
    // window share one InputContext, so we keep at most one active (see DsVirtualKeyboard note).
    Item {
        id: keyboardArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: closeBtn.top
        anchors.leftMargin: root.dp(8)
        anchors.rightMargin: root.dp(8)
        anchors.bottomMargin: root.dp(6)
        clip: true
        height: (root.viewMode === "search" && keyboardLoader.item && keyboardLoader.item.panelActive)
                ? keyboardLoader.item.panelHeight : 0
        Behavior on height { NumberAnimation { duration: 200; easing.type: Easing.OutCubic } }

        Loader {
            id: keyboardLoader
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            // Gated off while the stage's floating keyboard is shown — one InputPanel at a time.
            // Also gated on the launcher being on-screen, so closing the launcher while search is
            // open tears the InputPanel down (the keyboard capture ends with it).
            active: root.visible && root.viewMode === "search"
                    && !(root.stage && root.stage.floatingKeyboardShown)
            sourceComponent: keyboardComponent
        }
    }

    Component {
        id: keyboardComponent
        DsVirtualKeyboard {
            stage: root.stage as DsWaffleStage
            baseSizing: root.sizing
        }
    }

    // Content pane: breadcrumb (drilled-in) OR CURRENT PLAYLIST + CONTENT LIBRARY (at root) + list.
    Component {
        id: contentPane
        ColumnLayout {
            spacing: 0

            // Breadcrumb (drilled-in only).
            Item {
                visible: root.model && !root.model.atRoot
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(root.dp(44), root.fontMetric("rowFontSize", 14) + root.dp(16))
                Layout.leftMargin: root.metric("horizontalPadding", 24)
                Layout.rightMargin: root.metric("horizontalPadding", 24)

                RowLayout {
                    anchors.fill: parent
                    spacing: root.dp(12)

                    Rectangle {
                        Layout.preferredWidth: root.dp(32)
                        Layout.preferredHeight: root.dp(32)
                        radius: root.dp(8)
                        color: DsTheme.surfaceVariant
                        DsLauncherIcon {
                            anchors.centerIn: parent
                            sourceSize: root.dp(18)
                            source: root.iconSource("back")
                            color: DsTheme.surfaceText
                        }
                        TapHandler {
                            gesturePolicy: TapHandler.ReleaseWithinBounds
                            // Let the list scroll, but keep background PDF handlers from stealing the tap.
                            grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.ApprovesTakeOverByItems
                            onTapped: if (root.model) root.model.back()
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: {
                            if (!root.model) return "";
                            return root.model.path.map(it => it.title).join("  ›  ");
                        }
                        color: DsTheme.surfaceText
                        font.family: root.fontFamily
                        font.pixelSize: root.fontMetric("rowFontSize", 14)
                        elide: Text.ElideLeft
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            // CURRENT PLAYLIST header (root only, when there is a playlist).
            Text {
                visible: root.model && root.model.atRoot && root.model.currentPlaylist
                         && root.model.currentPlaylist.launcherVisible !== false
                text: "CURRENT PLAYLIST"
                color: Qt.rgba(DsTheme.surfaceText.r, DsTheme.surfaceText.g, DsTheme.surfaceText.b, 0.55)
                font.family: root.fontFamily
                font.pixelSize: root.fontMetric("sectionFontSize", 10)
                font.letterSpacing: 0.5
                font.weight: Font.Light
                Layout.leftMargin: root.metric("horizontalPadding", 24)
                Layout.topMargin: root.dp(4)
                Layout.bottomMargin: root.dp(6)
            }

            // The current-playlist row (root only).
            LauncherRow {
                visible: root.model && root.model.atRoot && root.model.currentPlaylist
                         && root.model.currentPlaylist.launcherVisible !== false
                Layout.fillWidth: true
                item: root.model ? root.model.currentPlaylist : null
                selected: false
                onActivated: {
                    const item = root.model ? root.model.currentPlaylist : null;
                    if (!item) return;
                    if (item.hasChildren) root.model.enter(item);
                    else root.openRequested(item);
                }
            }

            // CONTENT LIBRARY header (root only).
            Text {
                visible: root.model && root.model.atRoot
                text: "CONTENT LIBRARY"
                color: Qt.rgba(DsTheme.surfaceText.r, DsTheme.surfaceText.g, DsTheme.surfaceText.b, 0.55)
                font.family: root.fontFamily
                font.pixelSize: root.fontMetric("sectionFontSize", 10)
                font.letterSpacing: 0.5
                font.weight: Font.Light
                Layout.leftMargin: root.metric("horizontalPadding", 24)
                Layout.topMargin: root.dp(14)
                Layout.bottomMargin: root.dp(6)
            }

            // The list.
            ListView {
                id: list
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 0
                model: root.model ? root.model.displayedItems : []
                boundsBehavior: Flickable.StopAtBounds

                DsContentState {
                    sizing: root.sizing
                    anchors.fill: parent
                    visible: list.count === 0
                    contentState: root.model && (root.model.ready === undefined || root.model.ready)
                        ? "empty" : "loading"
                    title: contentState === "loading" ? qsTr("Loading content")
                        : root.model && !root.model.atRoot ? qsTr("Empty folder") : qsTr("No content available")
                    message: contentState === "loading" ? qsTr("Please wait while content becomes available.")
                        : root.model && !root.model.atRoot ? qsTr("There is no content in this folder. Go back to choose something else.")
                        : qsTr("There is no content in the library for this display.")
                    actionText: root.model && !root.model.atRoot ? qsTr("Go back") : ""
                    onActionRequested: if (root.model) root.model.back()
                }

                delegate: LauncherRow {
                    id: rowItem
                    required property var modelData
                    width: ListView.view ? ListView.view.width : 0
                    item: modelData
                    selected: false
                    onActivated: {
                        if (!root.model || !rowItem.modelData) return;
                        if (rowItem.modelData.hasChildren) root.model.enter(rowItem.modelData);
                        else root.openRequested(rowItem.modelData);
                    }
                }

                ScrollBar.vertical: ScrollBar {
                    width: root.metric("scrollbarWidth", 6)
                    padding: 0
                    policy: ScrollBar.AsNeeded
                    visible: size < 1.0
                    contentItem: Rectangle {
                        implicitWidth: root.metric("scrollbarWidth", 6)
                        radius: width / 2
                        color: DsTheme.track
                    }
                    background: null
                }
            }
        }
    }

    // Search pane (Phase 2c): search field + type filter chips + results list. The field grabs
    // focus on open so the docked virtual keyboard (see keyboardLoader) shows automatically.
    Component {
        id: searchPane
        ColumnLayout {
            spacing: 0

            // Type filter chips (single-select; "All" clears the filter).
            Flow {
                Layout.fillWidth: true
                Layout.leftMargin: root.metric("horizontalPadding", 24)
                Layout.rightMargin: root.metric("horizontalPadding", 24)
                Layout.bottomMargin: root.dp(12)
                spacing: root.dp(8)

                Repeater {
                    model: root.searchFilters
                    delegate: FilterChip {
                        required property var modelData
                        label: modelData.label || ""
                        kinds: modelData.kinds || []
                        typeUids: modelData.typeUids || []
                        targetModel: root.model
                    }
                }
            }

            // Results, with prompt / no-results empty states.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.centerIn: parent
                    width: Math.max(0, parent.width - root.dp(48))
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    visible: resultsList.count === 0
                    text: {
                        if (!root.model) return "";
                        const hasQuery  = ("" + root.model.searchQuery).trim().length > 0;
                        const hasFilter = (root.model.searchKinds || []).length > 0
                                       || (root.model.searchTypeUids || []).length > 0;
                        return (!hasQuery && !hasFilter) ? "Type to search the content library"
                                                         : "No matching content";
                    }
                    color: Qt.rgba(DsTheme.surfaceText.r, DsTheme.surfaceText.g, DsTheme.surfaceText.b, 0.55)
                    font.family: root.fontFamily
                    font.pixelSize: root.fontMetric("rowFontSize", 14)
                }

                ListView {
                    id: resultsList
                    anchors.fill: parent
                    clip: true
                    spacing: 0
                    model: root.model ? root.model.searchResults : []
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: LauncherRow {
                        id: resRow
                        required property var modelData
                        width: resultsList.width
                        item: modelData
                        selected: false
                        onActivated: {
                            if (!root.model || !resRow.modelData) return;
                            if (resRow.modelData.hasChildren) {
                                root.viewMode = "content";
                                root.model.enter(resRow.modelData);
                            } else {
                                root.openRequested(resRow.modelData);
                            }
                        }
                    }

                    ScrollBar.vertical: ScrollBar {
                        width: root.metric("scrollbarWidth", 6)
                        padding: 0
                        policy: ScrollBar.AsNeeded
                        visible: size < 1.0
                        contentItem: Rectangle {
                            implicitWidth: root.metric("scrollbarWidth", 6)
                            radius: width / 2
                            color: DsTheme.track
                        }
                        background: null
                    }
                }
            }

            // Search field — docked at the bottom, just above the keyboard (per Figma). Grabs
            // focus on open so the docked virtual keyboard shows automatically.
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(root.dp(46), root.fontMetric("searchFontSize", 15) + root.dp(24))
                Layout.leftMargin: root.metric("horizontalPadding", 24)
                Layout.rightMargin: root.metric("horizontalPadding", 24)
                Layout.topMargin: root.dp(12)
                Layout.bottomMargin: root.dp(12)

                Rectangle {
                    anchors.fill: parent
                    radius: root.dp(23)
                    color: DsTheme.surfaceVariant
                    border.color: DsTheme.stroke
                    border.width: 1

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: root.dp(16)
                        anchors.rightMargin: root.dp(12)
                        spacing: root.dp(10)

                        DsLauncherIcon {
                            Layout.preferredWidth: root.dp(18)
                            Layout.preferredHeight: root.dp(18)
                            sourceSize: root.dp(18)
                            source: root.iconSource("search")
                            color: Qt.rgba(DsTheme.surfaceText.r, DsTheme.surfaceText.g, DsTheme.surfaceText.b, 0.6)
                        }

                        TextField {
                            id: searchField
                            objectName: "launcherSearchField"
                            Layout.fillWidth: true
                            Layout.alignment: Qt.AlignVCenter
                            placeholderText: "Search content"
                            color: DsTheme.surfaceText
                            placeholderTextColor: Qt.rgba(DsTheme.surfaceText.r, DsTheme.surfaceText.g, DsTheme.surfaceText.b, 0.5)
                            font.family: root.fontFamily
                            font.pixelSize: root.fontMetric("searchFontSize", 15)
                            background: null
                            leftPadding: 0
                            rightPadding: 0
                            verticalAlignment: TextInput.AlignVCenter
                            inputMethodHints: Qt.ImhNoPredictiveText
                            text: root.model ? root.model.searchQuery : ""
                            onTextEdited: if (root.model) root.model.searchQuery = text
                            Component.onCompleted: if (root.visible) searchField.forceActiveFocus()
                            // Tie input focus to the launcher being on-screen: when the launcher
                            // hides (e.g. closed while search is open) drop focus + dismiss the IM
                            // so the keyboard/capture ends; regrab focus when it's shown again.
                            Connections {
                                target: root
                                function onVisibleChanged() {
                                    if (root.visible) {
                                        searchField.forceActiveFocus();
                                    } else {
                                        searchField.focus = false;
                                        Qt.inputMethod.hide();
                                    }
                                }
                            }
                        }

                        DsLauncherIcon {
                            Layout.preferredWidth: root.dp(16)
                            Layout.preferredHeight: root.dp(16)
                            sourceSize: root.dp(16)
                            visible: searchField.text.length > 0
                            source: root.iconSource("close")
                            color: DsTheme.surfaceText
                            // Reset the model too: searchField.clear() is a programmatic change so
                            // it doesn't fire onTextEdited, which is what syncs model.searchQuery.
                            TapHandler {
                                gesturePolicy: TapHandler.ReleaseWithinBounds
                                // Let the list scroll, but keep background PDF handlers from stealing the tap.
                                grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.ApprovesTakeOverByItems
                                onTapped: {
                                    if (root.model) root.model.searchQuery = "";
                                    searchField.clear();
                                    searchField.forceActiveFocus();
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // --- Close button. -------------------------------------------------------------------------
    // Straddles the launcher's bottom border: its centre sits on the bottom edge (half inside, half
    // out), splitting the border the way the fullscreen controller's collapse tab straddles the bar.
    Rectangle {
        id: closeBtn
        objectName: "launcherCloseButton"
        HoverHandler { blocking: true }
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: mouse => { if (mouse.button === Qt.LeftButton) root.shown = false }
            onWheel: event => { event.accepted = true }
        }
        MultiPointTouchArea {
            anchors.fill: parent
            mouseEnabled: false
            onGestureStarted: gesture => { if (gesture.touchPoints.length > 1) gesture.grab() }
            TapHandler {
                acceptedDevices: PointerDevice.TouchScreen
                onTapped: root.shown = false
            }
        }
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.bottom
        width: root.metric("closeButtonSize", 44)
        height: width
        radius: root.dp(8)
        color: DsTheme.surfaceVariant
        border.color: DsTheme.stroke
        border.width: 1

        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Qt.rgba(0, 0, 0, 0.25)
            shadowVerticalOffset: 4
            shadowBlur: 0.6
            shadowOpacity: 1.0
        }

        DsLauncherIcon {
            anchors.centerIn: parent
            sourceSize: root.metric("closeIconSize", 24)
            source: root.iconSource("close")
            color: DsTheme.surfaceText
        }
    }
}

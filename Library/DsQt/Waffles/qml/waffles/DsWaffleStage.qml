import QtQuick
import "ControllerPlacement.js" as ControllerPlacement
import QtQuick.Effects
import QtQuick.VectorImage
import Dsqt.Core
import Dsqt.Waffles

Item {
    id: wafflesRoot
    // Stage overrides replace global defaults; child contexts add relative adjustments.
    readonly property DsSizing sizing: DsSizing {
        id: stageSizing
        uiScale: appSettings.getFloat("sizing.uiScale", DsTheme.uiScale)
        fontScale: appSettings.getFloat("sizing.fontScale", DsTheme.fontScale)
        fontSizeOffset: appSettings.getFloat("sizing.fontSizeOffset", DsTheme.fontSizeOffset)
        compensateCanvasScale: appSettings.getBool("sizing.compensateCanvasScale", false)
        metrics: appSettings.getObj("sizing.metrics", ({}))
    }
    property alias uiScale: stageSizing.uiScale
    property alias fontScale: stageSizing.fontScale
    property alias fontSizeOffset: stageSizing.fontSizeOffset
    // Supplied by the host, excluding deliberate user zoom and OS device pixel ratio.
    property alias canvasScale: stageSizing.canvasScale
    property alias compensateCanvasScale: stageSizing.compensateCanvasScale
    property alias sizingMetrics: stageSizing.metrics

    property Component launcher: Component {
        DsTestLauncher {}
    }
    // Data adapter for the launcher (e.g. ContentLauncherModel). Passed through to the launcher
    // instance as `model` when the stage creates it. Bridge-agnostic — apps wire their own
    // adapter; the launcher just consumes the shape it defines.
    property var launcherModel: null
    // Named layer the launcher is parented into. Apps can set this to "modal3" to keep the
    // launcher above the fullscreen scrim, or to a custom layer added via addLayer() (deferred).
    property string launcherLayer: "modal1"
    property Component viewer: Component {
        TitledMediaViewer {}
    }
    // Replace the whiteboard component or its controls while keeping the drawing API.
    property Component whiteboard: Component {
        Whiteboard {
            shown: false
        }
    }
    readonly property DsWhiteboard activeWhiteboard: whiteboardLoader.item as DsWhiteboard
    readonly property bool whiteboardShown: activeWhiteboard ? activeWhiteboard.shown : false

    function openWhiteboard() {
        if (!wafflesRoot.whiteboard)
            return null;
        whiteboardLoader.active = true;
        if (whiteboardLoader.status !== Loader.Ready || !wafflesRoot.activeWhiteboard)
            return null;
        wafflesRoot.floatingKeyboardShown = false;
        wafflesRoot.activeWhiteboard.shown = true;
        return wafflesRoot.activeWhiteboard;
    }
    function closeWhiteboard(reset = false) {
        if (!wafflesRoot.activeWhiteboard)
            return;
        if (reset)
            wafflesRoot.activeWhiteboard.clear();
        wafflesRoot.activeWhiteboard.close();
    }

    // Per-type fullscreen controllers (shown while a viewer of that type is fullscreen).
    property Component fullscreenController: Component {
        FullscreenController {}
    }
    property Component presentationController: Component {
        PresentationController {}
    }
    // The live controller instance (created lazily, reused across fullscreen sessions).
    property var _fsController: null

    // --- Ambient Playlist
    // A single visible particle field owns the shared flow clock at a time.
    property Item particleBackground: null
    readonly property bool particleBackgroundSuspended: _particleFlowOwner !== null
    property var _particleFlowOwner: null
    property var _particleFlowState: ({})
    property Item _particleBackgroundHome: null
    function acquireParticleFlow(owner) {
        if (wafflesRoot._particleFlowOwner && wafflesRoot._particleFlowOwner !== owner)
            return null;
        const state = wafflesRoot.particleBackground
            ? wafflesRoot.particleBackground.field.flowState() : wafflesRoot._particleFlowState;
        wafflesRoot._particleFlowOwner = owner;
        const bg = wafflesRoot.particleBackground;
        if (bg && "flowOwner" in bg) {
            if (!wafflesRoot._particleBackgroundHome) wafflesRoot._particleBackgroundHome = bg.parent;
            bg.flowOwner = owner;
            bg.parent = owner;
        }
        return state;
    }
    function releaseParticleFlow(owner, state) {
        if (wafflesRoot._particleFlowOwner !== owner) return;
        wafflesRoot._particleFlowState = state;
        const bg = wafflesRoot.particleBackground;
        if (bg && "flowOwner" in bg) {
            bg.parent = wafflesRoot._particleBackgroundHome;
            bg.flowOwner = null;
        } else if (bg) {
            bg.field.restoreFlowState(state);
        }
        wafflesRoot._particleFlowOwner = null;
    }
    property var _ambientPlaylist: null
    readonly property bool ambientShown: _ambientPlaylist !== null
    readonly property bool foregroundPlaybackSuspended: _foregroundPlaybackSuspended
    property bool _foregroundPlaybackSuspended: false

    // --- Playlist (presentation / ambient) ---
    // Full-stage playlist viewer, instantiated into the `presentation` layer by openPlaylist().
    property Component playlistViewer: Component {
        DsPlaylistViewer {}
    }
    // typeUid → Component map for slide templates, supplied by the app (uids are schema-specific;
    // unmapped slides fall back to DsMediaTemplate inside the viewer).
    property var playlistTemplateByTypeUid: ({})
    // The live playlist instance (one at a time), or null.
    property var _activePlaylist: null
    // The presentation controller bound to the active playlist, or null.
    property var _activePresentationController: null
    readonly property bool canShowPresentationController: activePlaylist !== null && !activePlaylist.ambient
        && !ambientShown && !whiteboardShown && presentationController !== null
    Shortcut {
        sequence: "Ctrl+Shift+P"
        autoRepeat: false
        enabled: wafflesRoot.visible && wafflesRoot.canShowPresentationController
        onActivated: wafflesRoot.togglePresentationController()
    }
    // Templates request destinations; the app resolves them without coupling Waffles to Bridge.
    signal playlistRequested(var target)
    signal contentRequested(var target)
    property var _templateMediaGroups: ({})
    property var _slideViewerMoves: []
    property var _slideClosingViewers: []
    function _stopSlideViewerMoves(viewer) {
        const keep = [];
        for (const move of wafflesRoot._slideViewerMoves) {
            if (!move) continue;
            if (!viewer || move.viewer === viewer) {
                move.stop();
                move.destroy();
            } else keep.push(move);
        }
        wafflesRoot._slideViewerMoves = keep;
    }
    function prepareSlideViewers(slide) {
        wafflesRoot._stopSlideViewerMoves(null);
        wafflesRoot._pendingMediaLayout = "";
        wafflesRoot.mediaLayoutDelay.stop();
        if (!slide || !slide.layout)
            wafflesRoot.syncSlideViewers([], wafflesRoot, 0);
    }
    function syncSlideViewers(entries, canvas, duration) {
        wafflesRoot._stopSlideViewerMoves(null);
        const claimed = [];
        const closing = wafflesRoot._slideClosingViewers.filter(viewer => viewer);
        wafflesRoot._slideClosingViewers = closing;
        const key = media => media && media.filepath
            ? JSON.stringify([String(media.filepath), media.type || ""]) : "";
        for (const viewer of wafflesRoot.mediaViewers.slice()) {
            if (closing.indexOf(viewer) >= 0) continue;
            const media = viewer.model ? viewer.model.media : null;
            const index = entries.findIndex((entry, i) => claimed.indexOf(i) < 0
                && key(media) && key(entry.media) === key(media));
            if (index < 0) {
                wafflesRoot.closeViewer(viewer);
                continue;
            }
            claimed.push(index);
            if (viewer === wafflesRoot._fullscreenViewer) {
                _fsAnim.stop();
                const point = viewerLayer.mapFromItem(viewer.parent, viewer.x, viewer.y);
                viewer.parent = viewerLayer;
                viewer.x = point.x;
                viewer.y = point.y;
                viewer.fullscreen = false;
                wafflesRoot._fullscreenViewer = null;
                wafflesRoot._fsOriginalParent = null;
                wafflesRoot._scrimShown = false;
                wafflesRoot._hideController();
            }
            const entry = entries[index];
            const rect = viewer.parent.mapFromItem(canvas, entry.x * canvas.width,
                entry.y * canvas.height, entry.w * canvas.width, entry.h * canvas.height);
            const oldWidth = viewer.viewerWidth, oldHeight = viewer.viewerHeight;
            viewer.sizeToMedia = false;
            viewer.matchAspectRatio = false;
            viewer.minWidth = Math.min(viewer.minWidth, rect.width);
            viewer.minHeight = Math.min(viewer.minHeight, rect.height);
            viewer.maxWidth = Math.max(viewer.maxWidth, rect.width);
            viewer.maxHeight = Math.max(viewer.maxHeight, rect.height);
            viewer.viewerWidth = oldWidth;
            viewer.viewerHeight = oldHeight;
            const move = slideViewerMove.createObject(wafflesRoot, {
                viewer: viewer, destination: rect, durationMs: Math.max(0, duration)});
            if (move) {
                wafflesRoot._slideViewerMoves.push(move);
                move.start();
            }
        }
        wafflesRoot.rebuildGlass();
        return claimed;
    }
    Component {
        id: slideViewerMove
        ParallelAnimation {
            id: move
            required property Item viewer
            required property rect destination
            property int durationMs: 0
            NumberAnimation { target: move.viewer; property: "x"; to: move.destination.x; duration: move.durationMs; easing.type: Easing.InOutQuad }
            NumberAnimation { target: move.viewer; property: "y"; to: move.destination.y; duration: move.durationMs; easing.type: Easing.InOutQuad }
            NumberAnimation { target: move.viewer; property: "viewerWidth"; to: move.destination.width; duration: move.durationMs; easing.type: Easing.InOutQuad }
            NumberAnimation { target: move.viewer; property: "viewerHeight"; to: move.destination.height; duration: move.durationMs; easing.type: Easing.InOutQuad }
        }
    }
    function openTemplateMedia(item, placement) {
        const p = placement || {};
        if (p.closeGroup) {
            for (const viewer of (wafflesRoot._templateMediaGroups[p.closeGroup] || []))
                if (viewer) wafflesRoot.closeViewer(viewer);
            delete wafflesRoot._templateMediaGroups[p.closeGroup];
            return;
        }
        if (!item || !item.media) return;
        const props = Object.assign({model: {title: item.title || "", media: item.media},
            stage: wafflesRoot, matchAspectRatio: true, mediaFillMode: Image.PreserveAspectFit,
            pinchEnabled: true}, p);
        delete props.collectionUid;
        // Aspect fitting uses imageWidth, and may otherwise replace the supplied size
        // with the stage's general floating-viewer default when media finishes loading.
        if (p.viewerWidth !== undefined) {
            props.imageWidth = p.viewerWidth;
            props.webWidth = p.viewerWidth;
            props.maxWidth = Math.max(1, p.viewerWidth);
            props.minWidth = Math.min(wafflesRoot.viewerMinWidth, props.maxWidth);
        }
        if (p.viewerHeight !== undefined) {
            props.webHeight = p.viewerHeight;
            props.maxHeight = Math.max(1, p.viewerHeight);
            props.minHeight = Math.min(wafflesRoot.viewerMinHeight, props.maxHeight);
        }
        const viewer = wafflesRoot.completeViewer(props);
        if (viewer && p.collectionUid) {
            const group = wafflesRoot._templateMediaGroups[p.collectionUid] || [];
            group.push(viewer);
            wafflesRoot._templateMediaGroups[p.collectionUid] = group;
        }
    }
    // Emitted only after successful playback creation, regardless of the navigation source.
    signal playlistOpened(var item, bool ambient)

    property bool menuShown: false
    // Show a small floating button on the stage to summon the launcher when it has been
    // hidden via its close button. Apps that don't want it can set this to false.
    property bool launcherButtonVisible: appSettings.getBool("launcher.buttonVisible", true)
    property string activationAction: appSettings.getString("activation.action", "launcher")
    property int activationTapCount: Math.max(1, appSettings.getInt("activation.tapCount", 2))
    signal quickMenuRequested(point position)
    property url launcherButtonIcon: "qrc:/qt/qml/Dsqt/Waffles/data/images/waffles/content_launcher/content.svg"

    // Floating virtual keyboard (for text entry over non-launcher viewers, e.g. web). Toggled by
    // the web controls' keyboard button (DsMediaControls). Hosted on modal3 so it floats above
    // everything; the launcher gates its own docked keyboard off while this is shown so only one
    // InputPanel is active at a time.
    property bool floatingKeyboardShown: false
    property bool _keyboardPanelRegistered: false

    // --- Glass / blurred-backdrop config (defaults from DsTheme tokens; per-viewer overridable) ---
    property bool glassEnabled: true
    property color glassTint: DsTheme.surface          // Tonal 0
    property real glassTintOpacity: DsTheme.glassTintOpacity // 80%
    property real glassBlur: DsTheme.glassBlur
    property int glassBlurMax: DsTheme.glassBlurMax
    property real glassBlurMultiplier: DsTheme.glassBlurMultiplier
    property real glassRadius: DsTheme.glassRadius
    property color glassBorderColor: DsTheme.stroke           // Tonal 10
    property real glassBorderWidth: DsTheme.glassBorderWidth

    // Control palette derived from the theme roles, so it propagates to every viewer/control
    // (dark surfaces, white text/icons, Tonal-10 strokes). See Docs/articles/color_system.md.
    palette.window: DsTheme.surface
    palette.base: DsTheme.surface
    palette.button: DsTheme.surface
    palette.windowText: DsTheme.surfaceText
    palette.text: DsTheme.surfaceText
    palette.buttonText: DsTheme.surfaceText
    palette.brightText: DsTheme.surfaceText
    palette.dark: DsTheme.stroke
    palette.mid: DsTheme.stroke
    palette.light: DsTheme.stroke
    palette.highlight: DsTheme.accent
    palette.highlightedText: DsTheme.accentText

    // Content captured as the bottom of the glass stack (e.g. an animated background).
    property alias backgroundContent: background.data
    // The backdrop leaf, exposed so control glass can sample it without recursing through slots.
    // (Name retained for backwards compatibility; now points at the renamed `background` layer.)
    readonly property Item glassBackdrop: background

    // Viewer size limits (from [waffles.viewer] in waffles_settings.toml, merged into the
    // app_settings collection; per-viewer overridable on creation).
    DsSettingsProxy {
        id: appSettings
        target: "app_settings"
        prefix: "waffles"
    }
    property real viewerMinWidth: appSettings.getFloat("viewer.minWidth", 200)
    property real viewerMaxWidth: appSettings.getFloat("viewer.maxWidth", 1600)
    property real viewerMinHeight: appSettings.getFloat("viewer.minHeight", 150)
    property real viewerMaxHeight: appSettings.getFloat("viewer.maxHeight", 1200)
    // Default width an image viewer uses when it fits itself to the media aspect ratio.
    property real viewerImageWidth: appSettings.getFloat("viewer.imageWidth", 800)
    // Default size a web viewer opens at — web pages have no natural aspect to fit to, so they
    // open at this fixed size (clamped to the min/max bounds) unless the caller overrides sizing.
    property real viewerWebWidth: appSettings.getFloat("viewer.webWidth", 1280)
    property real viewerWebHeight: appSettings.getFloat("viewer.webHeight", 800)
    // Controls auto-hide after this idle time (ms). 0 disables auto-hide. Per-viewer overridable.
    property int controlsIdleMs: appSettings.getInt("controlsIdleSeconds", 4) * 1000
    property string controllerPosition: appSettings.getString("controllerPosition", "bottom")
    property string fullscreenControllerPosition: ControllerPlacement.resolve(
        appSettings.getString("fullscreen.controllerPosition", ""), ControllerPlacement.resolve(controllerPosition, "bottom"))
    property string presentationControllerPosition: ControllerPlacement.resolve(
        appSettings.getString("presentation.controllerPosition", ""), ControllerPlacement.resolve(controllerPosition, "bottom"))
    property string whiteboardControllerPosition: ControllerPlacement.resolve(
        appSettings.getString("whiteboard.controllerPosition", ""), ControllerPlacement.resolve(controllerPosition, "bottom"))
    property real controllerCenterBias: appSettings.getFloat("controllerCenterBias", 0)
    property real fullscreenControllerCenterBias: ControllerPlacement.resolveCenterBias(
        appSettings.getFloat("fullscreen.controllerCenterBias", controllerCenterBias), controllerCenterBias)
    property real presentationControllerCenterBias: ControllerPlacement.resolveCenterBias(
        appSettings.getFloat("presentation.controllerCenterBias", controllerCenterBias), controllerCenterBias)
    property real whiteboardControllerCenterBias: ControllerPlacement.resolveCenterBias(
        appSettings.getFloat("whiteboard.controllerCenterBias", controllerCenterBias), controllerCenterBias)
    property string fullscreenControllerIdleBehavior: appSettings.getString("fullscreen.controllerIdleBehavior", "hide")
    // Enter/exit animation defaults (per-viewer overridable on creation). Stored as strings in
    // settings (fade | grow | growBounce | fadeRise | none); mapped to the DsViewer.Anim enum.
    property int viewerEnterAnimation: _animFromString(appSettings.getString("viewer.enterAnimation", "growBounce"))
    property int viewerExitAnimation: _animFromString(appSettings.getString("viewer.exitAnimation", "grow"))
    property int viewerAnimationDuration: appSettings.getInt("viewer.animationDuration", 300)

    // Playlist slide-transition defaults (per-slide overridable via slide.transition /
    // slide.disableTransition; per-playlist overridable via openPlaylist props). Name is a built-in
    // (none | fade | slideLeft | slideRight) or a custom name registered on the viewer; duration ms.
    property string playlistDefaultTransition: appSettings.getString("playlist.defaultTransition", "fade")
    property int playlistTransitionDuration: appSettings.getInt("playlist.transitionDuration", 500)
    // Crossfade (ms) when SWITCHING playlists (ambient ↔ interactive) or closing one. The new viewer
    // fades in over the still-opaque outgoing one; distinct from the per-slide transitionDuration.
    property int playlistFadeMs: appSettings.getInt("playlist.crossfadeMs", 400)
    // App-supplied custom slide transitions: name → function(front, back, durationMs, done). Threaded
    // into every playlist openPlaylist() creates, so a custom name in a slide's/playlist's transition
    // resolves here (built-ins none/fade/slideLeft/slideRight are handled internally). Set once on the
    // stage; see DsPlaylistViewer.customTransitions and Docs/waffles-tour/playlists.html.
    property var playlistCustomTransitions: ({})

    // --- Fullscreen config. A fullscreen viewer fits the stage (minus margin), over a scrim that
    //     blocks the rest of the UI. The scrim style follows the viewer's resolved glass state
    //     (blur on -> blurred scrim; off -> tint+alpha), or the viewer's fullscreenScrim override. ---
    property real fullscreenMargin: appSettings.getFloat("fullscreen.margin", 80)
    property color fullscreenScrimColor: DsTheme.surface
    property real fullscreenScrimOpacity: appSettings.getFloat("fullscreen.scrimOpacity", 0.6)
    property real fullscreenScrimBlurTintOpacity: appSettings.getFloat("fullscreen.scrimBlurTintOpacity", 0.3)
    // Blur for the blur-mode scrim. Defaults to the glass tokens so the scrim matches the viewer
    // glass; set fullscreen.scrimBlur / scrimBlurMax in settings to give the scrim its own blur.
    property real fullscreenScrimBlur: appSettings.getFloat("fullscreen.scrimBlur", DsTheme.glassBlur)
    property int fullscreenScrimBlurMax: appSettings.getInt("fullscreen.scrimBlurMax", DsTheme.glassBlurMax)
    property int fullscreenDuration: viewerAnimationDuration

    // The single fullscreen viewer (only one at a time), the resolved scrim mode, whether the
    // scrim is shown, and the geometry to restore on exit. Scrim sits at _scrimZ inside modal2;
    // the fullscreen viewer one above it (reparented into modal2 while fullscreen).
    property var _fullscreenViewer: null
    property string _scrimMode: "tint"     // blur | tint | none
    property bool _scrimShown: false
    property rect _fsRestore: Qt.rect(0, 0, 0, 0)
    // Original parent layer of the fullscreen viewer, restored when leaving fullscreen.
    property var _fsOriginalParent: null
    readonly property int _scrimZ: 9000

    // Live composite "slots" (stage-sized textures), one per participant that has something
    // beneath it in the global cross-layer chain. Rebuilt on layer-children / glass-enabled
    // changes; live ShaderEffectSources keep them updating for movement / animated content.
    property var _glassSlots: []
    // Incrementing z handed to the most recently selected viewer so it sits in front (within
    // the viewer layer). Layer ordering enforces "viewers always below modals" regardless.
    property int _topZ: 1
    // Currently selected viewer, to skip redundant reselects (avoids glass chain churn).
    property var _selectedViewer: null
    // Counter used to cascade successive centred opens so they don't perfectly overlap.
    property int _openCount: 0

    // --- Layer registry. Six predefined named layers, z-ordered back→front. Apps look layers
    // up by name via getLayer() and may opt their viewers into any of them via the `layer`
    // field on openViewer() (default: "viewer"). The launcher's layer is `launcherLayer`. ---
    property var _layers: ({})

    onGlassEnabledChanged: rebuildGlass()

    Component.onCompleted: {
        _layers = {
            "background": background,
            "presentation": presentation,
            "viewer": viewerLayer,
            "ambient": ambient,
            "modal1": modal1,
            "modal2": modal2,
            "modal3": modal3
        };
        createMenu();
    }

    // Holder for the cumulative composite chain. Slots remain visible for live texture
    // updates, but each slot suppresses its own direct rendering with zero opacity.
    Item {
        id: glassSlotHolder
        anchors.fill: wafflesRoot
    }

    // --- Layer 0: background. Animated bg + consumer backdrop content via `backgroundContent`.
    // Replaces the previously-named `backdrop` Item; same role, captured as the bottom of every
    // slot. The background can be transparent because glass slots do not render directly.
    Item {
        id: background
        anchors.fill: wafflesRoot
        z: 0
    }

    // --- Layer 1: presentation. Reserved for presentation-style content (empty for now). Treated
    // as a glass-stack leaf, so anything dropped here participates in viewers' backdrops.
    Item {
        id: presentation
        anchors.fill: wafflesRoot
        z: 1
    }

    // --- Layer 2: viewer. Normal viewer instances live here (renamed from `topLayer`). ---
    Item {
        id: viewerLayer
        anchors.fill: wafflesRoot
        z: 2
        onChildrenChanged: wafflesRoot.rebuildGlass()
    }

    // --- Layer 3: modal1. Default home of the content launcher (below the fullscreen scrim).
    // Apps that want the launcher above fullscreen instead set wafflesRoot.launcherLayer = "modal3".
    Item {
        id: modal1
        anchors.fill: wafflesRoot
        z: 3
        onChildrenChanged: wafflesRoot.rebuildGlass()
    }

    // --- Layer 4: modal2. Houses the fullscreen scrim and (transiently, while fullscreen is
    // active) the fullscreen viewer + its FS controller. Reparenting happens in setFullscreen.
    Item {
        id: modal2
        anchors.fill: wafflesRoot
        z: 4
        onChildrenChanged: wafflesRoot.rebuildGlass()

        // Fullscreen scrim. Blocks the rest of the UI behind the fullscreen viewer (which is
        // reparented into this same layer while fullscreen). Sits at z=_scrimZ within modal2;
        // the fullscreen viewer gets _scrimZ+1, the FS controller _scrimZ+2.
        Item {
            id: scrimLayer
            anchors.fill: parent
            z: wafflesRoot._scrimZ
            visible: opacity > 0
            opacity: wafflesRoot._scrimShown ? 1 : 0
            Behavior on opacity {
                NumberAnimation {
                    duration: wafflesRoot.fullscreenDuration
                    easing.type: Easing.OutCubic
                }
            }

            ShaderEffectSource {
                id: scrimGrab
                anchors.fill: parent
                visible: false
                live: wafflesRoot._scrimMode === "blur" && wafflesRoot._fullscreenViewer !== null
                hideSource: false
                sourceItem: wafflesRoot._fullscreenViewer ? wafflesRoot._fullscreenViewer.backdropSource : null
            }
            MultiEffect {
                anchors.fill: parent
                visible: wafflesRoot._scrimMode === "blur"
                source: scrimGrab
                autoPaddingEnabled: false
                blurEnabled: true
                blur: wafflesRoot.fullscreenScrimBlur
                blurMax: wafflesRoot.fullscreenScrimBlurMax
            }
            Rectangle {
                anchors.fill: parent
                color: wafflesRoot.fullscreenScrimColor
                opacity: wafflesRoot._scrimMode === "tint" ? wafflesRoot.fullscreenScrimOpacity : wafflesRoot._scrimMode === "blur" ? wafflesRoot.fullscreenScrimBlurTintOpacity : 0
            }
            MouseArea {
                anchors.fill: parent
                enabled: wafflesRoot._scrimShown
                acceptedButtons: Qt.AllButtons
                onWheel: event => event.accepted = true
                onClicked: if (wafflesRoot._fullscreenViewer)
                    wafflesRoot.setFullscreen(wafflesRoot._fullscreenViewer, false)
            }
            MultiPointTouchArea {
                anchors.fill: parent
                mouseEnabled: false
                minimumTouchPoints: 2
                onGestureStarted: gesture => gesture.grab()
                TapHandler {
                    acceptedDevices: PointerDevice.TouchScreen
                    onTapped: if (wafflesRoot._fullscreenViewer)
                        wafflesRoot.setFullscreen(wafflesRoot._fullscreenViewer, false)
                }
            }
        }
    }

    // --- Layer 5: modal3. Always-on-top placement (above fullscreen scrim). Empty by default.
    Item {
        id: modal3
        anchors.fill: wafflesRoot
        z: 5
        onChildrenChanged: wafflesRoot.rebuildGlass()

        // Floating virtual keyboard (web text entry). Loaded only while shown; closing it hides.
        // No explicit Loader size, so it sizes to the keyboard's implicit size; anchors place it
        // bottom-centre of the stage (the keyboard can then be dragged from there).
        Loader {
            id: floatingKbLoader
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: wafflesRoot.sizing.metric("keyboardFloatingBottomMargin", 80)
            active: wafflesRoot.floatingKeyboardShown
            sourceComponent: Component {
                DsFloatingKeyboard {
                    stage: wafflesRoot
                    baseSizing: wafflesRoot.sizing
                    maximumWidth: wafflesRoot.width
                    onCloseRequested: wafflesRoot.floatingKeyboardShown = false
                }
            }
        }
    }

    // Keep the board alive on close so its drawing survives reopening.
    Loader {
        id: whiteboardLoader
        anchors.fill: parent
        z: 100
        active: false
        sourceComponent: wafflesRoot.whiteboard
        onLoaded: {
            const board = wafflesRoot.activeWhiteboard;
            if (board) {
                board.baseSizing = Qt.binding(() => wafflesRoot.sizing);
                board.controllerPosition = Qt.binding(() => wafflesRoot.whiteboardControllerPosition);
                board.controllerCenterBias = Qt.binding(() => wafflesRoot.whiteboardControllerCenterBias);
            }
        }
    }

    Rectangle {
        id: visualBlocker
        objectName: "ambientBackground"
        anchors.fill: ambient
        z: ambient.z - 1
        color: "black"
        visible: wafflesRoot.ambientShown
        opacity: ambient.opacity
    }

    Item {
        id: ambient
        anchors.fill: wafflesRoot
        z: 200
    }

    Item {
        id: inputBlocker
        anchors.fill: wafflesRoot
        z: ambient.z + 1
        enabled: wafflesRoot.ambientShown
        readonly property bool pointerActive: ambientMouse.pressed || ambientTouch.activePointCount > 0
        // Release the shield after event delivery, so the final release cannot hit foreground content.
        onPointerActiveChanged: if (!pointerActive) Qt.callLater(wafflesRoot._finishAmbientClose)

        HoverHandler {
            enabled: inputBlocker.enabled
            blocking: true
        }
        MouseArea {
            id: ambientMouse
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            preventStealing: true
            onWheel: wheel => wheel.accepted = true
        }
        MultiPointTouchArea {
            id: ambientTouch
            anchors.fill: parent
            mouseEnabled: false
            property int activePointCount: 0
            onTouchUpdated: points => ambientTouch.activePointCount = points.filter(point => point.pressed).length
            onCanceled: points => ambientTouch.activePointCount = Math.max(0, ambientTouch.activePointCount - points.length)
            onGestureStarted: gesture => gesture.grab()
        }
    }

    // Floating "open launcher" button. Visible when the launcher exists, exposes a `shown`
    // property, has been closed, and no fullscreen viewer is active (so the scrim doesn't
    // clash). Sits at the stage's bottom-left. Tap → re-show the launcher.
    Rectangle {
        id: launcherFab
        objectName: "launcherButton"
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        anchors.leftMargin: wafflesRoot.sizing.metric("launcherButtonLeftMargin", 48)
        anchors.bottomMargin: wafflesRoot.sizing.metric("launcherButtonBottomMargin", 48)
        width: Math.max(wafflesRoot.sizing.metric("launcherButtonSize", 80),
            wafflesRoot.sizing.metric("launcherButtonMinimumSize", 44),
            launcherFabIcon.width + 2 * wafflesRoot.sizing.metric("launcherButtonPadding", 12))
        height: width
        radius: wafflesRoot.sizing.metric("launcherButtonRadius", 14)
        z: 10  // above every predefined layer (max z=5)
        color: DsTheme.surfaceVariant
        border.color: DsTheme.stroke
        border.width: 1

        readonly property bool _eligible: wafflesRoot.launcherButtonVisible && _private.launcher && ("shown" in _private.launcher) && _private.launcher.shown === false && wafflesRoot._fullscreenViewer === null

        visible: opacity > 0
        opacity: _eligible ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: 200
                easing.type: Easing.OutCubic
            }
        }

        layer.enabled: true
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor: Qt.rgba(0, 0, 0, 0.3)
            shadowVerticalOffset: 6
            shadowBlur: 0.7
            shadowOpacity: 1.0
        }

        VectorImage {
            id: launcherFabIcon
            anchors.centerIn: parent
            width: wafflesRoot.sizing.metric("launcherButtonIconSize", 36)
            height: width
            source: wafflesRoot.launcherButtonIcon
            preferredRendererType: VectorImage.CurveRenderer
            layer.enabled: true
            layer.effect: MultiEffect {
                colorization: 1.0
                colorizationColor: DsTheme.surfaceText
            }
        }

        TapHandler {
            onTapped: {
                if (_private.launcher && ("shown" in _private.launcher))
                    _private.launcher.shown = true;
            }
        }
    }

    // Drives the fullscreen enter/exit geometry transition for whichever viewer is targeted.
    ParallelAnimation {
        id: _fsAnim
        property var _done: null
        NumberAnimation {
            id: _fsX
            property: "x"
            duration: wafflesRoot.fullscreenDuration
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            id: _fsY
            property: "y"
            duration: wafflesRoot.fullscreenDuration
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            id: _fsW
            property: "viewerWidth"
            duration: wafflesRoot.fullscreenDuration
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            id: _fsH
            property: "viewerHeight"
            duration: wafflesRoot.fullscreenDuration
            easing.type: Easing.OutCubic
        }
        onFinished: {
            let cb = _fsAnim._done;
            _fsAnim._done = null;
            if (cb)
                cb();
        }
    }

    // One slot = the cumulative composite of everything beneath its owner in the global glass
    // chain, composited FLAT (no nesting). Two kinds of leaves:
    //   - baseLeaves   : whole Items captured at the slot's full size (the background +
    //                    presentation layers).
    //   - lowerViewers : viewer-like items captured via their `captureItem` (their glass-free
    //                    contentLayer) at their on-stage rect — so an upper viewer's glass shows
    //                    lower viewers WITH their chrome ("compound" look) without recursion.
    Component {
        id: glassSlotComponent
        Item {
            id: slot
            // ShaderEffectSource samples this root as fully opaque; hide only its scene copy.
            opacity: 0
            property var baseLeaves: []
            property var lowerViewers: []
            anchors.fill: parent
            Repeater {
                model: slot.baseLeaves
                ShaderEffectSource {
                    required property var modelData
                    anchors.fill: parent
                    sourceItem: modelData
                    live: true
                    hideSource: false
                }
            }
            Repeater {
                model: slot.lowerViewers
                ShaderEffectSource {
                    required property var modelData
                    readonly property Item cap: modelData ? modelData.captureItem : null
                    x: cap ? modelData.x + cap.childrenRect.x : 0
                    y: cap ? modelData.y + cap.childrenRect.y : 0
                    width: cap ? cap.childrenRect.width : 0
                    height: cap ? cap.childrenRect.height : 0
                    sourceItem: cap
                    sourceRect: cap ? Qt.rect(cap.childrenRect.x, cap.childrenRect.y, cap.childrenRect.width, cap.childrenRect.height) : Qt.rect(0, 0, 0, 0)
                    live: true
                    hideSource: false
                }
            }
        }
    }

    //functions && _privates
    QtObject {
        id: _private
        property var launcher: null
    }

    // Look up a named layer Item. Returns null for unknown names.
    function getLayer(name) {
        return _layers[name] || null;
    }

    // Public menu/stage operations; applications do not need viewer-layer internals.
    readonly property var activePlaylist: _activePlaylist
    readonly property Item activeLauncher: _private.launcher
    readonly property bool canNavigate: activePlaylist !== null
        && !activePlaylist.ambient && activePlaylist.count > 1
    readonly property var mediaViewers: {
        const items = Array.from(viewerLayer.children).filter(
            item => item.viewerType === DsViewer.ViewerType.TitledMediaViewer);
        if (wafflesRoot._fullscreenViewer && items.indexOf(wafflesRoot._fullscreenViewer) < 0)
            items.push(wafflesRoot._fullscreenViewer);
        return items;
    }
    readonly property bool hasMedia: mediaViewers.length > 0 && !_closingMedia
    readonly property bool mediaLayoutPending: _pendingMediaLayout !== ""
    property bool _closingMedia: false
    property string _pendingMediaLayout: ""
    property point _gatherPoint

    function nextSlide() {
        if (wafflesRoot.canNavigate)
            wafflesRoot.activePlaylist.next();
    }
    function previousSlide() {
        if (wafflesRoot.canNavigate)
            wafflesRoot.activePlaylist.prev();
    }

    // Position is in stage coordinates; the launcher can live in a transformed layer.
    function showLauncher(mode = "content", position = Qt.point(width / 2, height / 2)) {
        const item = wafflesRoot.activeLauncher;
        if (!item)
            return;
        if ("viewMode" in item)
            item.viewMode = mode;
        const parentItem = item.parent;
        const center = parentItem.mapFromItem(wafflesRoot, position);
        item.x = Math.max(0, Math.min(parentItem.width - item.width, center.x - item.width / 2));
        item.y = Math.max(0, Math.min(parentItem.height - item.height, center.y));
        if ("shown" in item)
            item.shown = true;
    }

    function arrangeMedia() {
        wafflesRoot._layoutMedia("arrange", Qt.point(width / 2, height / 2));
    }
    function gatherMedia(position: point) {
        wafflesRoot._layoutMedia("gather", position);
    }

    function closeMedia() {
        wafflesRoot._pendingMediaLayout = "";
        wafflesRoot.mediaLayoutDelay.stop();
        if (wafflesRoot._closingMedia)
            return;
        const items = wafflesRoot.mediaViewers.slice();
        wafflesRoot._closingMedia = items.length > 0;
        for (const item of items)
            wafflesRoot.closeViewer(item);
        wafflesRoot.floatingKeyboardShown = false;
        wafflesRoot.mediaCloseDelay.restart();
    }

    function _layoutMedia(mode, position) {
        wafflesRoot._pendingMediaLayout = mode;
        wafflesRoot._gatherPoint = position;
        if (wafflesRoot._fullscreenViewer) {
            wafflesRoot.setFullscreen(wafflesRoot._fullscreenViewer, false);
            wafflesRoot.mediaLayoutDelay.restart();
        } else {
            wafflesRoot._applyMediaLayout();
        }
    }

    function _applyMediaLayout() {
        const items = wafflesRoot.mediaViewers.slice().sort((a, b) => a.z - b.z);
        const mode = wafflesRoot._pendingMediaLayout;
        wafflesRoot._pendingMediaLayout = "";
        if (!items.length || !mode)
            return;
        const margin = 64;
        const areaWidth = Math.max(1, wafflesRoot.width - 2 * margin);
        const areaHeight = Math.max(1, wafflesRoot.height - 2 * margin);
        const columns = Math.min(items.length, Math.ceil(Math.sqrt(items.length * areaWidth / areaHeight)));
        const rows = Math.ceil(items.length / columns);
        const cellWidth = areaWidth / columns;
        const cellHeight = areaHeight / rows;
        for (let i = 0; i < items.length; ++i) {
            const item = items[i];
            const maxWidth = mode === "arrange" ? Math.max(1, cellWidth - margin) : areaWidth;
            const maxHeight = mode === "arrange" ? Math.max(1, cellHeight - margin) : areaHeight;
            const factor = Math.min(1, maxWidth / Math.max(1, item.width),
                                   maxHeight / Math.max(1, item.height));
            item.viewerWidth = Math.max(1, Math.round(item.width * factor));
            item.viewerHeight = Math.max(1, Math.round(item.height * factor));
            if (mode === "arrange") {
                item.x = margin + (i % columns) * cellWidth + (cellWidth - item.width) / 2;
                item.y = margin + Math.floor(i / columns) * cellHeight + (cellHeight - item.height) / 2;
            } else {
                const offset = (i - (items.length - 1) / 2) * 36;
                item.x = Math.max(margin, Math.min(wafflesRoot.width - margin - item.width,
                                                wafflesRoot._gatherPoint.x - item.width / 2 + offset));
                item.y = Math.max(margin, Math.min(wafflesRoot.height - margin - item.height,
                                                wafflesRoot._gatherPoint.y - item.height / 2 + offset));
            }
        }
        wafflesRoot.selectViewer(items[items.length - 1]);
    }

    property Timer mediaLayoutDelay: Timer {
        interval: wafflesRoot.fullscreenDuration + 50
        onTriggered: wafflesRoot._applyMediaLayout()
    }

    property Timer mediaCloseDelay: Timer {
        interval: wafflesRoot.viewerAnimationDuration + 50
        onTriggered: wafflesRoot._closingMedia = false
    }

    function createMenu() {
        if (!launcher)
            return;
        if (launcher.status == Component.Ready)
            completeMenu();
        else
            launcher.statusChanged.connect(completeMenu);
    }

    function completeMenu() {
        if (!launcher)
            return;
        if (launcher.status == Component.Ready) {
            // Parented into the launcher's configured layer (default "modal1"). Glass is wired
            // through the cross-layer chain built by rebuildGlass.
            let parentLayer = getLayer(launcherLayer) || modal1;
            _private.launcher = launcher.createObject(parentLayer, {
                "opacity": 1,
                "stage": wafflesRoot,
                "model": wafflesRoot.launcherModel
            });
            if (_private.launcher == null) {
                console.log("Error creating menu");
            }
        } else if (launcher.status === Component.Error) {
            console.log("Error loading component:", launcher.errorString());
        }
    }

    function createViewer(viewerProps: var) {
        if (viewer.status == Component.Ready)
            completeViewer(viewerProps);
        else
            viewer.statusChanged.connect(() => {
                completeViewer(viewerProps);
            });
    }

    function completeViewer(viewerProps: var): var {
        if (viewer.status == Component.Ready) {
            // Resolve layer (default "viewer"). The `layer` field is consumed by the stage and
            // stripped before forwarding to createObject so it doesn't try to set a non-existent
            // property on the viewer instance.
            let layerName = viewerProps.layer || "viewer";
            let parentLayer = getLayer(layerName) || viewerLayer;
            let propsForViewer = Object.assign({}, viewerProps);
            delete propsForViewer.layer;

            let viewerInstance = viewer.createObject(parentLayer, propsForViewer);
            if (viewerInstance && "playbackSuspended" in viewerInstance)
                viewerInstance.playbackSuspended = Qt.binding(() => wafflesRoot.foregroundPlaybackSuspended);
            if (viewerInstance == null) {
                console.log("Error creating viewer");
            } else {
                // Open centred in the stage unless the caller positioned the viewer itself.
                if (!("x" in viewerProps) && !("y" in viewerProps))
                    wafflesRoot.centerViewer(viewerInstance);
                if (viewerInstance.closeRequested)
                    viewerInstance.closeRequested.connect(() => {
                        wafflesRoot.closeViewer(viewerInstance);
                    });
                if (viewerInstance.fullscreenRequested)
                    viewerInstance.fullscreenRequested.connect(want => {
                        wafflesRoot.setFullscreen(viewerInstance, want);
                    });
                selectViewer(viewerInstance);
                if (viewerInstance.playEnter)
                    viewerInstance.playEnter();
                return viewerInstance;
            }
        } else if (viewer.status === Component.Error) {
            console.log("Error loading component:", viewer.errorString());
        }
        return null;
    }

    // Closes a viewer: clears selection if it was selected, plays its exit animation, then
    // destroys it. Destruction triggers its layer's onChildrenChanged → rebuildGlass.
    function closeViewer(v) {
        wafflesRoot._slideClosingViewers = wafflesRoot._slideClosingViewers.filter(viewer => viewer);
        if (!v || wafflesRoot._slideClosingViewers.indexOf(v) >= 0)
            return;
        wafflesRoot._slideClosingViewers.push(v);
        wafflesRoot._stopSlideViewerMoves(v);
        // If the viewer being closed is fullscreen, tear down the scrim + controller first.
        if (v === _fullscreenViewer) {
            _fsAnim.stop();
            _hideController();
            _scrimShown = false;
            _fullscreenViewer = null;
            _fsOriginalParent = null;
        }
        if (_selectedViewer === v)
            _selectedViewer = null;
        if (v.playExit)
            v.playExit(() => {
                v.destroy();
            });
        else
            v.destroy();
    }

    // Places a freshly created viewer centred in the stage, with a gentle cascade so successive
    // opens don't perfectly overlap. The viewer is already sized (applySizing ran on completion).
    function centerViewer(v) {
        let off = ((wafflesRoot._openCount % 5) - 2) * 60;
        wafflesRoot._openCount++;
        v.x = Math.round((wafflesRoot.width - v.width) / 2 + off);
        v.y = Math.round((wafflesRoot.height - v.height) / 2 + off);
    }

    // Enters/leaves fullscreen for v. Only one viewer is fullscreen at a time; entering while
    // another is fullscreen snaps the previous one back first. Entering reparents v into modal2
    // and animates it to a margin-fit of the stage over the scrim; leaving animates it back to
    // its pre-fullscreen geometry and reparents back to its original layer.
    function setFullscreen(v, on) {
        if (!v)
            return;
        if (on) {
            if (wafflesRoot._fullscreenViewer === v)
                return;
            if (wafflesRoot._fullscreenViewer) {
                let prev = wafflesRoot._fullscreenViewer;
                let pr = wafflesRoot._fsRestore;
                prev.fullscreen = false;
                prev.x = pr.x;
                prev.y = pr.y;
                prev.viewerWidth = pr.width;
                prev.viewerHeight = pr.height;
                if (wafflesRoot._fsOriginalParent)
                    prev.parent = wafflesRoot._fsOriginalParent;
                prev.z = ++wafflesRoot._topZ;
                wafflesRoot._fullscreenViewer = null;
                wafflesRoot._fsOriginalParent = null;
            }
            wafflesRoot._fsRestore = Qt.rect(v.x, v.y, v.viewerWidth, v.viewerHeight);
            wafflesRoot._fsOriginalParent = v.parent;
            v.parent = modal2;
            wafflesRoot._scrimMode = wafflesRoot._scrimModeFor(v);
            v.fullscreen = true;
            v.z = wafflesRoot._scrimZ + 1;
            wafflesRoot._fullscreenViewer = v;
            wafflesRoot._scrimShown = true;
            rebuildGlass();
            let r = wafflesRoot._fullscreenFit(v);
            wafflesRoot._animateViewer(v, r.x, r.y, r.width, r.height, null);
            wafflesRoot._showController(v);
        } else {
            if (wafflesRoot._fullscreenViewer !== v)
                return;
            let rr = wafflesRoot._fsRestore;
            let originalParent = wafflesRoot._fsOriginalParent || viewerLayer;
            v.fullscreen = false;
            wafflesRoot._scrimShown = false;
            wafflesRoot._hideController();
            wafflesRoot._animateViewer(v, rr.x, rr.y, rr.width, rr.height, function () {
                v.parent = originalParent;
                wafflesRoot._fsOriginalParent = null;
                v.z = ++wafflesRoot._topZ;
                if (wafflesRoot._fullscreenViewer === v)
                    wafflesRoot._fullscreenViewer = null;
                wafflesRoot.rebuildGlass();
            });
        }
    }

    // Resolves the scrim style for a viewer: its fullscreenScrim override, or "auto" -> blur when
    // both the viewer and the stage have glass on, else tint.
    function _scrimModeFor(v) {
        let m = (v && ("fullscreenScrim" in v)) ? v.fullscreenScrim : "auto";
        if (m === "auto")
            m = (v && ("glassEnabled" in v) && v.glassEnabled && wafflesRoot.glassEnabled) ? "blur" : "tint";
        return m;
    }

    // Largest rect inside the stage (minus margin) that preserves the viewer's current aspect.
    function _fullscreenFit(v) {
        let availW = wafflesRoot.width - 2 * wafflesRoot.fullscreenMargin;
        let availH = wafflesRoot.height - 2 * wafflesRoot.fullscreenMargin;
        let aspect = (v.viewerHeight > 0) ? (v.viewerWidth / v.viewerHeight) : (availW / availH);
        let w = availW, h = availW / aspect;
        if (h > availH) {
            h = availH;
            w = h * aspect;
        }
        return Qt.rect(Math.round((wafflesRoot.width - w) / 2), Math.round((wafflesRoot.height - h) / 2), Math.round(w), Math.round(h));
    }

    function _animateViewer(v, x, y, w, h, done) {
        _fsAnim.stop();
        _fsX.target = v;
        _fsX.to = x;
        _fsY.target = v;
        _fsY.to = y;
        _fsW.target = v;
        _fsW.to = w;
        _fsH.target = v;
        _fsH.to = h;
        _fsAnim._done = done || null;
        _fsAnim.start();
    }

    // Shows the per-type fullscreen controller, bound to v, above the fullscreen viewer.
    // Lives in modal2 alongside the scrim and the fullscreen viewer.
    function _showController(v) {
        let comp = wafflesRoot.fullscreenController;   // (could vary by v.viewerType later)
        if (!comp || comp.status !== Component.Ready)
            return;
        if (!wafflesRoot._fsController) {
            wafflesRoot._fsController = comp.createObject(modal2, {
                "z": wafflesRoot._scrimZ + 2
            });
        }
        if (wafflesRoot._fsController) {
            // Optional properties preserve the contract for custom controller visuals.
            if ("controlsIdleMs" in wafflesRoot._fsController)
                wafflesRoot._fsController.controlsIdleMs = Qt.binding(() => wafflesRoot.controlsIdleMs);
            if ("idleBehavior" in wafflesRoot._fsController)
                wafflesRoot._fsController.idleBehavior = Qt.binding(() => wafflesRoot.fullscreenControllerIdleBehavior);
            if ("openingPosition" in wafflesRoot._fsController)
                wafflesRoot._fsController.openingPosition = Qt.binding(() => wafflesRoot.fullscreenControllerPosition);
            if ("openingCenterBias" in wafflesRoot._fsController)
                wafflesRoot._fsController.openingCenterBias = Qt.binding(() => wafflesRoot.fullscreenControllerCenterBias);
            wafflesRoot._fsController.viewer = v;
            wafflesRoot._fsController.collapsed = false;
            wafflesRoot._fsController.shown = true;
        }
    }

    function _hideController() {
        if (wafflesRoot._fsController) {
            wafflesRoot._fsController.shown = false;
            wafflesRoot._fsController.viewer = null;
        }
    }

    // Maps a settings string to a DsViewer.Anim enum value.
    function _animFromString(s) {
        switch (String(s).toLowerCase()) {
        case "none":
            return DsViewer.Anim.None;
        case "fade":
            return DsViewer.Anim.Fade;
        case "grow":
            return DsViewer.Anim.Grow;
        case "growbounce":
            return DsViewer.Anim.GrowBounce;
        case "faderise":
            return DsViewer.Anim.FadeRise;
        default:
            return DsViewer.Anim.Fade;
        }
    }

    function openViewer(viewerProps: var) {
        createViewer(viewerProps);
    }

    // Applications resolve destinations; the stage only presents their failure message.
    function showContentError(title, message) {
        openViewer({
            model: {
                title: title,
                errorTitle: title,
                errorMessage: message
            },
            viewerWidth: DsTheme.dp(550),
            viewerHeight: DsTheme.dp(350),
            matchAspectRatio: false
        });
    }

    //open an ambient
    function showAmbient(props) {
        if(wafflesRoot._ambientClosing)
            return null;

        let layer = wafflesRoot.getLayer("ambient");
        if (!layer) {
            console.warn("showAmbient: no ambient layer");
            return null;
        }

        // CROSSFADE rather than hard-cut: capture the outgoing playlist + controller, create the new
        // viewer ON TOP (it fades itself in), then retire the old one. The old viewer is kept fully
        // opaque underneath the fading-in new one (then destroyed), so switching ambient ↔ interactive
        // dissolves cleanly with no background flash.
        let oldAmbientViewer = wafflesRoot._ambientPlaylist;

        wafflesRoot._ambientPlaylist = null;

        let p = {
            "playlistItem": (props && props.playlistItem) ? props.playlistItem : null,
            "slides": (props && props.slides) ? props.slides : [],
            "ambient": !!(props && props.ambient),
            "index": Math.max(0, Math.min((props && props.slides ? props.slides.length : 1) - 1, Math.floor(Number(props && props.initialIndex) || 0))),
            "templateByTypeUid": wafflesRoot.playlistTemplateByTypeUid,
            "fadeMs": wafflesRoot.playlistFadeMs,
            // App-registered custom transitions (per-call override, else the stage-wide map).
            "customTransitions": (props && props.customTransitions) ? props.customTransitions : wafflesRoot.playlistCustomTransitions,
            // Transition defaults from [waffles.playlist]; a caller can override per-playlist.
            "defaultTransition": (props && props.defaultTransition) ? props.defaultTransition : wafflesRoot.playlistDefaultTransition,
            "transitionDuration": (props && props.transitionDuration !== undefined) ? props.transitionDuration : wafflesRoot.playlistTransitionDuration
        };
        let ambientInst = wafflesRoot.playlistViewer.createObject(layer, p);
        if (ambientInst && "templateStage" in ambientInst) ambientInst.templateStage = wafflesRoot;
        if (ambientInst && ambientInst.mediaRequested)
            ambientInst.mediaRequested.connect((item, placement) => wafflesRoot.openTemplateMedia(item, placement));
        if (!ambientInst) {
            console.warn("showAmbient: failed to create playlist viewer");
            wafflesRoot._ambientPlaylist = oldAmbientViewer;                 // creation failed — keep the old
            return null;
        }

        wafflesRoot._ambientPlaylist = ambientInst;
        wafflesRoot._foregroundPlaybackSuspended = true;

        // Retire the previous playlist: fade its controller out, keep the viewer opaque under the
        // fading-in new one, then destroy both once the crossfade has covered them.
        if (oldAmbientViewer) {
            oldAmbientViewer.destroy(wafflesRoot.playlistFadeMs + 50);
        }
        wafflesRoot.playlistOpened(p.playlistItem, p.ambient);
        return ambientInst;
    }

    property bool _ambientClosing: false
    property bool _ambientFadeFinished: false

    function hideAmbient() {
        if (!wafflesRoot._ambientPlaylist || wafflesRoot._ambientClosing)
            return;

        wafflesRoot._ambientClosing = true;
        wafflesRoot._ambientFadeFinished = false;

        const viewer = wafflesRoot._ambientPlaylist;
        viewer.paused = true;
        if (typeof viewer.prepareDismiss === "function" && typeof viewer.dismissalReady === "function") {
            viewer.dismissalReady.connect(function () {
                if (wafflesRoot._ambientPlaylist !== viewer) return;
                wafflesRoot._ambientFadeFinished = true;
                wafflesRoot._finishAmbientClose();
            });
            viewer.prepareDismiss();
            return;
        }
        viewer.opacity = 0; // Custom viewers retain their own opacity behavior.

        ambientCloseTimer.interval = viewer.fadeMs + 50;
        ambientCloseTimer.start();
    }

    function _finishAmbientClose() {
        if (!wafflesRoot._ambientClosing || !wafflesRoot._ambientFadeFinished || inputBlocker.pointerActive)
            return;

        const viewer = wafflesRoot._ambientPlaylist;
        wafflesRoot._ambientPlaylist = null;
        wafflesRoot._ambientClosing = false;
        wafflesRoot._ambientFadeFinished = false;
        if (viewer) {
            // destroy() is deferred; stop intercepting the next gesture immediately.
            viewer.enabled = false;
            viewer.destroy();
        }
        wafflesRoot._foregroundPlaybackSuspended = false;
    }

    Timer {
        id: ambientCloseTimer
        repeat: false

        onTriggered: {
            // Keep the ambient layer above app-level input until the entire wake gesture ends.
            wafflesRoot._ambientFadeFinished = true;
            wafflesRoot._finishAmbientClose();
        }
    }

    // Open (and play) a playlist full-stage in the `presentation` layer. `props`:
    //   - playlistItem : source launcher item, retained for current-presentation tracking
    //   - slides  : ordered slide descriptors (DsContentLauncherModel.slidesFor(record))
    //   - ambient : true for auto-advance, false for interactive (advance engine wired next step)
    // Replaces any currently-playing playlist. The stage's playlistTemplateByTypeUid is passed in
    // so app-registered slide templates are used (with DsMediaTemplate as the fallback).
    function openPlaylist(props) {
        let layer = wafflesRoot.getLayer("presentation");
        if (!layer) {
            console.warn("openPlaylist: no presentation layer");
            return null;
        }

        // CROSSFADE rather than hard-cut: capture the outgoing playlist + controller, create the new
        // viewer ON TOP (it fades itself in), then retire the old one. The old viewer is kept fully
        // opaque underneath the fading-in new one (then destroyed), so switching ambient ↔ interactive
        // dissolves cleanly with no background flash.
        let oldViewer = wafflesRoot._activePlaylist;
        let oldController = wafflesRoot._activePresentationController;
        wafflesRoot._activePlaylist = null;
        wafflesRoot._activePresentationController = null;

        let p = {
            "playlistItem": (props && props.playlistItem) ? props.playlistItem : null,
            "slides": (props && props.slides) ? props.slides : [],
            "ambient": !!(props && props.ambient),
            "index": Math.max(0, Math.min((props && props.slides ? props.slides.length : 1) - 1, Math.floor(Number(props && props.initialIndex) || 0))),
            "templateByTypeUid": wafflesRoot.playlistTemplateByTypeUid,
            "fadeMs": wafflesRoot.playlistFadeMs,
            // App-registered custom transitions (per-call override, else the stage-wide map).
            "customTransitions": (props && props.customTransitions) ? props.customTransitions : wafflesRoot.playlistCustomTransitions,
            // Transition defaults from [waffles.playlist]; a caller can override per-playlist.
            "defaultTransition": (props && props.defaultTransition) ? props.defaultTransition : wafflesRoot.playlistDefaultTransition,
            "transitionDuration": (props && props.transitionDuration !== undefined) ? props.transitionDuration : wafflesRoot.playlistTransitionDuration
        };
        let inst = wafflesRoot.playlistViewer.createObject(layer, p);
        if (inst && "templateStage" in inst) inst.templateStage = wafflesRoot;
        if (inst && inst.mediaRequested)
            inst.mediaRequested.connect((item, placement) => wafflesRoot.openTemplateMedia(item, placement));
        if (!inst) {
            console.warn("openPlaylist: failed to create playlist viewer");
            wafflesRoot._activePlaylist = oldViewer;                 // creation failed — keep the old
            wafflesRoot._activePresentationController = oldController;
            return null;
        }
        if ("playbackSuspended" in inst)
            inst.playbackSuspended = Qt.binding(() => wafflesRoot.foregroundPlaybackSuspended);
        if (inst.closeRequested)
            inst.closeRequested.connect(() => {
                if (wafflesRoot._activePlaylist === inst)
                    wafflesRoot.closePlaylist();
            });
        if (inst.playlistRequested)
            inst.playlistRequested.connect(target => {
                if (wafflesRoot._activePlaylist === inst)
                    wafflesRoot.playlistRequested(target);
            });
        if (inst.contentRequested)
            inst.contentRequested.connect(target => {
                if (wafflesRoot._activePlaylist === inst)
                    wafflesRoot.contentRequested(target);
            });
        wafflesRoot._activePlaylist = inst;

        // Retire the previous playlist: fade its controller out, keep the viewer opaque under the
        // fading-in new one, then destroy both once the crossfade has covered them.
        if (oldController) {
            oldController.shown = false;
            oldController.destroy(wafflesRoot.playlistFadeMs + 50);
        }
        if (oldViewer) {
            oldViewer.destroy(wafflesRoot.playlistFadeMs + 50);
        }
        wafflesRoot.playlistOpened(p.playlistItem, p.ambient);
        return inst;
    }

    function showPresentationController() {
        if (!wafflesRoot.canShowPresentationController)
            return null;
        const playlist = wafflesRoot.activePlaylist;
        let controller = wafflesRoot._activePresentationController;
        if (!controller) {
            const layer = wafflesRoot.getLayer("modal1") || wafflesRoot.getLayer("presentation");
            controller = wafflesRoot.presentationController.createObject(layer, {playlist: playlist});
            if (!controller)
                return null;
            if ("baseSizing" in controller)
                controller.baseSizing = wafflesRoot.sizing;
            if (controller.closeRequested)
                controller.closeRequested.connect(() => {
                    if (wafflesRoot.activePlaylist === playlist)
                        wafflesRoot.closePlaylist();
                });
            wafflesRoot._activePresentationController = controller;
        }
        if ("openingPosition" in controller)
            controller.openingPosition = Qt.binding(() => wafflesRoot.presentationControllerPosition);
        if ("openingCenterBias" in controller)
            controller.openingCenterBias = Qt.binding(() => wafflesRoot.presentationControllerCenterBias);
        controller.shown = true;
        return controller;
    }

    function togglePresentationController() {
        const controller = wafflesRoot._activePresentationController;
        if (controller && controller.shown)
            controller.shown = false;
        else
            wafflesRoot.showPresentationController();
    }

    function closePlaylist() {
        // Fade out (no replacement) — dissolve back to whatever is behind the presentation layer.
        if (wafflesRoot._activePresentationController) {
            wafflesRoot._activePresentationController.shown = false;
            wafflesRoot._activePresentationController.destroy(wafflesRoot.playlistFadeMs + 50);
            wafflesRoot._activePresentationController = null;
        }
        if (wafflesRoot._activePlaylist) {
            if (wafflesRoot._activePlaylist.dismiss)
                wafflesRoot._activePlaylist.dismiss();
            else
                wafflesRoot._activePlaylist.destroy();
            wafflesRoot._activePlaylist = null;
        }
    }

    // Close all transient FOREGROUND content for an idle "attract reset": exits fullscreen, closes
    // every media viewer, dismisses the floating keyboard, and hides the launcher. Leaves the
    // `presentation` layer alone — the ambient playlist lives there; the caller plays/keeps it.
    function clearForeground() {
        wafflesRoot.closeWhiteboard(true);
        if (wafflesRoot._fullscreenViewer)
            wafflesRoot.setFullscreen(wafflesRoot._fullscreenViewer, false);
        // Snapshot first — closeViewer() mutates viewerLayer.children as it destroys.
        let kids = [];
        for (let i = 0; i < viewerLayer.children.length; i++)
            kids.push(viewerLayer.children[i]);
        for (let i = 0; i < kids.length; i++) {
            if (kids[i] && ("closeRequested" in kids[i]))
                wafflesRoot.closeViewer(kids[i]);
        }
        wafflesRoot.selectViewer(null);
        wafflesRoot.floatingKeyboardShown = false;
        if (_private.launcher && ("shown" in _private.launcher))
            _private.launcher.shown = false;
    }

    // Find the frontmost input hit in one layer, including controls outside the viewer body.
    // Opacity alone does not disable Qt Quick input; use visible/enabled to exclude an item.
    function viewerAt(globalPosition, layer) {
        let front = null;
        const kids = (layer || viewerLayer).children;
        for (let i = 0; i < kids.length; i++) {
            const child = kids[i];
            if (!child.visible || !child.enabled)
                continue;
            const hit = typeof child.containsInput === "function"
                ? child.containsInput(globalPosition)
                : child.contains(child.mapFromGlobal(globalPosition));
            // Later siblings paint above earlier siblings when z is equal.
            if (hit && (!front || child.z >= front.z))
                front = child;
        }
        return front;
    }

    // Select and raise a viewer, clearing the previous selection even in a custom layer.
    // Fullscreen owns its stacking above the scrim. Pass null to deselect all.
    function selectViewer(v) {
        if (_fullscreenViewer && v && v !== _fullscreenViewer)
            return;
        if (v === _selectedViewer)
            return;
        if (_selectedViewer && ("selected" in _selectedViewer))
            _selectedViewer.selected = false;
        _selectedViewer = v;
        let kids = viewerLayer.children;
        for (let i = 0; i < kids.length; i++) {
            let p = kids[i];
            if (p && ("selected" in p))
                p.selected = (p === v);
        }
        if (v) {
            if ("selected" in v)
                v.selected = true;
            if (!v.fullscreen && v !== _fullscreenViewer)
                v.z = ++_topZ;
        }
        rebuildGlass();
    }

    // Rebuilds the cross-layer glass chain. Every item with a `backdropSource` across every
    // participant layer (viewer / modal1 / modal2 / modal3) is sorted globally by (layer.z,
    // item.z, doc-index), and each gets a flat-composite slot containing every leaf below it:
    //   - background + presentation as full-Item base leaves
    //   - the captureItem of every earlier participant
    // Movement and animated content update for free via live ShaderEffectSources; only
    // add/remove/reorder and glassEnabled toggling triggers a rebuild.
    function rebuildGlass() {
        for (let i = 0; i < _glassSlots.length; i++) {
            if (_glassSlots[i])
                _glassSlots[i].destroy();
        }
        _glassSlots = [];

        let participantLayers = [viewerLayer, modal1, modal2, modal3];

        // Glass disabled: drop every participant's source so the live chain stops entirely.
        if (!glassEnabled) {
            for (let li = 0; li < participantLayers.length; li++) {
                let layer = participantLayers[li];
                for (let k = 0; k < layer.children.length; k++) {
                    let q = layer.children[k];
                    if (q && ("backdropSource" in q))
                        q.backdropSource = null;
                }
            }
            return;
        }

        // Collect participants in global z order (layer.z, then item.z, then document order).
        let participants = [];
        for (let li = 0; li < participantLayers.length; li++) {
            let layer = participantLayers[li];
            let kids = [];
            for (let k = 0; k < layer.children.length; k++) {
                let kid = layer.children[k];
                if (!kid || !("backdropSource" in kid))
                    continue;
                kids.push({
                    item: kid,
                    idx: k
                });
            }
            kids.sort((a, b) => {
                let d = (a.item.z || 0) - (b.item.z || 0);
                return d !== 0 ? d : (a.idx - b.idx);
            });
            for (let kd of kids)
                participants.push(kd.item);
        }

        // One slot per participant. Base leaves are shared (the two leaf layers); lowerViewers
        // grows as we walk up the chain.
        let baseLeaves = [background, presentation];
        for (let i = 0; i < participants.length; i++) {
            let p = participants[i];
            let slot = glassSlotComponent.createObject(glassSlotHolder, {
                "baseLeaves": baseLeaves,
                "lowerViewers": participants.slice(0, i)
            });
            _glassSlots.push(slot);
            p.backdropSource = slot;
        }
    }

    TapHandler {
        target: null
        onGrabChanged: (transition, eventPoint) => {
            // Observe taps without accepting the initial mouse press: the stage can
            // overlay sibling Flickables which still need normal event delivery.
            if (transition === PointerDevice.GrabPassive)
                eventPoint.accepted = false;
        }
        onTapped: (point, button) => {
            // While fullscreen the scrim handles taps (margin tap exits); ignore stage taps.
            if (wafflesRoot._fullscreenViewer)
                return;
            // A tap that lands on the launcher is the launcher's to handle (e.g. opening an item).
            // This stage TapHandler also fires for that same tap (drag-threshold TapHandlers don't
            // grab exclusively), so without this guard the select-by-location below would run with
            // the tap point on the launcher — not over the freshly-centred viewer — and call
            // selectViewer(null), deselecting the viewer the launcher just opened (its controls
            // then never show). Skip selection changes for taps over the visible launcher.
            if (_private.launcher && _private.launcher.visible && _private.launcher.contains(_private.launcher.mapFromGlobal(point.globalPosition)))
                return;
            if (tapCount === wafflesRoot.activationTapCount) {
                switch (wafflesRoot.activationAction) {
                case "launcher":
                    if (_private.launcher) {
                        _private.launcher.x = Math.round(point.position.x - _private.launcher.width / 2);
                        _private.launcher.y = Math.round(point.position.y);
                        if ("shown" in _private.launcher)
                            _private.launcher.shown = true;
                    }
                    break;
                case "quickmenu":
                    wafflesRoot.quickMenuRequested(point.position);
                    break;
                }
            }
            wafflesRoot.selectViewer(wafflesRoot.viewerAt(point.globalPosition));
        }
    }
}

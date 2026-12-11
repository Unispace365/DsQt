pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Window
import Dsqt.Core

/// \brief main window for DsQt QML applications.
ApplicationWindow {
    readonly property var windowProxy: DsSettings.engine?.engine?.window ?? undefined

    id: window
    flags: Qt.Window
    title: `${Application.name} (${Application.version})`
    visible: false // Will become visible once setup.
    color: "black"

    property alias mouseTouchEnabled: mouseTouch.enabled
    property alias mouseTouchIndicatorsVisible: mouseTouchOverlay.visible
    DsMouseTouch {
        id: mouseTouch
        window: window
    }

    DsMouseTouchOverlay {
        id: mouseTouchOverlay
        parent: window.Overlay.overlay
        anchors.fill: parent
        z: 1000000
        points: mouseTouch.touchPoints
    }

    // Keep track of active changes.
    onActiveChanged: {
        if (active) {
            console.log("Window is now front-most / active")
            refocusTimer.stop()
        } else {
            console.log("Window is no longer front-most")
            if((windowProxy.forceToFront ?? false) && (flags & Qt.FramelessWindowHint)) {
                refocusTimer.start()
            } else {
                refocusTimer.stop()
            }
        }
    }

    Timer {
        id: refocusTimer
        interval: windowProxy.forceToFrontInterval ?? 2000
        repeat: true
        onTriggered: DsWindowHelper.forceToFront(window)
    }

    // Keep track of the user moving the window to another screen, so that
    // toggling full screen (F) uses the screen the window is on now. Stored
    // apart from displayIndex/displayName: assigning those would break their
    // bindings to the settings.
    onScreenChanged: {
        if(_.applying || _.mode === "desktop")
            return
        var screens = Application.screens
        for(var i=0; i<screens.length; ++i) {
            if(window.screen.virtualX === screens[i].virtualX &&
               window.screen.virtualY === screens[i].virtualY) {
                _.movedToDisplay = i
                return
            }
        }
    }

    // Encapsulte properties to make them private.
    Item {
        id: _
        property string mode: windowProxy.mode ?? "window"         // "window", "display", "desktop"
        property real margin: windowProxy.margin ?? 100            // Default to 0.
        property string displayName: windowProxy.displayName ?? "" // If specified, will lookup the display index by name...
        property int  displayIndex: windowProxy.displayIndex ?? 0  // ...otherwise, will use this index.
        property int preferredWidth: windowProxy.width ?? 0        //
        property int preferredHeight: windowProxy.height ?? 0      //

        property int movedToDisplay: -1 // screen the user moved the window to; wins over the settings
        property bool applying: false   // true while applyMode() lays the window out
        property bool ready: false      // set once the initial layout is applied

        // Changing these settings at runtime (e.g. from the settings viewer)
        // re-applies the window layout. Width, height and margin are left out on
        // purpose: applying hides and re-shows the window, which would flicker
        // while a value is being dragged.
        onModeChanged: if (ready) window.applyMode()
        onDisplayIndexChanged: { movedToDisplay = -1; if (ready) window.applyMode() }
        onDisplayNameChanged: { movedToDisplay = -1; if (ready) window.applyMode() }

        function getDisplayIndex() : int {
            var screens = Application.screens

            if(movedToDisplay >= 0 && movedToDisplay < screens.length)
                return movedToDisplay

            if(displayName !== "") {
                for(var i=0; i<screens.length; ++i) {
                    if(screens[i].name === displayName) {
                        return i
                    }
                }
            }

            // Default to main screen if index is invalid.
            return displayIndex >= screens.length ? 0 : displayIndex
        }
    }

    /// Allow the application to quit by pressing ESCAPE. CTRL+Q is handled by the menu bar. ALT+F4 is supported by default.
    Shortcut {
        sequence: "ESCAPE"
        autoRepeat: false
        context: Qt.ApplicationShortcut
        onActivated: Ds.engine.quit(false)
    }

    /// Lays the window out for the "mode" setting: "desktop", "display" or "window".
    function applyMode() {
        _.applying = true
        if(_.mode === "desktop") { spanDesktop() }
        else if(_.mode === "display") { spanDisplay() }
        else { centerOnScreen() }
        _.applying = false
    }

    function spanDesktop() {
        visible = false

        // Create a borderless window.
        flags |= Qt.FramelessWindowHint

        // The bounding box of all screens, independent of where the window is
        // now (it may be switching from another mode at runtime).
        var screens = Qt.application.screens
        var left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity
        for(var i=0; i<screens.length; ++i) {
            left = Math.min(left, screens[i].virtualX)
            top = Math.min(top, screens[i].virtualY)
            right = Math.max(right, screens[i].virtualX + screens[i].width)
            bottom = Math.max(bottom, screens[i].virtualY + screens[i].height)
        }
        x = left
        y = top
        width = right - left
        height = bottom - top

        visible = true
    }

    function spanDisplay() {
        visible = false

        // Create a borderless window.
        flags |= Qt.FramelessWindowHint

        // Assign the window to its screen.
        var screens = Qt.application.screens
        screen = screens[_.getDisplayIndex()]

        // Move and resize the window.
        x = screen.virtualX
        y = screen.virtualY
        width = screen.width
        height = screen.height

        visible = true
    }

    function centerOnScreen() {
        visible = false

        // Create a bordered window.
        flags &= ~Qt.FramelessWindowHint

        // Assign the window to its screen.
        var screens = Qt.application.screens
        screen = screens[_.getDisplayIndex()]

        // Adjust the preferred dimensions if they don't fit on the selected screen.
        var availableWidth = screen.width - 2 * _.margin
        var availableHeight = screen.height - 2 * _.margin
        var preferredWidth = _.preferredWidth > 0 ? _.preferredWidth : availableWidth
        var preferredHeight = _.preferredHeight > 0 ? _.preferredHeight : availableHeight
        if(preferredWidth > availableWidth || preferredHeight > availableHeight ) {
            var preferredAspect = preferredWidth / preferredHeight
            var availableAspect = availableWidth / availableHeight
            if( availableAspect > preferredAspect) {
                preferredHeight = Math.min(preferredHeight, availableHeight)
                preferredWidth = preferredHeight * preferredAspect;
            } else {
                preferredWidth = Math.min(preferredWidth, availableWidth)
                preferredHeight = preferredWidth / preferredAspect;
            }
        }

        // Move and resize the window.
        x = screen.virtualX + 0.5 * (screen.width - preferredWidth)
        y = screen.virtualY + 0.5 * (screen.height - preferredHeight)
        width = preferredWidth
        height = preferredHeight

        visible = true
    }

    /// Set this to your TouchFilter instance before the TouchFilter Debug window
    /// is first opened from the Tools menu.  Uses var to avoid importing Dsqt.Touch
    /// in this file; the controls window performs its own type check at runtime.
    property var touchFilterForDebug: null

    // Optional module-provided window, kept independent of the fitted application canvas.
    property Component sizingDebugView: null
    property bool sizingDebugVisible: false
    Loader {
        id: sizingDebugLoader
        active: window.sizingDebugVisible && window.sizingDebugView !== null
        sourceComponent: window.sizingDebugView
    }
    Connections {
        target: sizingDebugLoader.item
        function onClosing(close) { Qt.callLater(() => { window.sizingDebugVisible = false; }); }
    }

    /// Setup the window after construction.
    Component.onCompleted: {
        // Load the content browser helper dynamically from the (optional) Bridge
        // module. Using the module/type overload lets us instantiate the C++
        // DsContentBrowserHelper (QML_ELEMENT) without importing Dsqt.Bridge here,
        // so Core keeps building even when Bridge is unavailable.
        contentBrowserComponent = Qt.createComponent("Dsqt.Bridge", "DsContentBrowserHelper")
        if (contentBrowserComponent.status === Component.Error) {
            console.warn("DsAppBase: Bridge module not available - content browser disabled")
            contentBrowserComponent = null
        }

        // Load TouchFilter controls window dynamically from Touch module.
        touchFilterDebugComponent = Qt.createComponent("qrc:/qt/qml/Dsqt/Touch/qml/TouchFilterControlsWindow.qml")
        if (touchFilterDebugComponent.status === Component.Error) {
            console.warn("DsAppBase: Touch module not available - touch filter controls disabled")
            touchFilterDebugComponent = null
        }

        // Adjust position and size based on specified mode.
        applyMode()
        _.ready = true
    }

    /// Allow full-screen toggle for windows.
    Shortcut {
        sequence: "F"
        autoRepeat: false
        context: Qt.ApplicationShortcut
        enabled: _.mode !== "desktop"
        onActivated: {
            if( flags & Qt.FramelessWindowHint ) { centerOnScreen() }
            else { spanDisplay() }
        }
    }

    /// Allow showing and hiding the menu bar by pressing E.
    Shortcut {
        sequence: "E"
        autoRepeat: false
        context: Qt.ApplicationShortcut
        onActivated: {
            menuBar.visible = !menuBar.visible
        }
    }

    /// The default menu bar.
    menuBar: DsAppMenuBar {
        id: windowMenuBar
        palette: window.palette
        visible: false
        sizingDebugAvailable: window.sizingDebugView !== null
        sizingDebugChecked: window.sizingDebugVisible
        onSizingDebugTriggered: checked => { window.sizingDebugVisible = checked; }

        property DsTextFileViewer appLogWindow: null
        onLogsApplicationTriggered: (isChecked) => {
            appLogWindow = window.toggleLogWindow(appLogWindow, "appLog", "Application Log", Ds.env.logFile(), isChecked,
                                                  (isVisible) => { windowMenuBar.logsApplicationChecked = isVisible })
        }

        property DsTextFileViewer bridgeSyncLogWindow: null
        onLogsBridgeSyncTriggered: (isChecked) => {
            let base = Ds.env.expand(engineProxy.getString("engine.resource.location", "%DOCUMENTS%/downstream"))
            if (!base.endsWith("/")) base += "/"
            bridgeSyncLogWindow = window.toggleLogWindow(bridgeSyncLogWindow, "bridgeSyncLog", "BridgeSync Log", base + "logs/bridgesync.log", isChecked,
                                                         (isVisible) => { windowMenuBar.logsBridgeSyncChecked = isVisible })
        }

        property DsTextFileViewer appHostLogWindow: null
        onLogsAppHostTriggered: (isChecked) => {
            const file = Ds.env.expand(engineProxy.getString("appHost.logFile", "%DOCUMENTS%/downstream/common/dsapphost/logs/apphost.log"))
            appHostLogWindow = window.toggleLogWindow(appHostLogWindow, "appHostLog", "AppHost Log", file, isChecked,
                                                      (isVisible) => { windowMenuBar.logsAppHostChecked = isVisible })
        }

        property var touchFilterDebugWindow: null
        onTouchFilterDebugTriggered: (isChecked) => {
            if (window.touchFilterDebugComponent === null) {
                console.warn("TouchFilter debug not available")
                windowMenuBar.touchFilterDebugChecked = false
                return
            }
            if (touchFilterDebugWindow === null) {
                touchFilterDebugWindow = window.touchFilterDebugComponent.createObject(window, {
                                                                                           touchFilter: window.touchFilterForDebug
                                                                                       })
                touchFilterDebugWindow.closing.connect(() => { windowMenuBar.touchFilterDebugChecked = false })
                DsToolWindows.track(touchFilterDebugWindow, "touchFilterDebug")
            }
            touchFilterDebugWindow.visible = isChecked
            if (isChecked) touchFilterDebugWindow.raise()
        }

        property var contentBrowser: null
        onContentBrowseToggled: (isChecked) => {
            if (window.contentBrowserComponent === null) {
                console.warn("Content browser not available")
                windowMenuBar.contentBrowseChecked = false
                return
            }
            if(contentBrowser === null) {
                contentBrowser = window.contentBrowserComponent.createObject(window)
                // Keep the menu checkbox in sync even when the window is closed
                // via its own close button (helper emits visibleChanged on hide).
                contentBrowser.visibleChanged.connect( (isVisible) => { windowMenuBar.contentBrowseChecked = isVisible } )
            }
            contentBrowser.setVisible(isChecked)
        }

        onSettingsTriggered: (isChecked) => { settingsViewer.setVisible(isChecked) }

    }

    /// Provides access to the settings.
    DsSettingsProxy {
        id: engineProxy
        target: "engine"
    }

    /// Log viewer, one window per log.
    Component {
        id: logViewer
        DsTextFileViewer {}
    }

    /// Shows or hides a log window, creating it on first use. Returns the window.
    function toggleLogWindow(logWindow, key, title, file, isChecked, onVisibleChanged) {
        if (logWindow === null) {
            logWindow = logViewer.createObject(window, { title: title })
            logWindow.visibleChanged.connect(() => onVisibleChanged(logWindow.visible))
            DsToolWindows.track(logWindow, key)
        }
        // Read the path each time: the setting may have changed.
        logWindow.file = file
        logWindow.visible = isChecked
        if (isChecked) logWindow.raise()
        return logWindow
    }

    /// Settings viewer — shows all registered SettingsFile instances as tabs.
    DsSettingsViewerHelper {
        id: settingsViewer
        onVisibleChanged: (isVisible) => { windowMenuBar.settingsChecked = isVisible }
    }

    /// Content browser helper component (loaded dynamically from Bridge module)
    property Component contentBrowserComponent: null

    /// TouchFilter debug controls window component (loaded dynamically from Touch module)
    property Component touchFilterDebugComponent: null

}

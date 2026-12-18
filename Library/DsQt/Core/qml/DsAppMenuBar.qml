import QtQuick
import QtQuick.Controls

MenuBar {
    id: menuBar

    signal fileInfoTriggered()
    signal logsApplicationTriggered(bool checked)
    signal logsBridgeSyncTriggered(bool checked)
    signal logsAppHostTriggered(bool checked)
    signal settingsTriggered(bool checked)
    signal contentBrowseToggled(bool checked)  // Use a parameter for checkable actions
    signal helpShortcutsTriggered()
    signal touchFilterDebugTriggered(bool checked)
    signal sizingDebugTriggered(bool checked)
    property bool sizingDebugAvailable: false
    property alias sizingDebugChecked: sizingDebugAction.checked

    property alias logsApplicationChecked: logsApplicationAction.checked
    property alias logsBridgeSyncChecked: logsBridgeSyncAction.checked
    property alias logsAppHostChecked: logsAppHostAction.checked
    property alias contentBrowseChecked: contentBrowseAction.checked
    property alias touchFilterDebugChecked: touchFilterDebugAction.checked
    property alias settingsChecked: settingsAction.checked


    contentItem: Item {
        implicitHeight: row.implicitHeight
        Row {
            id: row
            anchors.centerIn: parent
            Repeater {
                model: menuBar.contentModel
            }
        }
    }

    Menu {
        id: fileMenu
        title: "File"
        width: 200
        // Action {
        //     text: "Info"
        //     shortcut: "CTRL+I"
        //     onTriggered: menuBar.fileInfoTriggered()
        // }
        // MenuSeparator {}

        Action {
            text: "Quit and Stop AppHost"
            shortcut: "CTRL+SHIFT+Q"
            onTriggered: Ds.engine.quit(true)
        }

        //Quit should always be last.
        Action {
            text: "Quit"
            shortcut: "CTRL+Q"
            onTriggered: Ds.engine.quit(false)
        }

    }
    Menu {
        id: apphostMenu
        title: "AppHost"
        width: 200
        Action {
            text: "Stop AppHost"
            onTriggered: DsAppHost.exit()
        }

        Action {
            text: "Kiosk"
            onTriggered: DsAppHost.kiosk()
        }

        Action {
            text: "Un-Kiosk"
            onTriggered: DsAppHost.unkiosk()
        }

        Action {
            text: "Restart AppHost"
            onTriggered: DsAppHost.reconfigure()
        }

        // Action {
        //     text: "Status"
        //     onTriggered: DsAppHost.getStatus()
        // }
    }
    Menu {
        id: logsMenu
        title: "Logs"
        width: 250
        Action {
            id: logsApplicationAction
            text: "Application"
            shortcut: "C" // "CTRL+L,CTRL+A"
            checkable: true
            onTriggered: menuBar.logsApplicationTriggered(checked)
        }
        Action {
            id: logsBridgeSyncAction
            text: "BridgeSync"
            shortcut: "SHIFT+/" // "CTRL+L,CTRL+B"
            checkable: true
            onTriggered: menuBar.logsBridgeSyncTriggered(checked)
        }
        Action {
            id: logsAppHostAction
            text: "AppHost"
            shortcut: "CTRL+L,CTRL+H"
            checkable: true
            onTriggered: menuBar.logsAppHostTriggered(checked)
        }
    }
    Menu {
        id: toolsMenu
        title: "Tools"
        width: 200
        Action {
            text: qsTr("Open Data Folder")
            onTriggered: {
                if (!Qt.openUrlExternally(Ds.env.expandUrl("%LOCAL%")))
                    console.warn("Could not open data folder:", Ds.env.expand("%LOCAL%"))
            }
        }

        Action {
            id: settingsAction
            checkable: true
            text: "Settings"
            onTriggered: menuBar.settingsTriggered(checked)
        }

        Action {
            id: contentBrowseAction
            text: "Content Browser"
            checkable: true
            onTriggered: menuBar.contentBrowseToggled(checked)
        }

        Action {
            id: touchFilterDebugAction
            text: "TouchFilter Debug"
            checkable: true
            onTriggered: menuBar.touchFilterDebugTriggered(checked)
        }
        Action {
            id: sizingDebugAction
            objectName: "wafflesSizingAction"
            text: qsTr("Waffles Sizing")
            enabled: menuBar.sizingDebugAvailable
            checkable: true
            onTriggered: menuBar.sizingDebugTriggered(checked)
        }
    }
    Menu {
        id: helpMenu
        title: "Help"
        width: 200
        Action {
            text: "Shortcuts"
            onTriggered: menuBar.helpShortcutsTriggered()
        }
    }
}

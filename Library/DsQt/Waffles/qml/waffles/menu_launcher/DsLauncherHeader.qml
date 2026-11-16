pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Dsqt.Waffles

// Replaceable visual. The launcher supplies this property after loading.
// Emit viewModeRequested; the launcher owns the actual mode and drag handling.
Item {
    id: root
    property var launcher: null
    signal viewModeRequested(string mode)
    implicitHeight: DsTheme.dp(28) + titleText.height
                    + (tabs.visible ? DsTheme.dp(14) + tabs.height : 0)

    Text {
        id: titleText
        objectName: "launcherTitle"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: DsTheme.dp(28)
        anchors.leftMargin: DsTheme.dp(24)
        anchors.rightMargin: DsTheme.dp(24)
        text: root.launcher ? root.launcher.title : ""
        color: DsTheme.surfaceText
        font.family: root.launcher ? root.launcher.fontFamily : "Roboto"
        font.pixelSize: root.launcher ? root.launcher.fontSize(32) : DsTheme.dp(32)
        font.weight: Font.Thin
        font.letterSpacing: 0.5
        wrapMode: Text.WordWrap
        maximumLineCount: 2
        elide: Text.ElideRight
    }

    component TabPill: Rectangle {
        id: pill
        property string label
        property string iconName
        property bool active: false
        signal clicked()
        implicitWidth: DsTheme.dp(130) * (root.launcher ? Math.max(1, root.launcher.textScale) : 1)
        implicitHeight: Math.max(DsTheme.dp(46), tabText.implicitHeight + DsTheme.dp(20))
        radius: height / 2
        color: pill.active ? DsTheme.selectedSurface : DsTheme.surfaceVariant
        border.color: DsTheme.stroke
        border.width: pill.active ? 0 : 1
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: DsTheme.dp(14)
            anchors.rightMargin: DsTheme.dp(16)
            spacing: DsTheme.dp(8)
            DsLauncherIcon {
                Layout.preferredWidth: DsTheme.dp(22)
                Layout.preferredHeight: DsTheme.dp(22)
                sourceSize: DsTheme.dp(22)
                source: root.launcher ? root.launcher.iconSource(pill.iconName) : ""
                color: pill.active ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
            }
            Text {
                id: tabText
                Layout.fillWidth: true
                text: pill.label
                color: pill.active ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
                font.family: root.launcher ? root.launcher.fontFamily : "Roboto"
                font.pixelSize: root.launcher ? root.launcher.fontSize(16) : DsTheme.dp(16)
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
            }
        }
        TapHandler {
            gesturePolicy: TapHandler.ReleaseWithinBounds
            grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.ApprovesTakeOverByItems
            onTapped: pill.clicked()
        }
    }

    RowLayout {
        id: tabs
        anchors.top: titleText.bottom
        anchors.left: titleText.left
        anchors.right: titleText.right
        anchors.topMargin: DsTheme.dp(14)
        spacing: DsTheme.dp(14)
        visible: root.launcher && (root.launcher.contentTabVisible || root.launcher.searchTabVisible)
        TabPill {
            id: contentTab
            visible: root.launcher && root.launcher.contentTabVisible
            Layout.maximumWidth: implicitWidth
            Layout.fillWidth: true
            label: qsTr("Content")
            active: root.launcher && root.launcher.viewMode === "content"
            iconName: active ? "content_selected" : "content"
            onClicked: root.viewModeRequested("content")
        }
        TabPill {
            id: searchTab
            visible: root.launcher && root.launcher.searchTabVisible
            Layout.maximumWidth: implicitWidth
            Layout.fillWidth: true
            label: qsTr("Search")
            active: root.launcher && root.launcher.viewMode === "search"
            iconName: active ? "search_selected" : "search"
            onClicked: root.viewModeRequested("search")
        }
        Item { Layout.fillWidth: true }
    }
}

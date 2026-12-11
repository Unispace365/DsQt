pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import Dsqt.Waffles

// Replaceable visual. The launcher supplies this property after loading.
// Emit viewModeRequested; the launcher owns the actual mode and drag handling.
Item {
    id: root
    property var launcher: null
    function dp(size) { return root.launcher ? root.launcher.dp(size) : DsTheme.dp(size); }
    function metric(name, fallback) { return root.launcher ? root.launcher.metric(name, fallback) : root.dp(fallback); }
    function fontMetric(name, fallback) { return root.launcher ? root.launcher.fontMetric(name, fallback) : root.dp(fallback); }
    signal viewModeRequested(string mode)
    implicitHeight: root.dp(28) + titleText.height
                    + (tabs.visible ? root.dp(14) + tabs.height : 0)

    Text {
        id: titleText
        objectName: "launcherTitle"
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.topMargin: root.dp(28)
        anchors.leftMargin: root.metric("horizontalPadding", 24)
        anchors.rightMargin: root.metric("horizontalPadding", 24)
        text: root.launcher ? root.launcher.title : ""
        color: DsTheme.surfaceText
        font.family: root.launcher ? root.launcher.fontFamily : "Roboto"
        font.pixelSize: root.fontMetric("titleFontSize", 32)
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
        implicitWidth: Math.max(root.metric("tabMinimumWidth", 130), tabText.implicitWidth + root.metric("tabIconSize", 22) + root.dp(38))
        implicitHeight: Math.max(root.metric("tabMinimumHeight", 46), tabText.implicitHeight + root.dp(20))
        radius: height / 2
        color: pill.active ? DsTheme.selectedSurface : DsTheme.surfaceVariant
        border.color: DsTheme.stroke
        border.width: pill.active ? 0 : 1
        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: root.dp(14)
            anchors.rightMargin: root.dp(16)
            spacing: root.dp(8)
            DsLauncherIcon {
                Layout.preferredWidth: root.metric("tabIconSize", 22)
                Layout.preferredHeight: root.metric("tabIconSize", 22)
                sourceSize: root.metric("tabIconSize", 22)
                source: root.launcher ? root.launcher.iconSource(pill.iconName) : ""
                color: pill.active ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
            }
            Text {
                id: tabText
                Layout.fillWidth: true
                text: pill.label
                color: pill.active ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
                font.family: root.launcher ? root.launcher.fontFamily : "Roboto"
                font.pixelSize: root.fontMetric("tabFontSize", 16)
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
        anchors.topMargin: root.dp(14)
        spacing: root.dp(14)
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

pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Layouts
import QtQuick.Effects
import Dsqt.Waffles

// Visual only. DsContentLauncher retains row activation and scrolling.
Item {
    id: lrow
    property var launcher: null
    property var entry: null
    property bool selected: false

    implicitHeight: Math.max(DsTheme.dp(52), rowTitle.implicitHeight + DsTheme.dp(16))

    // Selected-row background (Primary-50 across the full row).
    Rectangle {
        anchors.fill: parent
        color: lrow.selected ? DsTheme.selectedSurface : "transparent"
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: DsTheme.dp(24)
        anchors.rightMargin: DsTheme.dp(24)
        spacing: DsTheme.dp(12)

        // Leading 34x34. Three states:
        //   - thumbnail present   → rounded thumbnail
        //   - drillable, no thumb → Tonal-10 rounded square + kind icon (folder / playlist)
        //   - leaf, no thumb      → empty (rare; could add per-kind leaf icons later)
        Item {
            Layout.preferredWidth: DsTheme.dp(34)
            Layout.preferredHeight: DsTheme.dp(34)

            // Kind-icon container for drillable items without a thumbnail.
            Rectangle {
                anchors.fill: parent
                radius: DsTheme.dp(10)
                color: DsTheme.surfaceVariant
                visible: lrow.entry && lrow.entry.hasChildren && !lrow.entry.thumbnail
            }
            DsLauncherIcon {
                anchors.centerIn: parent
                visible: lrow.entry && lrow.entry.hasChildren && !lrow.entry.thumbnail
                sourceSize: DsTheme.dp(20)
                source: lrow.launcher && lrow.entry ? lrow.launcher.iconSource(lrow.launcher._leadingIconFor(lrow.entry.kind)) : ""
                color: lrow.selected ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
            }

            // Thumbnail — rounded via MultiEffect mask. Always shown when present, even on
            // drillable items (a folder/Asset/playlist with a cover image looks nicer than
            // the icon fallback). The trailing chevron still indicates drillability.
            Image {
                id: thumbImg
                anchors.fill: parent
                source: (lrow.entry && lrow.entry.thumbnail) ? lrow.entry.thumbnail : ""
                visible: false
                fillMode: Image.PreserveAspectCrop
                asynchronous: true
                smooth: true
                sourceSize.width: 68
                sourceSize.height: 68
            }
            Rectangle {
                id: thumbMask
                anchors.fill: parent
                radius: DsTheme.dp(10)
                visible: false
                layer.enabled: true
            }
            MultiEffect {
                anchors.fill: parent
                visible: lrow.entry && lrow.entry.thumbnail
                source: thumbImg
                maskEnabled: true
                maskSource: thumbMask
            }
        }

        // Title.
        Text {
            Layout.fillWidth: true
            id: rowTitle
            objectName: "launcherRowTitle"
            text: lrow.entry ? lrow.entry.title : ""
            color: lrow.selected ? DsTheme.selectedSurfaceText : DsTheme.surfaceText
            font.family: lrow.launcher ? lrow.launcher.fontFamily : "Roboto"
            font.pixelSize: lrow.launcher ? lrow.launcher.fontSize(14) : DsTheme.dp(14)
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        // Trailing — type icon (16x16) for media, chevron for hasChildren, empty otherwise.
        DsLauncherIcon {
            Layout.preferredWidth: DsTheme.dp(16)
            Layout.preferredHeight: DsTheme.dp(16)
            sourceSize: DsTheme.dp(16)
            visible: lrow.launcher && lrow.entry && (lrow.entry.hasChildren || lrow.launcher._typeIconFor(lrow.entry.kind) !== "")
            source: {
                if (!lrow.launcher || !lrow.entry) return "";
                if (lrow.entry.hasChildren) return lrow.launcher.iconSource("next");
                const t = lrow.launcher._typeIconFor(lrow.entry.kind);
                return t ? lrow.launcher.iconSource(t) : "";
            }
            color: lrow.selected ? DsTheme.selectedSurfaceText
                                 : Qt.rgba(DsTheme.surfaceText.r, DsTheme.surfaceText.g, DsTheme.surfaceText.b, 0.75)
        }
    }

    // Thin Tonal-10 divider at the bottom of every row (Figma look).
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 1
        color: DsTheme.stroke
        opacity: lrow.selected ? 0 : 0.6
    }

}

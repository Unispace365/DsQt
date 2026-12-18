pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Effects
import QtCanvas2D

Item {
    id: root

    required property var entry
    property var config
    property url iconSource
    property url arrowSource
    property real innerRadius: 125
    property real outerRadius: 230
    property real startAngle: 0
    property real sweepAngle: 40
    property real revealProgress: 1
    property bool selected: false
    property bool interactive: true
    property color highlightColor: "#00ADF7"
    readonly property bool available: root.entry?.available !== false
    readonly property bool pointerHighlighted: root.enabled && root.available
        && (segmentHover.hovered || segmentTap.pressed)

    readonly property real middleAngle: (startAngle + sweepAngle * 0.5 - 90) * Math.PI / 180
    readonly property real labelRadius: (innerRadius + outerRadius) * 0.5
    readonly property real labelX: width * 0.5 + Math.cos(middleAngle) * labelRadius
    readonly property real labelY: height * 0.5 + Math.sin(middleAngle) * labelRadius
    readonly property real labelInset: config?.labelInset ?? 6
    readonly property real labelSpacing: config?.labelSpacing ?? 4
    readonly property real borderWidth: config?.borderWidth ?? 4
    readonly property real highlightWidth: config?.highlightWidth ?? 8
    readonly property real highlightInset: config?.highlightInset ?? 2
    readonly property real labelHalfAngle: Math.min(180, Math.max(0, sweepAngle)) * Math.PI / 360
    readonly property real labelClearance: Math.max(0, Math.min(
        (outerRadius - innerRadius) * 0.5, labelRadius * Math.sin(labelHalfAngle)) - labelInset)

    // Largest centered, horizontal rectangle at this height that clears both arcs and sides.
    function labelWidth(labelHeight: real): real {
        const cx = Math.abs(Math.cos(root.middleAngle) * root.labelRadius)
        const cy = Math.abs(Math.sin(root.middleAngle) * root.labelRadius)
        const halfHeight = labelHeight * 0.5
        const outer = Math.max(0, root.outerRadius - root.labelInset)
        const inner = root.innerRadius + root.labelInset
        let halfWidth = Math.sqrt(Math.max(0, outer * outer
            - (cy + halfHeight) * (cy + halfHeight))) - cx
        const nearestY = Math.max(0, cy - halfHeight)
        if (nearestY < inner)
            halfWidth = Math.min(halfWidth, cx - Math.sqrt(inner * inner - nearestY * nearestY))
        if (root.sweepAngle < 360) {
            const sideRoom = root.labelRadius * Math.sin(root.labelHalfAngle) - root.labelInset
            for (const angle of [root.middleAngle - root.labelHalfAngle, root.middleAngle + root.labelHalfAngle]) {
                const horizontal = Math.abs(Math.sin(angle))
                if (horizontal > 0.000001)
                    halfWidth = Math.min(halfWidth,
                        (sideRoom - Math.abs(Math.cos(angle)) * halfHeight) / horizontal)
            }
        }
        return Math.max(0, halfWidth * 2)
    }

    readonly property real revealScale: 1 - Math.pow(1 - revealProgress, 3)
    property real highlightOpacity: root.available && selected ? 1 : 0

    signal highlighted(highlight: bool)
    signal selectedAt(position: point)
    onPointerHighlightedChanged: root.highlighted(root.pointerHighlighted)

    visible: revealProgress > 0 && outerRadius > innerRadius
    enabled: interactive && visible
    transform: Scale {
        origin.x: root.labelX
        origin.y: root.labelY
        xScale: root.revealScale
        yScale: root.revealScale
    }

    containmentMask: QtObject {
        function contains(point: point): bool {
            const dx = point.x - root.width * 0.5
            const dy = point.y - root.height * 0.5
            const distance = Math.sqrt(dx * dx + dy * dy)
            const angle = ((Math.atan2(dy, dx) * 180 / Math.PI + 90
                            - root.startAngle) % 360 + 360) % 360
            return distance > root.innerRadius && distance < root.outerRadius
                && angle < root.sweepAngle
        }
    }

    // Qt 6.12's Canvas2D technology preview renders through Qt Canvas Painter / QRhi.
    Canvas2D {
        id: canvas
        readonly property real padding: Math.max(root.config?.paintPadding ?? 24, root.highlightWidth * 2)
        x: -padding
        y: -padding
        width: root.width + padding * 2
        height: root.height + padding * 2
        fillColor: "transparent"
        alphaBlending: true

        onPaint: {
            const ctx = canvas.getContext("2d")
            if (!ctx || root.outerRadius <= root.innerRadius)
                return
            ctx.reset()
            const cx = root.width * 0.5 + canvas.padding
            const cy = root.height * 0.5 + canvas.padding
            const start = (root.startAngle - 90) * Math.PI / 180
            const end = start + root.sweepAngle * Math.PI / 180

            ctx.beginPath()
            if (root.sweepAngle >= 360) {
                ctx.circle(cx, cy, root.outerRadius)
                ctx.beginHoleSubPath()
                ctx.circle(cx, cy, root.innerRadius)
            } else {
                ctx.arc(cx, cy, root.outerRadius, start, end, false)
                ctx.lineTo(cx + Math.cos(end) * root.innerRadius,
                           cy + Math.sin(end) * root.innerRadius)
                ctx.arc(cx, cy, root.innerRadius, end, start, true)
                ctx.closePath()
            }
            ctx.fillStyle = "#cc191f25"
            ctx.fill()
            ctx.strokeStyle = "#2E3439"
            ctx.lineWidth = root.borderWidth
            ctx.stroke()

            if (root.highlightOpacity > 0) {
                ctx.beginPath()
                ctx.arc(cx, cy, Math.max(0, root.outerRadius - root.highlightInset), start, end, false)
                ctx.moveTo(cx + Math.cos(start) * (root.innerRadius + root.highlightInset),
                           cy + Math.sin(start) * (root.innerRadius + root.highlightInset))
                ctx.arc(cx, cy, root.innerRadius + root.highlightInset, start, end, false)
                ctx.strokeStyle = root.highlightColor
                ctx.globalAlpha = root.highlightOpacity * 0.45
                ctx.antialias = 10
                ctx.lineWidth = root.highlightWidth
                ctx.stroke()
                ctx.globalAlpha = root.highlightOpacity
                ctx.antialias = 1
                ctx.lineWidth = root.borderWidth
                ctx.stroke()
            }
        }
    }

    onInnerRadiusChanged: canvas.requestPaint()
    onOuterRadiusChanged: canvas.requestPaint()
    onStartAngleChanged: canvas.requestPaint()
    onSweepAngleChanged: canvas.requestPaint()
    onHighlightOpacityChanged: canvas.requestPaint()
    onHighlightColorChanged: canvas.requestPaint()
    onBorderWidthChanged: canvas.requestPaint()
    onHighlightWidthChanged: canvas.requestPaint()
    onHighlightInsetChanged: canvas.requestPaint()
    onVisibleChanged: {
        if (visible)
            canvas.requestPaint()
    }

    Behavior on highlightOpacity {
        NumberAnimation { duration: 200 }
    }

    FontMetrics {
        id: labelMetrics
        font: labelText.font
    }

    Item {
        id: label
        objectName: "quickMenuLabel"
        readonly property bool hasIcon: root.iconSource.toString().length > 0
        readonly property real iconWidth: hasIcon ? (root.entry?.iconWidth ?? icon.implicitWidth) : 0
        readonly property real iconHeight: hasIcon ? (root.entry?.iconHeight ?? icon.implicitHeight) : 0
        readonly property real iconScale: iconWidth > 0 && iconHeight > 0
            ? Math.min(1, width / iconWidth, height * 0.45 / iconHeight) : 0
        readonly property real spacing: hasIcon ? Math.min(root.labelSpacing, height * 0.06) : 0
        readonly property real contentHeight: icon.height + spacing + labelText.contentHeight

        height: Math.min(Math.SQRT2 * root.labelClearance,
            iconHeight + (hasIcon ? root.labelSpacing : 0) + labelMetrics.height * 2)
        width: root.labelWidth(height)
        x: root.labelX - width * 0.5
        y: root.labelY - height * 0.5
        opacity: root.revealProgress
        visible: width > 0 && height > 0
        // This rectangle is entirely inside the padded wedge, including font glyph overhang.
        clip: true

        Image {
            id: icon
            objectName: "quickMenuLabelIcon"
            source: root.iconSource
            x: (label.width - width) * 0.5
            y: (label.height - label.contentHeight) * 0.5
            width: label.iconWidth * label.iconScale
            height: label.iconHeight * label.iconScale
            sourceSize: Qt.size(root.entry?.iconWidth ?? 0, root.entry?.iconHeight ?? 0)
            fillMode: Image.PreserveAspectFit
        }

        Text {
            id: labelText
            objectName: "quickMenuLabelText"
            color: "#bbbbbb"
            font.pixelSize: root.entry?.fontSize ?? root.config?.fontSize ?? 8
            font.family: root.config?.fontFamily ?? "Helvetica Nueue"
            font.weight: root.config?.fontWeight ?? 400
            horizontalAlignment: Text.AlignHCenter
            text: root.entry?.iconText ?? ""
            textFormat: Text.PlainText
            width: label.width
            height: Math.max(0, label.height - icon.height - label.spacing)
            y: icon.y + icon.height + label.spacing
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            fontSizeMode: Text.Fit
            minimumPixelSize: Math.min(root.config?.minimumFontSize ?? 8, font.pixelSize)
            elide: Text.ElideRight
        }
    }

    Item {
        width: root.config?.arrowSize ?? 24
        height: width
        x: root.width * 0.5 + Math.cos(root.middleAngle) * root.innerRadius * 0.9 - width * 0.5
        y: root.height * 0.5 + Math.sin(root.middleAngle) * root.innerRadius * 0.9 - height * 0.5
        rotation: root.startAngle + root.sweepAngle * 0.5
        opacity: root.highlightOpacity
        visible: opacity > 0

        Image {
            id: arrow
            anchors.fill: parent
            source: root.arrowSource
            sourceSize: Qt.size(width, height)
            visible: false
        }
        MultiEffect {
            anchors.fill: arrow
            source: arrow
            colorization: 1
            colorizationColor: root.highlightColor
        }
    }

    HoverHandler {
        id: segmentHover
        enabled: root.available
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
    }

    TapHandler {
        id: segmentTap
        gesturePolicy: TapHandler.ReleaseWithinBounds
        enabled: root.available
        onTapped: eventPoint => root.selectedAt(root.mapToGlobal(eventPoint.position))
    }
}

import QtQuick
import "icons.js" as Icons

// Shared overlay scroll thumb for the result list, emoji grid and Settings pane.
// The track math accounts for the minimum thumb length so the thumb stays
// inside the viewport instead of overflowing into the footer, and the pill is
// rasterized by IconImageProvider so its rounded ends stay antialiased on the
// software backend and at fractional display scales. A wider invisible track
// MouseArea intercepts press/drag so scrollbar dragging follows the cursor
// instead of falling through to the Flickable's inverted pan gesture.
Item {
    id: thumb

    property Flickable flickable: null
    property real topOffset: 0
    property real trackInset: 6
    property real minimumLength: 28
    property color color: theme.uiTextPrimary
    property bool interactive: true
    readonly property bool dragging: trackArea.pressed
    readonly property bool hovered: trackArea.containsMouse

    readonly property real minY: flickable ? flickable.originY : 0
    readonly property real scrollSpan: flickable
                                       ? Math.max(0, flickable.contentHeight - flickable.height)
                                       : 0
    readonly property real trackLength: flickable
                                            ? Math.max(0, flickable.height - trackInset * 2)
                                            : 0
    readonly property real progress: {
        if (!flickable || scrollSpan <= 0.001)
            return 0
        return Math.max(0, Math.min(1, (flickable.contentY - minY) / scrollSpan))
    }
    readonly property real thumbLength: {
        if (!flickable || trackLength <= 0)
            return 0
        return Math.min(trackLength,
                        Math.max(minimumLength,
                                 flickable.visibleArea.heightRatio * trackLength))
    }
    readonly property real thumbTravel: Math.max(0, trackLength - thumbLength)
    readonly property bool hasOverflow: flickable
                                         ? flickable.contentHeight > flickable.height + 2
                                         : false

    function setProgress(nextProgress) {
        if (!thumb.flickable || thumb.scrollSpan <= 0.001)
            return
        const clamped = Math.max(0, Math.min(1, nextProgress))
        const nextY = thumb.minY + clamped * thumb.scrollSpan
        if (nextY !== thumb.flickable.contentY) {
            thumb.flickable.cancelFlick()
            thumb.flickable.contentY = nextY
        }
    }

    visible: hasOverflow && thumbLength > 0
    height: thumbLength
    y: topOffset + trackInset + progress * thumbTravel

    Image {
        anchors.fill: parent
        source: thumb.width > 0 && thumb.height > 0
                ? Icons.pillSource(thumb.color, thumb.width, thumb.height)
                : ""
        sourceSize: Qt.size(Math.max(1, thumb.width), Math.max(1, thumb.height))
        fillMode: Image.Stretch
        smooth: true
        cache: true
    }

    MouseArea {
        id: trackArea
        objectName: thumb.objectName ? thumb.objectName + "Track" : ""
        parent: thumb.parent
        z: thumb.z + 1
        visible: thumb.visible
        enabled: thumb.interactive && thumb.visible && thumb.hasOverflow && thumb.thumbTravel > 0.001
        hoverEnabled: true
        preventStealing: true
        acceptedButtons: Qt.LeftButton
        cursorShape: thumb.opacity > 0 ? Qt.PointingHandCursor : Qt.ArrowCursor

        readonly property real rightEdge: thumb.parent
                                          ? Math.min(thumb.parent.width, thumb.x + thumb.width + 4)
                                          : thumb.x + thumb.width
        width: Math.max(12, thumb.width + 8)
        x: rightEdge - width
        y: thumb.topOffset + thumb.trackInset
        height: thumb.trackLength

        property real dragGrabOffset: 0

        onPressed: function(mouse) {
            const thumbTop = thumb.progress * thumb.thumbTravel
            if (mouse.y >= thumbTop && mouse.y <= thumbTop + thumb.thumbLength) {
                dragGrabOffset = mouse.y - thumbTop
            } else {
                dragGrabOffset = thumb.thumbLength / 2
                thumb.setProgress((mouse.y - dragGrabOffset) / thumb.thumbTravel)
            }
            mouse.accepted = true
        }

        onPositionChanged: function(mouse) {
            if (!pressed || thumb.thumbTravel <= 0.001)
                return
            thumb.setProgress((mouse.y - dragGrabOffset) / thumb.thumbTravel)
        }
    }
}

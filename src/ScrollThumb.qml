import QtQuick
import "icons.js" as Icons

// Shared overlay scroll thumb for the result list, emoji grid and Settings pane.
// The track math accounts for the minimum thumb length so the thumb stays
// inside the viewport instead of overflowing into the footer, and the pill is
// rasterized by IconImageProvider so its rounded ends stay antialiased on the
// software backend and at fractional display scales.
Item {
    id: thumb

    property Flickable flickable: null
    property real topOffset: 0
    property real trackInset: 6
    property real minimumLength: 28
    property color color: theme.tinyTextPrimary

    readonly property real trackLength: flickable
                                            ? Math.max(0, flickable.height - trackInset * 2)
                                            : 0
    readonly property real progress: {
        if (!flickable)
            return 0
        const span = flickable.contentHeight - flickable.height
        if (span <= 0.001)
            return 0
        return Math.max(0, Math.min(1, flickable.contentY / span))
    }
    readonly property real thumbLength: {
        if (!flickable || trackLength <= 0)
            return 0
        return Math.min(trackLength,
                        Math.max(minimumLength,
                                 flickable.visibleArea.heightRatio * trackLength))
    }
    readonly property bool hasOverflow: flickable
                                         ? flickable.contentHeight > flickable.height + 2
                                         : false

    visible: hasOverflow && thumbLength > 0
    height: thumbLength
    y: topOffset + trackInset + progress * Math.max(0, trackLength - height)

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
}

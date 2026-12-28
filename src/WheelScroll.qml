import QtQuick

// Touchpad and mouse-wheel scrolling helper for Flickable/ListView/GridView.
// Omarchy's Hyprland default sets input:touchpad:scroll_factor = 0.4, so
// layer-shell surfaces receive touchpad pixelDelta at 40% without the
// per-window scroll_touchpad boost terminals get. Scaling pixelDelta by 3.0
// matches Omarchy's own shell layers (effective ~1.2×) and keeps mouse-wheel
// angleDelta scrolling responsive across every scrollable surface.
WheelHandler {
    id: wheelScroll

    required property Flickable flickable
    property real touchpadFactor: 3.0
    property real wheelStep: 108

    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
    target: null
    enabled: flickable !== null && flickable.visible && flickable.interactive

    onWheel: function(event) {
        if (!wheelScroll.flickable) {
            event.accepted = false
            return
        }
        const maxSpan = wheelScroll.flickable.contentHeight - wheelScroll.flickable.height
        if (maxSpan <= 0.5) {
            event.accepted = false
            return
        }
        const pixelY = event.pixelDelta.y
        const angleY = event.angleDelta.y
        let delta = 0
        if (pixelY !== 0) {
            delta = pixelY * wheelScroll.touchpadFactor
        } else if (angleY !== 0) {
            delta = (angleY / 120.0) * wheelScroll.wheelStep
        } else {
            event.accepted = false
            return
        }
        const minY = wheelScroll.flickable.originY
        const maxY = minY + maxSpan
        const nextY = Math.max(minY, Math.min(maxY, wheelScroll.flickable.contentY - delta))
        if (nextY !== wheelScroll.flickable.contentY) {
            wheelScroll.flickable.cancelFlick()
            wheelScroll.flickable.contentY = nextY
        }
        event.accepted = true
    }
}

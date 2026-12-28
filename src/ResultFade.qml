import QtQuick
import QtQuick.Effects
import TinySpot 1.0

Item {
    id: fade
    required property Flickable view
    readonly property real depth: Math.min(24, height / 2)
    readonly property bool software: GraphicsInfo.api === GraphicsInfo.Software
    readonly property Component effect: software ? null : gpuMask

    // Qt's software layer mirrors vertically around a device-pixel origin.
    // Convert that origin to logical units so scaled content stays aligned.
    readonly property real scaleFactor: Window.window?.devicePixelRatio ?? Screen.devicePixelRatio
    readonly property rect sourceRect: Qt.rect(0, software ? height * (1 / scaleFactor - 1) : 0,
                                               width, height)

    // Flickable normally reparents children into its scrolling contentItem.
    parent: view
    anchors.fill: parent
    z: 10

    EdgeMask {
        width: fade.width
        height: fade.depth
        visible: fade.software && !fade.view.atYBeginning
    }
    EdgeMask {
        anchors.bottom: parent.bottom
        width: fade.width
        height: fade.depth
        fromBottom: true
        visible: fade.software && !fade.view.atYEnd
    }

    Component {
        id: gpuMask
        MultiEffect {
            autoPaddingEnabled: false
            maskEnabled: true
            maskThresholdMin: 0.5
            maskSpreadAtMin: 1.0
            maskSource: mask
            Rectangle {
                id: mask
                width: fade.width
                height: fade.height
                layer.enabled: true
                visible: false
                gradient: Gradient {
                    GradientStop { position: 0; color: fade.view.atYBeginning ? "black" : "transparent" }
                    GradientStop { position: fade.depth / Math.max(1, fade.height); color: "black" }
                    GradientStop { position: 1 - fade.depth / Math.max(1, fade.height); color: "black" }
                    GradientStop { position: 1; color: fade.view.atYEnd ? "black" : "transparent" }
                }
            }
        }
    }
}

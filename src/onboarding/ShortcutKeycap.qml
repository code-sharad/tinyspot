import QtQuick

// Tactile dark skeuomorphic keycap: extruded bottom edge, thin top highlight,
// physical press movement and an accent glow while a shortcut is tested.
Item {
    id: keycap
    property string label: ""
    property bool highlighted: false
    readonly property bool reduceMotion: backend.reducedMotion
    readonly property bool hovered: hover.hovered

    implicitWidth: Math.max(74, capText.implicitWidth + 44)
    implicitHeight: 70

    // Extruded bottom edge / shadow.
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: 5
        height: keycap.height - 5
        radius: 14
        color: "#08080c"
    }

    // Soft accent glow behind the cap when activated.
    Rectangle {
        anchors.fill: body
        anchors.margins: -5
        radius: 19
        color: "transparent"
        border.width: 2
        border.color: "#a89cff"
        opacity: keycap.highlighted ? 0.70 : 0.0
        visible: opacity > 0.01

        Behavior on opacity {
            enabled: !keycap.reduceMotion
            NumberAnimation { duration: 160 }
        }
    }

    Rectangle {
        id: body
        x: 0
        y: keycap.highlighted ? 4 : 0
        width: parent.width
        height: parent.height - 5
        radius: 14
        scale: keycap.highlighted ? 0.96 : (tap.pressed ? 0.97 : 1.0)
        border.width: 1
        border.color: keycap.highlighted
                      ? "#b9b0ff"
                      : (keycap.hovered ? Qt.rgba(1, 1, 1, 0.34) : Qt.rgba(1, 1, 1, 0.16))
        gradient: Gradient {
            GradientStop { position: 0.0; color: keycap.highlighted ? "#403c62" : (keycap.hovered ? "#3b3947" : "#34323f") }
            GradientStop { position: 0.55; color: keycap.highlighted ? "#2b2849" : "#23222c" }
            GradientStop { position: 1.0; color: keycap.highlighted ? "#201d38" : "#181720" }
        }

        Behavior on y {
            enabled: !keycap.reduceMotion
            NumberAnimation { duration: 90 }
        }
        Behavior on scale {
            enabled: !keycap.reduceMotion
            NumberAnimation { duration: 90 }
        }

        // Thin illuminated upper edge.
        Rectangle {
            x: 12
            y: 1
            width: parent.width - 24
            height: 1
            color: Qt.rgba(1, 1, 1, keycap.highlighted ? 0.34 : 0.22)
        }

        Text {
            id: capText
            anchors.centerIn: parent
            text: keycap.label
            textFormat: Text.PlainText
            color: keycap.highlighted ? "#ffffff" : "#f1efff"
            font.family: theme.uiFontFamily
            font.pixelSize: 15
            font.weight: Font.DemiBold
        }
    }

    HoverHandler {
        id: hover
        cursorShape: Qt.PointingHandCursor
    }
    TapHandler {
        id: tap
        gesturePolicy: TapHandler.WithinBounds
        onTapped: keycap.clicked()
    }

    signal clicked()
}

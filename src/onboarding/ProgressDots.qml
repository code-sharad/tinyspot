import QtQuick

// Step indicator: the active step expands into an elongated glowing accent pill,
// inactive steps remain muted dots. Width changes respect reduced motion.
Item {
    id: dotsRoot
    property int stepCount: 3
    property int currentIndex: 0
    readonly property bool reduceMotion: backend.reducedMotion
    readonly property bool animEnabled: !dotsRoot.reduceMotion

    implicitWidth: dotsRow.implicitWidth
    implicitHeight: 14

    Row {
        id: dotsRow
        anchors.centerIn: parent
        spacing: 6

        Repeater {
            model: dotsRoot.stepCount

            delegate: Item {
                id: dotSlot
                required property int index
                readonly property bool current: index === dotsRoot.currentIndex

                width: current ? 26 : 6
                height: 14

                Behavior on width {
                    enabled: dotsRoot.animEnabled
                    NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
                }

                Rectangle {
                    visible: dotSlot.current
                    anchors.centerIn: parent
                    width: dotSlot.width + 14
                    height: 14
                    radius: 7
                    color: Qt.rgba(0.45, 0.39, 0.95, 0.22)
                }

                Rectangle {
                    anchors.centerIn: parent
                    width: dotSlot.width
                    height: 6
                    radius: 3
                    color: dotSlot.current ? "#9c90ff" : Qt.rgba(1, 1, 1, 0.24)
                }
            }
        }
    }
}

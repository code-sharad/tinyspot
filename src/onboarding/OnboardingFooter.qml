import QtQuick
import QtQuick.Layouts
import ".." as Shared

// Footer navigation bar separated by a subtle hairline: Back on the left,
// step dots centered, and the primary accent pill with a Return key badge.
Item {
    id: footer
    property int stepIndex: 0
    property int stepCount: 3
    property string primaryLabel: "Next"
    property bool backVisible: stepIndex > 0
    readonly property bool reduceMotion: backend.reducedMotion
    signal backRequested()
    signal primaryRequested()

    implicitHeight: 64

    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 1
        color: Qt.rgba(1, 1, 1, 0.09)
    }

    // ── Back pill ─────────────────────────────────────────────────────────
    Rectangle {
        id: backButton
        objectName: "onboardingBackButton"
        visible: footer.backVisible
        enabled: footer.backVisible
        x: 24
        anchors.verticalCenter: parent.verticalCenter
        width: backRow.implicitWidth + 28
        height: 34
        radius: 17
        color: backHover.hovered ? Qt.rgba(1, 1, 1, 0.10) : Qt.rgba(1, 1, 1, 0.055)
        border.color: backButton.activeFocus ? "#a99eff" : Qt.rgba(1, 1, 1, 0.12)
        border.width: 1
        activeFocusOnTab: visible

        Accessible.role: Accessible.Button
        Accessible.name: "Back"
        Accessible.focusable: true
        Accessible.onPressAction: footer.backRequested()

        Keys.onSpacePressed: function(event) {
            if (!event.isAutoRepeat)
                footer.backRequested()
            event.accepted = true
        }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat)
                footer.backRequested()
            event.accepted = true
        }
        Keys.onEnterPressed: function(event) {
            if (!event.isAutoRepeat)
                footer.backRequested()
            event.accepted = true
        }

        HoverHandler {
            id: backHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: footer.backRequested()
        }

        RowLayout {
            id: backRow
            anchors.centerIn: parent
            spacing: 6

            Shared.IconView {
                name: "chevron-left"
                color: Qt.rgba(1, 1, 1, 0.72)
                size: 13
                strokeWidth: 1.9
            }
            Text {
                text: "Back"
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.86)
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
            }
        }
    }

    // ── Progress dots ─────────────────────────────────────────────────────
    ProgressDots {
        objectName: "onboardingStepDots"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.verticalCenter: parent.verticalCenter
        stepCount: footer.stepCount
        currentIndex: footer.stepIndex
    }

    // ── Primary pill ──────────────────────────────────────────────────────
    Rectangle {
        id: primaryButton
        objectName: "onboardingPrimaryButton"
        anchors.right: parent.right
        anchors.rightMargin: 24
        anchors.verticalCenter: parent.verticalCenter
        width: primaryRow.implicitWidth + 30
        height: 36
        radius: 18
        gradient: Gradient {
            GradientStop { position: 0.0; color: primaryButton.pressed ? "#5d4fd6" : "#7d6ff2" }
            GradientStop { position: 1.0; color: primaryButton.pressed ? "#463ab3" : "#5f50d8" }
        }
        border.width: 1
        border.color: primaryButton.activeFocus ? "#ffffff" : Qt.rgba(1, 1, 1, 0.20)
        activeFocusOnTab: true
        scale: primaryButton.pressed ? 0.97 : 1.0
        readonly property bool pressed: primaryTap.pressed

        Behavior on scale {
            enabled: !footer.reduceMotion
            NumberAnimation { duration: 90 }
        }

        Accessible.role: Accessible.Button
        Accessible.name: footer.primaryLabel
        Accessible.focusable: true
        Accessible.onPressAction: footer.primaryRequested()

        Keys.onSpacePressed: function(event) {
            if (!event.isAutoRepeat)
                footer.primaryRequested()
            event.accepted = true
        }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat)
                footer.primaryRequested()
            event.accepted = true
        }
        Keys.onEnterPressed: function(event) {
            if (!event.isAutoRepeat)
                footer.primaryRequested()
            event.accepted = true
        }

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            id: primaryTap
            gesturePolicy: TapHandler.WithinBounds
            onTapped: footer.primaryRequested()
        }

        RowLayout {
            id: primaryRow
            anchors.centerIn: parent
            spacing: 8

            Text {
                objectName: "onboardingPrimaryLabel"
                text: footer.primaryLabel
                textFormat: Text.PlainText
                color: "#ffffff"
                font.family: theme.uiFontFamily
                font.pixelSize: 13
                font.weight: Font.DemiBold
            }

            Rectangle {
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: Math.max(18, keyBadgeText.implicitWidth + 8)
                implicitHeight: 18
                radius: 5
                color: Qt.rgba(1, 1, 1, 0.18)

                Text {
                    id: keyBadgeText
                    anchors.centerIn: parent
                    anchors.verticalCenterOffset: 1
                    text: "\u21B5"
                    textFormat: Text.PlainText
                    color: Qt.rgba(1, 1, 1, 0.92)
                    font.family: theme.uiFontFamily
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }
            }
        }
    }
}

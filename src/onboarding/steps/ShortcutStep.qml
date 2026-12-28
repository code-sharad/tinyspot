import QtQuick
import QtQuick.Layouts
import ".." as Onboarding
import "../.." as Shared

// Step 3 — Try Your Shortcut: tactile keycaps, live shortcut confirmation,
// click-to-record with conflict-safe Hyprland updates, and launch at login.
Item {
    id: shortcutStep
    objectName: "onboardingShortcutStep"

    property bool active: false
    property var host: null
    property string primaryLabel: "Get Started"

    property bool recording: false
    property bool confirmed: false
    property bool flashHighlight: false
    property string errorText: ""
    property string loginError: ""

    readonly property bool reduceMotion: backend.reducedMotion
    readonly property bool available: backend.desktopIntegration.available
    readonly property bool bound: backend.desktopIntegration.shortcut.length > 0
    readonly property string displayCombo: bound ? backend.desktopIntegration.shortcutDisplay
                                                 : "Alt + Space"
    readonly property var capTokens: displayCombo.split(" + ")

    function resetLocalState() {
        recording = false
        confirmed = false
        flashHighlight = false
        errorText = ""
        loginError = ""
    }

    function beginRecording() {
        if (!available) {
            errorText = "Shortcut editing needs Omarchy's Hyprland bindings.lua."
            return
        }
        recording = true
        confirmed = false
        flashHighlight = false
        errorText = ""
        recordingScope.forceActiveFocus()
    }

    function cancelRecording() {
        if (!recording)
            return false
        recording = false
        errorText = ""
        if (host)
            host.forceActiveFocus()
        return true
    }

    function handleCapture(event) {
        if (!recording)
            return
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        if (event.key === Qt.Key_Escape) {
            cancelRecording()
            event.accepted = true
            return
        }
        const mods = event.modifiers
        const hasMod = (mods & (Qt.ControlModifier | Qt.AltModifier | Qt.ShiftModifier | Qt.MetaModifier)) !== 0
        if (backend.desktopIntegration.isModifierKey(event.key)) {
            event.accepted = true
            return
        }
        if (!hasMod) {
            errorText = "Hold a modifier (Ctrl, Alt, Super or Shift) with a key."
            event.accepted = true
            return
        }
        const combo = backend.desktopIntegration.shortcutCombo(event.key, mods,
                                                               event.text ? event.text : "")
        if (combo.length === 0) {
            errorText = "That key can't be used. Try another combination."
            event.accepted = true
            return
        }
        if (!backend.desktopIntegration.applyShortcut(combo)) {
            const reason = backend.desktopIntegration.lastError
            errorText = reason.length > 0 ? reason : "Could not update the shortcut."
            event.accepted = true
            return
        }
        recording = false
        confirmed = false
        errorText = ""
        if (host)
            host.forceActiveFocus()
        event.accepted = true
    }

    function toggleLaunchAtLogin() {
        if (!backend.desktopIntegration.autostartAvailable) {
            loginError = "Launch at login is unavailable in this environment."
            return
        }
        const next = !backend.desktopIntegration.launchAtLogin
        if (!backend.desktopIntegration.setLaunchAtLogin(next)) {
            const reason = backend.desktopIntegration.lastError
            loginError = reason.length > 0 ? reason : "Could not update launch at login."
        } else {
            loginError = ""
        }
    }

    onActiveChanged: {
        resetLocalState()
        if (active)
            backend.desktopIntegration.refresh()
    }

    Component.onCompleted: {
        if (active)
            backend.desktopIntegration.refresh()
    }

    Connections {
        target: backend
        function onOnboardingShortcutTriggered() {
            if (!shortcutStep.active)
                return
            if (shortcutStep.recording) {
                shortcutStep.recording = false
                shortcutStep.errorText = "That combination is already your current shortcut."
                if (shortcutStep.host)
                    shortcutStep.host.forceActiveFocus()
                return
            }
            shortcutStep.confirmed = true
            shortcutStep.flashHighlight = true
            shortcutStep.errorText = ""
            pulseTimer.restart()
        }
    }

    Connections {
        target: backend.desktopIntegration
        function onShortcutChanged() {
            shortcutStep.confirmed = false
            shortcutStep.errorText = ""
            if (shortcutStep.recording) {
                shortcutStep.recording = false
                if (shortcutStep.host)
                    shortcutStep.host.forceActiveFocus()
            }
        }
        function onLaunchAtLoginChanged() {
            shortcutStep.loginError = ""
        }
    }

    Timer {
        id: pulseTimer
        interval: 520
        onTriggered: shortcutStep.flashHighlight = false
    }

    // Keyboard capture surface active while recording a replacement shortcut.
    FocusScope {
        id: recordingScope
        anchors.fill: parent
        focus: false

        Keys.onPressed: function(event) {
            if (shortcutStep.recording)
                shortcutStep.handleCapture(event)
        }
    }

    Text {
        id: shortcutTitle
        objectName: "onboardingShortcutTitle"
        x: 40
        y: 20
        width: parent.width - 80
        horizontalAlignment: Text.AlignHCenter
        text: "Try Your Shortcut"
        textFormat: Text.PlainText
        color: "#f7f6fb"
        font.family: theme.uiFontFamily
        font.pixelSize: 25
        font.weight: Font.DemiBold
    }

    Text {
        id: shortcutSubtitle
        objectName: "onboardingShortcutSubtitle"
        x: 40
        y: 58
        width: parent.width - 80
        horizontalAlignment: Text.AlignHCenter
        text: shortcutStep.recording
              ? "Press your new shortcut combination"
              : (shortcutStep.confirmed
                 ? "Shortcut works! TinySpot will open whenever you press it."
                 : (shortcutStep.bound
                    ? "Press these keys to open TinySpot."
                    : "No shortcut is set yet \u2014 click the keycaps to choose one."))
        textFormat: Text.PlainText
        color: shortcutStep.confirmed ? "#b9b0ff" : Qt.rgba(1, 1, 1, 0.58)
        font.family: theme.uiFontFamily
        font.pixelSize: 13
        elide: Text.ElideRight
    }

    Item {
        id: keysControl
        objectName: "onboardingShortcutKeys"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 104
        width: keysRow.implicitWidth
        height: keysRow.implicitHeight
        activeFocusOnTab: true

        readonly property bool focused: activeFocus

        Accessible.role: Accessible.Button
        Accessible.name: "Change shortcut, currently " + shortcutStep.displayCombo
        Accessible.description: "Click the keycaps to record a new shortcut"
        Accessible.focusable: true
        Accessible.onPressAction: {
            if (shortcutStep.recording)
                shortcutStep.cancelRecording()
            else
                shortcutStep.beginRecording()
        }

        Keys.onSpacePressed: function(event) {
            if (event.isAutoRepeat) {
                event.accepted = true
                return
            }
            if (shortcutStep.recording)
                shortcutStep.cancelRecording()
            else
                shortcutStep.beginRecording()
            event.accepted = true
        }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat) {
                if (shortcutStep.recording)
                    shortcutStep.cancelRecording()
                else
                    shortcutStep.beginRecording()
            }
            event.accepted = true
        }
        Keys.onEnterPressed: function(event) {
            if (!event.isAutoRepeat) {
                if (shortcutStep.recording)
                    shortcutStep.cancelRecording()
                else
                    shortcutStep.beginRecording()
            }
            event.accepted = true
        }

        Rectangle {
            visible: keysControl.focused && !shortcutStep.recording
            anchors.fill: parent
            anchors.margins: -8
            radius: 20
            color: "transparent"
            border.width: 1.5
            border.color: Qt.rgba(0.65, 0.60, 1.0, 0.65)
        }

        Row {
            id: keysRow
            x: 0
            y: 0
            spacing: 0

            Repeater {
                model: shortcutStep.capTokens

                delegate: Row {
                    id: keyPair
                    required property int index
                    required property string modelData
                    spacing: 12

                    Onboarding.ShortcutKeycap {
                        objectName: "onboardingKeycap"
                        label: keyPair.modelData
                        highlighted: shortcutStep.flashHighlight
                        opacity: shortcutStep.bound ? 1.0 : 0.78
                        onClicked: {
                            if (!shortcutStep.recording)
                                shortcutStep.beginRecording()
                        }
                    }

                    Text {
                        visible: keyPair.index < shortcutStep.capTokens.length - 1
                        anchors.verticalCenter: parent.verticalCenter
                        text: "+"
                        textFormat: Text.PlainText
                        color: Qt.rgba(1, 1, 1, 0.32)
                        font.family: theme.uiFontFamily
                        font.pixelSize: 18
                        font.weight: Font.Medium
                    }
                }
            }
        }
    }

    Text {
        id: helperLine
        objectName: "onboardingShortcutHelper"
        x: 50
        y: 184
        width: parent.width - 100
        height: 32
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: shortcutStep.errorText.length > 0
              ? shortcutStep.errorText
              : (shortcutStep.recording
                 ? "Recording \u2014 Esc cancels"
                 : "Click the keycaps to change shortcut")
        textFormat: Text.PlainText
        color: shortcutStep.errorText.length > 0
               ? "#ffbf8a"
               : (shortcutStep.recording ? "#c3bbff" : Qt.rgba(1, 1, 1, 0.40))
        font.family: theme.uiFontFamily
        font.pixelSize: 12
        wrapMode: Text.Wrap
        elide: Text.ElideRight
    }

    // Mini preview of the launcher that fades in after a successful shortcut test.
    Rectangle {
        id: previewBar
        objectName: "onboardingShortcutPreview"
        anchors.horizontalCenter: parent.horizontalCenter
        y: shortcutStep.confirmed ? 224 : 230
        width: 286
        height: 36
        radius: 12
        color: Qt.rgba(1, 1, 1, 0.065)
        border.width: 1
        border.color: shortcutStep.confirmed
                      ? Qt.rgba(0.55, 0.49, 1.0, 0.50)
                      : Qt.rgba(1, 1, 1, 0.10)
        opacity: shortcutStep.confirmed ? 1.0 : 0.0
        visible: opacity > 0.01

        Behavior on opacity {
            enabled: !shortcutStep.reduceMotion
            NumberAnimation { duration: 180 }
        }
        Behavior on y {
            enabled: !shortcutStep.reduceMotion
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 12
            spacing: 8

            Shared.IconView {
                name: "search"
                color: Qt.rgba(1, 1, 1, 0.55)
                size: 14
                strokeWidth: 1.8
            }
            Text {
                Layout.fillWidth: true
                text: "TinySpot"
                textFormat: Text.PlainText
                color: Qt.rgba(1, 1, 1, 0.78)
                font.family: theme.uiFontFamily
                font.pixelSize: 13
            }
            Shared.IconView {
                name: "check"
                color: "#a99eff"
                size: 14
                strokeWidth: 2.0
            }
        }
    }

    Rectangle {
        id: loginCard
        objectName: "onboardingLaunchAtLogin"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 278
        width: 420
        height: 50
        radius: 14
        color: loginHover.hovered ? Qt.rgba(1, 1, 1, 0.07) : Qt.rgba(1, 1, 1, 0.045)
        border.width: 1
        border.color: loginCard.activeFocus
                      ? Qt.rgba(0.65, 0.60, 1.0, 0.70)
                      : Qt.rgba(1, 1, 1, 0.10)
        activeFocusOnTab: true
        opacity: backend.desktopIntegration.autostartAvailable ? 1.0 : 0.7

        Accessible.role: Accessible.CheckBox
        Accessible.name: "Launch at login"
        Accessible.description: "Start TinySpot in the background when you sign in"
        Accessible.checkable: true
        Accessible.checked: backend.desktopIntegration.launchAtLogin
        Accessible.focusable: true
        Accessible.onPressAction: shortcutStep.toggleLaunchAtLogin()

        Keys.onSpacePressed: function(event) {
            if (!event.isAutoRepeat)
                shortcutStep.toggleLaunchAtLogin()
            event.accepted = true
        }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat)
                shortcutStep.toggleLaunchAtLogin()
            event.accepted = true
        }
        Keys.onEnterPressed: function(event) {
            if (!event.isAutoRepeat)
                shortcutStep.toggleLaunchAtLogin()
            event.accepted = true
        }

        HoverHandler {
            id: loginHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: shortcutStep.toggleLaunchAtLogin()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 16
            anchors.rightMargin: 16
            spacing: 12

            Shared.IconView {
                name: "clock"
                color: Qt.rgba(1, 1, 1, 0.62)
                size: 16
                strokeWidth: 1.8
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 0

                Text {
                    Layout.fillWidth: true
                    text: "Launch at login"
                    textFormat: Text.PlainText
                    color: "#f5f4fb"
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: "Start TinySpot in the background when you sign in"
                    textFormat: Text.PlainText
                    color: Qt.rgba(1, 1, 1, 0.44)
                    font.family: theme.uiFontFamily
                    font.pixelSize: 11
                    elide: Text.ElideRight
                }
            }

            Rectangle {
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: 32
                implicitHeight: 18
                radius: 9
                color: backend.desktopIntegration.launchAtLogin
                       ? "#6f61e8"
                       : Qt.rgba(1, 1, 1, 0.14)
                border.width: 1
                border.color: backend.desktopIntegration.launchAtLogin
                              ? "#8b7eff"
                              : Qt.rgba(1, 1, 1, 0.18)

                Rectangle {
                    width: 14
                    height: 14
                    radius: 7
                    y: 2
                    x: backend.desktopIntegration.launchAtLogin ? parent.width - width - 2 : 2
                    color: backend.desktopIntegration.launchAtLogin
                           ? "#ffffff"
                           : Qt.rgba(1, 1, 1, 0.66)
                }
            }
        }
    }

    Text {
        id: availabilityNote
        x: 60
        y: 342
        width: parent.width - 120
        horizontalAlignment: Text.AlignHCenter
        text: shortcutStep.loginError.length > 0
              ? shortcutStep.loginError
              : (!shortcutStep.available
                 ? "Shortcut recording needs Omarchy's Lua Hyprland config. Launch at login uses XDG autostart."
                 : "")
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.42)
        font.family: theme.uiFontFamily
        font.pixelSize: 11
        wrapMode: Text.Wrap
        elide: Text.ElideRight
    }
}

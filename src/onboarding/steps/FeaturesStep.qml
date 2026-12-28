import QtQuick
import QtQuick.Layouts
import "../.." as Shared

// Step 2 — Make It Yours: opt-in feature preferences during onboarding.
// Every toggle is optional and mirrors the matching Settings controls.
Item {
    id: features
    objectName: "onboardingFeaturesStep"

    property bool active: false
    property var host: null
    property bool changed: false
    property string primaryLabel: changed ? "Continue" : "Skip"

    component FeatureRow: Rectangle {
        id: row
        property string title: ""
        property string description: ""
        property string iconName: ""
        property color tintTop: "#a9a9af"
        property color tintBottom: "#77777d"
        property bool checked: false
        signal toggled(bool next)

        implicitHeight: 45
        color: rowHover.hovered ? Qt.rgba(1, 1, 1, 0.045) : "transparent"
        activeFocusOnTab: true

        function activate() {
            row.toggled(!row.checked)
        }

        Accessible.role: Accessible.CheckBox
        Accessible.name: row.title
        Accessible.description: row.description
        Accessible.checkable: true
        Accessible.checked: row.checked
        Accessible.focusable: true
        Accessible.onPressAction: row.activate()

        Keys.onSpacePressed: function(event) {
            if (!event.isAutoRepeat)
                row.activate()
            event.accepted = true
        }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat)
                row.activate()
            event.accepted = true
        }
        Keys.onEnterPressed: function(event) {
            if (!event.isAutoRepeat)
                row.activate()
            event.accepted = true
        }

        Rectangle {
            visible: row.activeFocus
            anchors.fill: parent
            anchors.margins: 2
            radius: 10
            color: "transparent"
            border.width: 1.5
            border.color: "#a99eff"
            z: 5
        }

        HoverHandler {
            id: rowHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: row.activate()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 10

            Shared.IconTile {
                Layout.preferredWidth: 24
                Layout.preferredHeight: 24
                Layout.alignment: Qt.AlignVCenter
                diameter: 24
                cornerRatio: 0.28
                iconRatio: 0.58
                strokeWidth: 1.9
                iconName: row.iconName
                tintTop: row.tintTop
                tintBottom: row.tintBottom
                borderColor: Qt.rgba(1, 1, 1, 0.14)
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 0

                Text {
                    Layout.fillWidth: true
                    text: row.title
                    textFormat: Text.PlainText
                    color: "#f5f4fb"
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }
                Text {
                    Layout.fillWidth: true
                    text: row.description
                    textFormat: Text.PlainText
                    color: Qt.rgba(1, 1, 1, 0.46)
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
                color: row.checked ? "#6f61e8" : Qt.rgba(1, 1, 1, 0.14)
                border.width: 1
                border.color: row.checked ? "#8b7eff" : Qt.rgba(1, 1, 1, 0.18)

                Rectangle {
                    width: 14
                    height: 14
                    radius: 7
                    y: 2
                    x: row.checked ? parent.width - width - 2 : 2
                    color: row.checked ? "#ffffff" : Qt.rgba(1, 1, 1, 0.66)
                }
            }
        }
    }

    Text {
        id: featuresTitle
        objectName: "onboardingFeaturesTitle"
        x: 40
        y: 20
        width: parent.width - 80
        horizontalAlignment: Text.AlignHCenter
        text: "Make It Yours"
        textFormat: Text.PlainText
        color: "#f7f6fb"
        font.family: theme.uiFontFamily
        font.pixelSize: 25
        font.weight: Font.DemiBold
    }

    Text {
        x: 60
        y: 60
        width: parent.width - 120
        horizontalAlignment: Text.AlignHCenter
        text: "Choose what TinySpot can search. You can change these later in Settings."
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.58)
        font.family: theme.uiFontFamily
        font.pixelSize: 13
        wrapMode: Text.NoWrap
        elide: Text.ElideRight
    }

    Rectangle {
        id: featuresCard
        x: 90
        y: 98
        width: 500
        height: 231
        radius: 16
        color: Qt.rgba(1, 1, 1, 0.045)
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.10)
        clip: true

        Column {
            anchors.fill: parent
            anchors.topMargin: 1
            anchors.bottomMargin: 1
            spacing: 0

            FeatureRow {
                id: appsRow
                objectName: "onboardingFeatureApps"
                width: parent.width
                height: 45
                title: "Applications & Windows"
                description: "Launch apps and switch to open windows"
                iconName: "apps"
                tintTop: "#5cdd70"
                tintBottom: "#2c9f4a"
                checked: backend.showApps && backend.showWindows
                onToggled: function(next) {
                    backend.showApps = next
                    backend.showWindows = next
                    features.changed = true
                }
            }
            Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }
            FeatureRow {
                id: filesRow
                objectName: "onboardingFeatureFiles"
                width: parent.width
                height: 45
                title: "Files"
                description: "Search filenames from Documents, Downloads and projects"
                iconName: "file"
                tintTop: "#b9b6c6"
                tintBottom: "#77748a"
                checked: backend.fileSearchEnabled
                onToggled: function(next) {
                    backend.fileSearchEnabled = next
                    features.changed = true
                }
            }
            Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }
            FeatureRow {
                id: bookmarksRow
                objectName: "onboardingFeatureBookmarks"
                width: parent.width
                height: 45
                title: "Browser Bookmarks"
                description: "Search bookmarks already imported from your browsers"
                iconName: "bookmark"
                tintTop: "#ff9a5b"
                tintBottom: "#ff5c35"
                checked: backend.bookmarksEnabled
                onToggled: function(next) {
                    backend.bookmarksEnabled = next
                    features.changed = true
                }
            }
            Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }
            FeatureRow {
                id: clipboardRow
                objectName: "onboardingFeatureClipboard"
                width: parent.width
                height: 45
                title: "Clipboard History"
                description: "Search recent clipboard entries on demand \u2014 opt-in"
                iconName: "clipboard"
                tintTop: "#56d6c4"
                tintBottom: "#1f8f82"
                checked: backend.clipboardEnabled
                onToggled: function(next) {
                    backend.clipboardEnabled = next
                    features.changed = true
                }
            }
            Rectangle { width: parent.width; height: 1; color: Qt.rgba(1, 1, 1, 0.07) }
            FeatureRow {
                id: googleRow
                objectName: "onboardingFeatureGoogle"
                width: parent.width
                height: 45
                title: "Google Search"
                description: "Search the web with gg \u2014 sends queries to Google, opt-in"
                iconName: "globe"
                tintTop: "#c96bf7"
                tintBottom: "#a235db"
                checked: backend.googleSearchEnabled
                onToggled: function(next) {
                    backend.googleSearchEnabled = next
                    features.changed = true
                }
            }
        }
    }

    Text {
        x: 40
        y: 346
        width: parent.width - 80
        horizontalAlignment: Text.AlignHCenter
        text: "Optional \u2014 you can always do this later in Settings."
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.38)
        font.family: theme.uiFontFamily
        font.pixelSize: 12
    }
}

import QtQuick
import "../.." as Shared

// Step 1 — Welcome: logo scale/glow entrance, title/tagline reveal and a
// staggered 2-row feature grid. Hover lifts a tile and adds an accent rim.
Item {
    id: welcome
    objectName: "onboardingWelcomeStep"

    property bool active: false
    property var host: null
    property string primaryLabel: "Next"

    readonly property bool reduceMotion: backend.reducedMotion
    property bool animReady: false

    property real logoScale: 0.8
    property real logoOpacity: 0.0
    property real glowOpacity: 0.0
    property real titleOpacity: 0.0
    property real titleY: 10
    property real taglineOpacity: 0.0
    property real taglineY: 8
    property int revealedTiles: 0

    readonly property var features: [
        { icon: "apps", title: "Apps", tintTop: "#5cdd70", tintBottom: "#2c9f4a" },
        { icon: "window", title: "Windows", tintTop: "#4aa3ff", tintBottom: "#0b6bf5" },
        { icon: "file", title: "Files", tintTop: "#b9b6c6", tintBottom: "#77748a" },
        { icon: "calculator", title: "Calculator", tintTop: "#ffad42", tintBottom: "#ff8600" },
        { icon: "bookmark", title: "Bookmarks", tintTop: "#ff9a5b", tintBottom: "#ff5c35" },
        { icon: "face", title: "Emoji", tintTop: "#f7c948", tintBottom: "#d9a400" },
        { icon: "clipboard", title: "Clipboard", tintTop: "#56d6c4", tintBottom: "#1f8f82" },
        { icon: "globe", title: "Web", tintTop: "#c96bf7", tintBottom: "#a235db" }
    ]

    function stopIntro() {
        logoDelay.stop()
        titleDelay.stop()
        taglineDelay.stop()
        tileDelay.stop()
        tileTick.stop()
    }

    function startIntro() {
        stopIntro()
        animReady = false
        logoScale = 0.8
        logoOpacity = 0.0
        glowOpacity = 0.0
        titleOpacity = 0.0
        titleY = 10
        taglineOpacity = 0.0
        taglineY = 8
        revealedTiles = 0

        if (reduceMotion) {
            logoScale = 1.0
            logoOpacity = 1.0
            glowOpacity = 1.0
            titleOpacity = 1.0
            titleY = 0
            taglineOpacity = 1.0
            taglineY = 0
            revealedTiles = features.length
            return
        }

        animReady = true
        logoDelay.start()
        titleDelay.start()
        taglineDelay.start()
        tileDelay.start()
    }

    onActiveChanged: {
        if (active)
            startIntro()
        else
            stopIntro()
    }

    Component.onCompleted: {
        if (active)
            startIntro()
    }

    Timer {
        id: logoDelay
        interval: 30
        onTriggered: {
            welcome.logoScale = 1.0
            welcome.logoOpacity = 1.0
            welcome.glowOpacity = 1.0
        }
    }

    Timer {
        id: titleDelay
        interval: 240
        onTriggered: {
            welcome.titleOpacity = 1.0
            welcome.titleY = 0
        }
    }

    Timer {
        id: taglineDelay
        interval: 330
        onTriggered: {
            welcome.taglineOpacity = 1.0
            welcome.taglineY = 0
        }
    }

    Timer {
        id: tileDelay
        interval: 470
        onTriggered: tileTick.start()
    }

    Timer {
        id: tileTick
        interval: 55
        repeat: true
        onTriggered: {
            if (welcome.revealedTiles < welcome.features.length) {
                welcome.revealedTiles += 1
            } else {
                tileTick.stop()
            }
        }
    }

    Behavior on logoScale {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 620; easing.type: Easing.OutCubic }
    }
    Behavior on logoOpacity {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 380; easing.type: Easing.OutCubic }
    }
    Behavior on glowOpacity {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 640; easing.type: Easing.OutCubic }
    }
    Behavior on titleOpacity {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
    }
    Behavior on titleY {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
    }
    Behavior on taglineOpacity {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
    }
    Behavior on taglineY {
        enabled: !welcome.reduceMotion
        NumberAnimation { duration: 280; easing.type: Easing.OutCubic }
    }

    // Soft entrance glow (two concentric translucent discs, no real-time blur).
    Rectangle {
        anchors.centerIn: logo
        width: 124
        height: 124
        radius: 62
        color: Qt.rgba(0.39, 0.33, 0.85, 0.10)
        opacity: welcome.glowOpacity
    }
    Rectangle {
        anchors.centerIn: logo
        width: 94
        height: 94
        radius: 47
        color: Qt.rgba(0.39, 0.33, 0.85, 0.18)
        opacity: welcome.glowOpacity
    }

    Shared.IconTile {
        id: logo
        anchors.horizontalCenter: parent.horizontalCenter
        y: 42
        width: 70
        height: 70
        diameter: 70
        cornerRatio: 0.30
        iconRatio: 0.52
        strokeWidth: 2.0
        iconName: "spark"
        tintTop: "#9388ff"
        tintBottom: "#5748d6"
        borderColor: Qt.rgba(1, 1, 1, 0.24)
        opacity: welcome.logoOpacity
        scale: welcome.logoScale
        transformOrigin: Item.Center
    }

    Text {
        id: welcomeTitle
        objectName: "onboardingWelcomeTitle"
        x: 40
        y: 136 + welcome.titleY
        width: parent.width - 80
        horizontalAlignment: Text.AlignHCenter
        text: "Welcome to TinySpot"
        textFormat: Text.PlainText
        color: "#f7f6fb"
        font.family: theme.uiFontFamily
        font.pixelSize: 27
        font.weight: Font.DemiBold
        opacity: welcome.titleOpacity
    }

    Text {
        id: welcomeTagline
        x: 40
        y: 180 + welcome.taglineY
        width: parent.width - 80
        horizontalAlignment: Text.AlignHCenter
        text: "Everything you need, a shortcut away."
        textFormat: Text.PlainText
        color: Qt.rgba(1, 1, 1, 0.60)
        font.family: theme.uiFontFamily
        font.pixelSize: 14
        opacity: welcome.taglineOpacity
    }

    Grid {
        id: featureGrid
        anchors.horizontalCenter: parent.horizontalCenter
        y: 224
        columns: 4
        columnSpacing: 10
        rowSpacing: 12

        Repeater {
            model: welcome.features

            delegate: Rectangle {
                id: featureTile
                required property int index
                required property var modelData
                readonly property bool hovered: tileHover.hovered

                width: 118
                height: 60
                radius: 14
                color: hovered ? Qt.rgba(1, 1, 1, 0.085) : Qt.rgba(1, 1, 1, 0.05)
                border.width: 1
                border.color: hovered
                              ? Qt.rgba(0.55, 0.49, 1.0, 0.62)
                              : Qt.rgba(1, 1, 1, 0.10)
                opacity: index < welcome.revealedTiles ? 1.0 : 0.0
                scale: hovered ? 1.035 : 1.0

                transform: Translate {
                    y: featureTile.index < welcome.revealedTiles ? 0 : 8
                    Behavior on y {
                        enabled: welcome.animReady && !welcome.reduceMotion
                        NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                    }
                }

                Behavior on opacity {
                    enabled: welcome.animReady && !welcome.reduceMotion
                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                }
                Behavior on scale {
                    enabled: !welcome.reduceMotion
                    NumberAnimation { duration: 120; easing.type: Easing.OutCubic }
                }

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -2
                    radius: 16
                    color: "transparent"
                    border.width: 1
                    border.color: Qt.rgba(0.55, 0.49, 1.0, 0.30)
                    opacity: featureTile.hovered ? 1.0 : 0.0
                    Behavior on opacity {
                        enabled: !welcome.reduceMotion
                        NumberAnimation { duration: 140 }
                    }
                }

                HoverHandler {
                    id: tileHover
                    cursorShape: Qt.PointingHandCursor
                }

                Accessible.role: Accessible.StaticText
                Accessible.name: featureTile.modelData.title
                Accessible.description: "TinySpot feature"

                Row {
                    anchors.centerIn: parent
                    spacing: 8

                    Shared.IconTile {
                        anchors.verticalCenter: parent.verticalCenter
                        diameter: 28
                        cornerRatio: 0.28
                        iconRatio: 0.58
                        strokeWidth: 1.9
                        iconName: featureTile.modelData.icon
                        tintTop: featureTile.modelData.tintTop
                        tintBottom: featureTile.modelData.tintBottom
                        borderColor: Qt.rgba(1, 1, 1, 0.14)
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: featureTile.modelData.title
                        textFormat: Text.PlainText
                        color: featureTile.hovered ? "#ffffff" : Qt.rgba(1, 1, 1, 0.84)
                        font.family: theme.uiFontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }
            }
        }
    }
}

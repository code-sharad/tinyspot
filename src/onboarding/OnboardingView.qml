// qmllint disable missing-property
// Steps are loaded dynamically through a registry and share a small property/method
// interface (primaryLabel, cancelRecording, host/active); qmllint cannot see it.
import QtQuick
import QtQuick.Shapes
import ".." as Shared
import "../icons.js" as Icons

// Modal Welcome Guide container. Owns navigation, horizontal slide/fade step
// transitions, keyboard handling (Enter advances, Escape unwinds recording
// before dismissing) and dismissal. Step components stay independent in
// steps/*.qml and are registered in the `steps` table below.
FocusScope {
    id: onboarding
    objectName: "onboardingView"
    focus: true

    readonly property bool reduceMotion: backend.reducedMotion
    readonly property int stepCount: steps.length
    readonly property int transitionDuration: reduceMotion ? 0 : 240
    property int currentStep: 0
    property int direction: 1
    property string primaryLabel: "Next"
    property Item currentStepItem: null

    readonly property var steps: [
        { id: "welcome", source: "qrc:/onboarding/steps/WelcomeStep.qml" },
        { id: "features", source: "qrc:/onboarding/steps/FeaturesStep.qml" },
        { id: "shortcut", source: "qrc:/onboarding/steps/ShortcutStep.qml" }
    ]

    function syncPrimaryLabel() {
        const item = onboarding.currentStepItem
        const label = item && item.primaryLabel !== undefined ? String(item.primaryLabel) : ""
        onboarding.primaryLabel = label.length > 0 ? label : "Next"
    }

    function updateCurrentItem() {
        const loader = stepRepeater.itemAt(onboarding.currentStep)
        const item = loader ? loader.item : null
        if (onboarding.currentStepItem !== item)
            onboarding.currentStepItem = item
        onboarding.syncPrimaryLabel()
    }

    function primaryAction() {
        if (!backend.onboardingOpen)
            return
        if (onboarding.currentStep < onboarding.stepCount - 1) {
            onboarding.direction = 1
            onboarding.currentStep += 1
        } else {
            backend.finishOnboarding()
        }
    }

    function goBack() {
        if (onboarding.currentStep <= 0)
            return
        if (onboarding.currentStepItem && onboarding.currentStepItem.cancelRecording)
            onboarding.currentStepItem.cancelRecording()
        onboarding.direction = -1
        onboarding.currentStep -= 1
    }

    function goToStep(index) {
        if (index < 0 || index >= onboarding.stepCount || index === onboarding.currentStep)
            return
        if (onboarding.currentStepItem && onboarding.currentStepItem.cancelRecording)
            onboarding.currentStepItem.cancelRecording()
        onboarding.direction = index > onboarding.currentStep ? 1 : -1
        onboarding.currentStep = index
    }

    function handleEscape() {
        if (onboarding.currentStepItem && onboarding.currentStepItem.cancelRecording) {
            if (onboarding.currentStepItem.cancelRecording())
                return
        }
        backend.dismissOnboarding()
    }

    onCurrentStepChanged: {
        onboarding.updateCurrentItem()
        Qt.callLater(function() { onboarding.forceActiveFocus() })
    }

    Keys.onReturnPressed: function(event) {
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        onboarding.primaryAction()
        event.accepted = true
    }
    Keys.onEnterPressed: function(event) {
        if (event.isAutoRepeat) {
            event.accepted = true
            return
        }
        onboarding.primaryAction()
        event.accepted = true
    }
    Keys.onEscapePressed: function(event) {
        onboarding.handleEscape()
        event.accepted = true
    }

    Component.onCompleted: {
        backend.desktopIntegration.refresh()
        onboarding.updateCurrentItem()
        onboarding.forceActiveFocus()
    }

    // ── Dark charcoal surface with subtle vertical and radial indigo glow ──
    Shape {
        id: backgroundShape
        anchors.fill: parent
        ShapePath {
            strokeWidth: 1
            strokeColor: Qt.rgba(1, 1, 1, 0.10)
            fillGradient: LinearGradient {
                x1: 0
                y1: 0
                x2: 0
                y2: onboarding.height
                GradientStop { position: 0.0; color: "#1d1b26" }
                GradientStop { position: 0.55; color: "#14131a" }
                GradientStop { position: 1.0; color: "#0d0d12" }
            }
            PathSvg {
                path: Icons.smoothRectPath(onboarding.width, onboarding.height, 26)
            }
        }
    }

    Shape {
        id: glowShape
        anchors.fill: parent
        ShapePath {
            strokeWidth: 0
            fillGradient: RadialGradient {
                centerX: 340
                centerY: 70
                centerRadius: 330
                focalX: 340
                focalY: 70
                focalRadius: 0
                GradientStop { position: 0.0; color: "#3d6355d8" }
                GradientStop { position: 0.52; color: "#146355d8" }
                GradientStop { position: 1.0; color: "#006355d8" }
            }
            PathAngleArc {
                centerX: 340
                centerY: 70
                radiusX: 330
                radiusY: 190
                startAngle: 0
                sweepAngle: 360
            }
        }
    }

    // ── Close button ──────────────────────────────────────────────────────
    Rectangle {
        id: closeButton
        objectName: "onboardingCloseButton"
        anchors.right: parent.right
        anchors.rightMargin: 18
        anchors.top: parent.top
        anchors.topMargin: 18
        width: 30
        height: 30
        radius: 15
        color: closeHover.hovered ? Qt.rgba(1, 1, 1, 0.10) : "transparent"
        border.width: 1
        border.color: closeButton.activeFocus
                      ? Qt.rgba(0.65, 0.60, 1.0, 0.75)
                      : "transparent"
        activeFocusOnTab: true
        z: 20

        Accessible.role: Accessible.Button
        Accessible.name: "Close welcome guide"
        Accessible.focusable: true
        Accessible.onPressAction: backend.dismissOnboarding()

        Keys.onSpacePressed: function(event) {
            if (!event.isAutoRepeat)
                backend.dismissOnboarding()
            event.accepted = true
        }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat)
                backend.dismissOnboarding()
            event.accepted = true
        }
        Keys.onEnterPressed: function(event) {
            if (!event.isAutoRepeat)
                backend.dismissOnboarding()
            event.accepted = true
        }

        HoverHandler {
            id: closeHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: backend.dismissOnboarding()
        }

        Shared.IconView {
            anchors.centerIn: parent
            name: "close"
            color: closeHover.hovered ? "#ffffff" : Qt.rgba(1, 1, 1, 0.55)
            size: 13
            strokeWidth: 1.8
        }
    }

    // ── Step viewport (horizontal slide + fade) ───────────────────────────
    Item {
        id: contentArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: footer.top
        clip: true

        Row {
            id: stepRow
            x: -onboarding.currentStep * onboarding.width
            y: 0
            width: onboarding.width * onboarding.stepCount
            height: contentArea.height
            spacing: 0

            Behavior on x {
                enabled: !onboarding.reduceMotion
                NumberAnimation { duration: onboarding.transitionDuration; easing.type: Easing.OutCubic }
            }

            Repeater {
                id: stepRepeater
                model: onboarding.steps

                delegate: Loader {
                    id: stepLoader
                    required property int index
                    required property var modelData
                    width: onboarding.width
                    height: stepRow.height
                    source: modelData.source
                    enabled: onboarding.currentStep === index
                    opacity: onboarding.currentStep === index ? 1.0 : 0.0

                    Behavior on opacity {
                        enabled: !onboarding.reduceMotion
                        NumberAnimation { duration: onboarding.reduceMotion ? 0 : 220; easing.type: Easing.OutCubic }
                    }

                    onLoaded: {
                        item.host = onboarding
                        item.active = Qt.binding(function() { return onboarding.currentStep === index })
                        if (item.primaryLabelChanged)
                            item.primaryLabelChanged.connect(function() { onboarding.syncPrimaryLabel() })
                        if (onboarding.currentStep === index)
                            onboarding.updateCurrentItem()
                    }
                }
            }
        }
    }

    // ── Footer navigation bar ─────────────────────────────────────────────
    OnboardingFooter {
        id: footer
        objectName: "onboardingFooter"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 64
        stepIndex: onboarding.currentStep
        stepCount: onboarding.stepCount
        primaryLabel: onboarding.primaryLabel
        backVisible: onboarding.currentStep > 0
        onBackRequested: onboarding.goBack()
        onPrimaryRequested: onboarding.primaryAction()
        z: 10
    }
}

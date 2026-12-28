import QtQuick
import QtQuick.Layouts

Window {
    id: root
    width: 680
    height: 492
    visible: false
    color: "transparent"
    title: "Omarchy Launcher"
    flags: Qt.FramelessWindowHint | Qt.Window

    function focusSearch() {
        searchInput.forceActiveFocus()
        searchInput.cursorPosition = searchInput.text.length
    }

    function badgeColor(kind) {
        if (kind === "WORKTREE") return "#89b4fa"
        if (kind === "WINDOW") return "#94e2d5"
        if (kind === "TERMINAL") return "#cba6f7"
        if (kind === "OMARCHY") return "#fab387"
        if (kind === "FILE") return "#f5c2e7"
        return theme.muted
    }

    function tint(hex, alpha) {
        return Qt.rgba(Qt.color(hex).r, Qt.color(hex).g, Qt.color(hex).b, alpha)
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: {
            backend.markKeyEventStart()
            backend.toggleActions()
            root.focusSearch()
        }
    }

    Shortcut {
        sequence: "Escape"
        onActivated: backend.pressEscape()
    }

    Shortcut {
        sequence: "Ctrl+U"
        onActivated: {
            backend.markKeyEventStart()
            backend.clearActiveQuery()
            root.focusSearch()
        }
    }

    Rectangle {
        id: card
        anchors.fill: parent
        color: theme.background
        border.color: theme.border
        border.width: 1
        radius: Math.max(0, Math.min(14, theme.radius > 0 ? theme.radius : 12))
        clip: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 14
            spacing: 10

            // Search bar
            Rectangle {
                id: searchBox
                Layout.fillWidth: true
                Layout.preferredHeight: 46
                color: theme.surface
                border.color: backend.actionsOpen ? theme.accent : theme.border
                border.width: 1
                radius: Math.max(0, Math.min(10, card.radius > 0 ? card.radius - 2 : 8))

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 12
                    spacing: 10

                    Text {
                        text: backend.actionsOpen ? "›" : "⌕"
                        color: theme.accent
                        font.pixelSize: 18
                        font.bold: true
                        Layout.alignment: Qt.AlignVCenter
                    }

                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            visible: searchInput.text.length === 0
                            text: backend.actionsOpen
                                  ? "Filter actions..."
                                  : "Search apps, windows, worktrees, commands..."
                            color: theme.muted
                            font.pixelSize: 15
                            elide: Text.ElideRight
                        }

                        TextInput {
                            id: searchInput
                            objectName: "searchInput"
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            color: theme.foreground
                            selectionColor: tint(theme.accent, 0.35)
                            selectedTextColor: theme.foreground
                            font.pixelSize: 15
                            clip: true
                            focus: true
                            text: backend.actionsOpen ? backend.actionQuery : backend.query

                            onTextEdited: {
                                backend.markKeyEventStart()
                                if (backend.actionsOpen)
                                    backend.actionQuery = text
                                else
                                    backend.query = text
                            }

                            Keys.onUpPressed: {
                                backend.markKeyEventStart()
                                backend.moveSelection(-1)
                            }
                            Keys.onDownPressed: {
                                backend.markKeyEventStart()
                                backend.moveSelection(1)
                            }
                            Keys.onTabPressed: {
                                backend.markKeyEventStart()
                                backend.moveSelection(1)
                            }
                            Keys.onReturnPressed: backend.activate()
                            Keys.onEnterPressed: backend.activate()
                            Keys.onPressed: function(event) {
                                if (event.key === Qt.Key_Backspace && (event.modifiers & Qt.ControlModifier)) {
                                    backend.markKeyEventStart()
                                    backend.backspaceWord()
                                    event.accepted = true
                                } else if (event.key === Qt.Key_V && (event.modifiers & Qt.ControlModifier)) {
                                    backend.markKeyEventStart()
                                    backend.pasteClipboard()
                                    event.accepted = true
                                } else if (event.key === Qt.Key_N && (event.modifiers & Qt.ControlModifier)) {
                                    backend.markKeyEventStart()
                                    backend.moveSelection(1)
                                    event.accepted = true
                                } else if (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier)) {
                                    backend.markKeyEventStart()
                                    backend.moveSelection(-1)
                                    event.accepted = true
                                } else if ((event.modifiers & Qt.AltModifier) && !(event.modifiers & (Qt.ControlModifier | Qt.MetaModifier)) && backend.actionsOpen && event.key >= Qt.Key_A && event.key <= Qt.Key_Z) {
                                    const letter = String.fromCharCode(event.key)
                                    if (backend.triggerActionShortcut(letter))
                                        event.accepted = true
                                }
                            }
                        }
                    }

                    Rectangle {
                        color: theme.selection
                        radius: Math.max(0, Math.min(5, card.radius > 0 ? 5 : 0))
                        implicitWidth: countLabel.implicitWidth + 14
                        implicitHeight: countLabel.implicitHeight + 6

                        Text {
                            id: countLabel
                            anchors.centerIn: parent
                            text: backend.actionsOpen
                                  ? "ACTIONS"
                                  : String(backend.resultCount)
                            color: theme.muted
                            font.family: "monospace"
                            font.pixelSize: 11
                        }
                    }
                }
            }

            // Results or Contextual Actions
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 4
                    visible: !backend.actionsOpen

                    ListView {
                        id: resultList
                        objectName: "resultList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: backend.results
                        currentIndex: backend.selectedIndex
                        boundsBehavior: Flickable.StopAtBounds

                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            readonly property bool isSelected: index === backend.selectedIndex

                            width: resultList.width
                            height: 46
                            radius: Math.max(0, Math.min(8, card.radius > 0 ? 8 : 0))
                            color: isSelected
                                   ? theme.selection
                                   : (rowHover.hovered ? tint(theme.selection, 0.5) : "transparent")
                            border.width: isSelected ? 1 : 0
                            border.color: tint(theme.accent, 0.45)

                            HoverHandler { id: rowHover }
                            TapHandler {
                                onTapped: backend.activateIndex(index)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 12
                                spacing: 11

                                Rectangle {
                                    Layout.preferredWidth: 44
                                    Layout.preferredHeight: 24
                                    radius: Math.max(0, Math.min(5, card.radius > 0 ? 5 : 0))
                                    color: tint(root.badgeColor(modelData.kind), 0.16)

                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.badge
                                        color: root.badgeColor(modelData.kind)
                                        font.pixelSize: 10
                                        font.weight: Font.DemiBold
                                    }
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.title
                                        color: theme.foreground
                                        font.pixelSize: 14
                                        font.weight: isSelected ? Font.DemiBold : Font.Medium
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.subtitle
                                        color: isSelected ? tint(theme.foreground, 0.72) : theme.muted
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    visible: modelData.verb.length > 0
                                    radius: Math.max(0, Math.min(5, card.radius > 0 ? 5 : 0))
                                    color: isSelected ? tint(theme.accent, 0.18) : "transparent"
                                    implicitWidth: verbText.implicitWidth + 14
                                    implicitHeight: verbText.implicitHeight + 6

                                    Text {
                                        id: verbText
                                        anchors.centerIn: parent
                                        text: modelData.verb
                                        color: isSelected ? theme.accent : theme.muted
                                        font.pixelSize: 11
                                        font.weight: Font.Medium
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: backend.resultCount === 0
                        text: "No matching entries for \"" + backend.query + "\""
                        color: theme.muted
                        font.pixelSize: 14
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6
                    visible: backend.actionsOpen

                    Text {
                        Layout.fillWidth: true
                        Layout.leftMargin: 8
                        text: "ACTIONS FOR  " + backend.selectedEntryTitle
                        color: theme.accent
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    ListView {
                        id: actionList
                        objectName: "actionList"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: 3
                        model: backend.currentActions
                        currentIndex: backend.actionSelectedIndex
                        boundsBehavior: Flickable.StopAtBounds

                        delegate: Rectangle {
                            required property int index
                            required property var modelData
                            readonly property bool isSelected: index === backend.actionSelectedIndex

                            width: actionList.width
                            height: 44
                            radius: Math.max(0, Math.min(8, card.radius > 0 ? 8 : 0))
                            color: isSelected
                                   ? theme.selection
                                   : (actHover.hovered ? tint(theme.selection, 0.5) : "transparent")
                            border.width: isSelected ? 1 : 0
                            border.color: tint(theme.accent, 0.65)

                            HoverHandler { id: actHover }
                            TapHandler {
                                onTapped: backend.activateIndex(index)
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 12
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 1

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.title
                                        color: theme.foreground
                                        font.pixelSize: 13
                                        font.weight: isSelected ? Font.DemiBold : Font.Medium
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData.detail
                                        color: theme.muted
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                Rectangle {
                                    color: tint(theme.accent, 0.16)
                                    radius: Math.max(0, Math.min(4, card.radius > 0 ? 4 : 0))
                                    implicitWidth: scLabel.implicitWidth + 12
                                    implicitHeight: scLabel.implicitHeight + 4

                                    Text {
                                        id: scLabel
                                        anchors.centerIn: parent
                                        text: modelData.shortcut
                                        color: theme.accent
                                        font.family: "monospace"
                                        font.pixelSize: 11
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: backend.actionCount === 0
                        text: "No matching actions"
                        color: theme.muted
                        font.pixelSize: 13
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                }
            }

            // Divider
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.border
            }

            // Footer hints
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 24
                spacing: 12

                RowLayout {
                    spacing: 10

                    RowLayout {
                        spacing: 5
                        Rectangle {
                            color: theme.surface
                            border.color: theme.border
                            border.width: 1
                            radius: Math.max(0, Math.min(4, card.radius > 0 ? 4 : 0))
                            implicitWidth: kNav.implicitWidth + 10
                            implicitHeight: kNav.implicitHeight + 4
                            Text { id: kNav; anchors.centerIn: parent; text: "↑↓"; color: theme.foreground; font.family: "monospace"; font.pixelSize: 11 }
                        }
                        Text { text: "Select"; color: theme.muted; font.pixelSize: 11 }
                    }

                    RowLayout {
                        spacing: 5
                        Rectangle {
                            color: theme.surface
                            border.color: theme.border
                            border.width: 1
                            radius: Math.max(0, Math.min(4, card.radius > 0 ? 4 : 0))
                            implicitWidth: kEnt.implicitWidth + 10
                            implicitHeight: kEnt.implicitHeight + 4
                            Text { id: kEnt; anchors.centerIn: parent; text: "Enter"; color: theme.foreground; font.family: "monospace"; font.pixelSize: 11 }
                        }
                        Text { text: backend.actionsOpen ? "Run" : "Open"; color: theme.muted; font.pixelSize: 11 }
                    }

                    RowLayout {
                        spacing: 5
                        visible: !backend.actionsOpen
                        Rectangle {
                            color: theme.surface
                            border.color: theme.border
                            border.width: 1
                            radius: Math.max(0, Math.min(4, card.radius > 0 ? 4 : 0))
                            implicitWidth: kAct.implicitWidth + 10
                            implicitHeight: kAct.implicitHeight + 4
                            Text { id: kAct; anchors.centerIn: parent; text: "Ctrl+K"; color: theme.foreground; font.family: "monospace"; font.pixelSize: 11 }
                        }
                        Text { text: "Actions"; color: theme.muted; font.pixelSize: 11 }
                    }

                    RowLayout {
                        spacing: 5
                        Rectangle {
                            color: theme.surface
                            border.color: theme.border
                            border.width: 1
                            radius: Math.max(0, Math.min(4, card.radius > 0 ? 4 : 0))
                            implicitWidth: kEsc.implicitWidth + 10
                            implicitHeight: kEsc.implicitHeight + 4
                            Text { id: kEsc; anchors.centerIn: parent; text: "Esc"; color: theme.foreground; font.family: "monospace"; font.pixelSize: 11 }
                        }
                        Text { text: backend.actionsOpen ? "Back" : "Close"; color: theme.muted; font.pixelSize: 11 }
                    }
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: backend.lastStatus.length > 0
                          ? backend.lastStatus
                          : ("M0 · " + backend.backendName + " · " + (backend.layerShell ? "layer-shell" : "toplevel"))
                    color: theme.muted
                    font.family: "monospace"
                    font.pixelSize: 11
                    elide: Text.ElideLeft
                }
            }
        }
    }
}

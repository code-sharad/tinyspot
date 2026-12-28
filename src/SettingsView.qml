import QtQuick
import QtQuick.Layouts

Item {
    id: settingsRoot
    objectName: "settingsView"
    focus: true

    Component.onCompleted: settingsRoot.forceActiveFocus()

    property int activeTab: 0
    // Single T3 Code layout/geometry profile for every theme; only tokens change.
    readonly property bool reui: true
    readonly property bool t3: true
    readonly property int cardRadius: Math.min(16, Math.max(0, theme.radius))
    readonly property int rowRadius: t3
        ? 6
        : (reui
            ? Math.max(0, Math.min(8, cardRadius - 8))
            : Math.max(0, Math.min(8, cardRadius > 0 ? cardRadius - 4 : 0)))
    readonly property int pillRadius: t3
        ? 8
        : (reui
            ? Math.max(0, Math.min(8, cardRadius - 6))
            : Math.max(0, Math.min(6, cardRadius > 0 ? cardRadius - 6 : 0)))
    readonly property int keyRadius: t3
        ? 6
        : (reui
            ? Math.max(0, Math.min(6, cardRadius - 8))
            : Math.max(0, Math.min(6, cardRadius > 0 ? cardRadius - 6 : 0)))
    readonly property int controlRadius: t3 ? 8 : (reui ? Math.min(10, cardRadius) : rowRadius)
    readonly property int buttonRadius: t3 ? 8 : (reui ? Math.min(8, cardRadius) : pillRadius)
    readonly property int panelRadius: t3 ? 10 : (reui ? Math.min(10, cardRadius) : rowRadius)
    property string systemApplyNote: ""
    property string customPathError: ""
    property string fileRootError: ""

    function hoveredSurface(base) {
        if (!reui)
            return theme.pill
        if (t3)
            return theme.selection
        return theme.light ? Qt.darker(base, 1.05) : Qt.lighter(base, 1.18)
    }

    function sectionTitle(label) {
        if (!t3 || !label)
            return label
        const lower = String(label).toLowerCase()
        return lower.charAt(0).toUpperCase() + lower.slice(1)
    }

    // T3 Code focus indicator: ring border + 3px outer ring at 50% opacity.
    // Shown only on keyboard focus, never removed without a replacement.
    component FocusRing: Rectangle {
        id: ringRoot
        property real baseRadius: 0
        property bool shown: parent ? parent.activeFocus : false
        anchors.fill: parent
        anchors.margins: -3
        radius: ringRoot.baseRadius + 3
        color: "transparent"
        border.width: 3
        border.color: theme.ring
        opacity: 0.5
        visible: ringRoot.shown
        z: 100
    }

    // Inline toggle switch (ReUI: 32x18 track, 14px thumb, primary checked fill).
    component ToggleSwitch: Item {
        id: swRoot
        property bool checked: false
        property string accessibleName: ""
        readonly property bool focusable: false
        signal toggled(bool next)

        implicitWidth: settingsRoot.reui ? 32 : 34
        implicitHeight: settingsRoot.reui ? 18 : 20
        activeFocusOnTab: swRoot.focusable

        Accessible.role: Accessible.CheckBox
        Accessible.name: swRoot.accessibleName
        Accessible.checkable: true
        Accessible.checked: swRoot.checked
        Accessible.focusable: swRoot.focusable
        Accessible.onPressAction: swRoot.toggled(!swRoot.checked)

        Keys.onSpacePressed: swRoot.toggled(!swRoot.checked)
        Keys.onReturnPressed: swRoot.toggled(!swRoot.checked)
        Keys.onEnterPressed: swRoot.toggled(!swRoot.checked)

        Rectangle {
            id: swTrack
            anchors.fill: parent
            radius: height / 2
            color: swRoot.checked ? theme.accent : (settingsRoot.t3 ? theme.pill : theme.keycap)
            border.color: swRoot.checked ? theme.accent : (settingsRoot.t3 ? theme.pillBorder : theme.border)
            border.width: 1

            Rectangle {
                width: 14
                height: 14
                radius: 7
                y: settingsRoot.reui ? 2 : 3
                x: swRoot.checked ? swTrack.width - width - y : y
                color: swRoot.checked
                       ? theme.accentForeground
                       : (settingsRoot.t3
                           ? theme.muted
                           : (settingsRoot.reui ? (theme.light ? theme.background : theme.foreground) : theme.muted))
            }
        }

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }
        // Clicks bubble to the enclosing SettingRow / browser row, which owns the
        // single toggle handler (avoids double-toggling when the switch is clicked).
    }

    component SettingRow: Rectangle {
        id: sRow
        property string title: ""
        property string description: ""
        property bool checked: false
        property bool interactiveToggle: true
        signal toggled(bool next)

        Layout.fillWidth: true
        implicitHeight: description.length > 0
                        ? (settingsRoot.reui ? 56 : 52)
                        : (settingsRoot.reui ? 44 : 40)
        radius: settingsRoot.panelRadius
        color: rowHover.hovered ? (settingsRoot.t3 ? theme.selection : theme.selectionHover) : theme.surface
        border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
        border.width: 1
        activeFocusOnTab: sRow.interactiveToggle

        Accessible.role: Accessible.CheckBox
        Accessible.name: sRow.title
        Accessible.description: sRow.description
        Accessible.checkable: sRow.interactiveToggle
        Accessible.checked: sRow.checked
        Accessible.focusable: sRow.interactiveToggle
        Accessible.onPressAction: if (sRow.interactiveToggle) sRow.toggled(!sRow.checked)

        Keys.onSpacePressed: if (sRow.interactiveToggle) sRow.toggled(!sRow.checked)
        Keys.onReturnPressed: if (sRow.interactiveToggle) sRow.toggled(!sRow.checked)
        Keys.onEnterPressed: if (sRow.interactiveToggle) sRow.toggled(!sRow.checked)

        FocusRing { baseRadius: settingsRoot.panelRadius }

        HoverHandler {
            id: rowHover
            cursorShape: sRow.interactiveToggle ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
        TapHandler {
            enabled: sRow.interactiveToggle
            onTapped: sRow.toggled(!sRow.checked)
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: settingsRoot.reui ? 14 : 12
            anchors.rightMargin: settingsRoot.reui ? 14 : 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2

                Text {
                    Layout.fillWidth: true
                    text: sRow.title
                    textFormat: Text.PlainText
                    color: theme.foregroundBright
                    font.family: theme.uiFontFamily
                    font.pixelSize: settingsRoot.reui ? 13 : 12
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }

                Text {
                    visible: sRow.description.length > 0
                    Layout.fillWidth: true
                    text: sRow.description
                    textFormat: Text.PlainText
                    color: settingsRoot.reui ? theme.muted : theme.dim
                    font.family: theme.uiFontFamily
                    font.pixelSize: settingsRoot.reui ? 12 : 11
                    elide: Text.ElideRight
                }
            }

            ToggleSwitch {
                visible: sRow.interactiveToggle
                checked: sRow.checked
                accessibleName: sRow.title
                onToggled: function(next) { sRow.toggled(next) }
            }
        }
    }

    component SectionLabel: Text {
        property string label: ""
        text: settingsRoot.t3 ? settingsRoot.sectionTitle(label) : label
        textFormat: Text.PlainText
        color: settingsRoot.t3 ? theme.dim : (settingsRoot.reui ? theme.muted : theme.dim)
        font.family: theme.uiFontFamily
        font.pixelSize: settingsRoot.t3 ? 12 : (settingsRoot.reui ? 11 : 10)
        font.weight: Font.Medium
        font.letterSpacing: settingsRoot.t3 ? 0 : (settingsRoot.reui ? 1.2 : 0.7)
        Layout.topMargin: settingsRoot.t3 ? 8 : 6
        Layout.bottomMargin: settingsRoot.t3 ? 2 : 2
    }

    component ActionChip: Rectangle {
        id: chipRoot
        property string label: ""
        property string accessibleName: label
        property bool active: false
        signal clicked()

        implicitWidth: Math.max(32, chipTxt.implicitWidth + (settingsRoot.reui ? 20 : 16))
        implicitHeight: settingsRoot.reui ? 28 : 24
        radius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.pillRadius
        color: chipRoot.active
               ? theme.accent
               : (chipHover.hovered ? settingsRoot.hoveredSurface(settingsRoot.t3 ? theme.pill : theme.keycap)
                                    : (settingsRoot.t3 ? theme.pill : theme.keycap))
        border.color: chipRoot.active
                      ? theme.accent
                      : (settingsRoot.t3
                          ? (chipHover.hovered ? theme.border : theme.pillBorder)
                          : (chipHover.hovered ? (settingsRoot.reui ? theme.border : theme.pillBorder)
                                               : (settingsRoot.reui ? "transparent" : theme.keycapBorder)))
        border.width: 1
        activeFocusOnTab: true

        Accessible.role: Accessible.Button
        Accessible.name: chipRoot.accessibleName
        Accessible.focusable: true
        Accessible.onPressAction: chipRoot.clicked()

        Keys.onSpacePressed: chipRoot.clicked()
        Keys.onReturnPressed: chipRoot.clicked()
        Keys.onEnterPressed: chipRoot.clicked()

        FocusRing { baseRadius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.pillRadius }

        HoverHandler {
            id: chipHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: chipRoot.clicked()
        }

        Text {
            id: chipTxt
            anchors.centerIn: parent
            text: chipRoot.label
            textFormat: Text.PlainText
            color: chipRoot.active
                   ? theme.accentForeground
                   : (chipHover.hovered ? theme.foregroundBright : (settingsRoot.reui ? theme.foreground : theme.muted))
            font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
            font.pixelSize: settingsRoot.reui ? 12 : 11
            font.weight: Font.Medium
        }
    }

    component NavItem: Rectangle {
        id: navRoot
        property int tabIndex: 0
        property string iconGlyph: ""
        property string label: ""
        readonly property bool isCurrent: settingsRoot.activeTab === tabIndex

        function activate() {
            settingsRoot.activeTab = navRoot.tabIndex
            settingsRoot.systemApplyNote = ""
        }

        Layout.fillWidth: true
        implicitHeight: settingsRoot.reui ? 36 : 34
        radius: settingsRoot.rowRadius
        color: navRoot.isCurrent ? theme.selection : (navHover.hovered ? theme.selectionHover : "transparent")
        border.color: settingsRoot.reui ? "transparent" : (navRoot.isCurrent ? theme.borderSubtle : "transparent")
        border.width: navRoot.isCurrent && !settingsRoot.reui ? 1 : 0
        activeFocusOnTab: true

        Accessible.role: Accessible.PageTab
        Accessible.name: navRoot.label
        Accessible.selectable: true
        Accessible.selected: navRoot.isCurrent
        Accessible.focusable: true
        Accessible.onPressAction: navRoot.activate()

        Keys.onSpacePressed: navRoot.activate()
        Keys.onReturnPressed: navRoot.activate()
        Keys.onEnterPressed: navRoot.activate()

        FocusRing { baseRadius: settingsRoot.rowRadius }

        HoverHandler {
            id: navHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: navRoot.activate()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: settingsRoot.reui ? 12 : 10
            anchors.rightMargin: settingsRoot.reui ? 12 : 10
            spacing: 9

            Text {
                text: navRoot.iconGlyph
                textFormat: Text.PlainText
                color: navRoot.isCurrent ? theme.foregroundBright : (settingsRoot.t3 ? theme.dim : theme.muted)
                font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                font.pixelSize: settingsRoot.reui ? 15 : 14
            }

            Text {
                Layout.fillWidth: true
                text: navRoot.label
                textFormat: Text.PlainText
                color: navRoot.isCurrent ? theme.foregroundBright : (settingsRoot.t3 ? theme.muted : theme.foreground)
                font.family: theme.uiFontFamily
                font.pixelSize: settingsRoot.reui ? 13 : 12
                font.weight: navRoot.isCurrent ? Font.Medium : Font.Normal
                elide: Text.ElideRight
            }
        }
    }

    component SmallKeyCap: Rectangle {
        property string label: ""
        implicitWidth: Math.max(22, skTxt.implicitWidth + (settingsRoot.reui ? 12 : 10))
        implicitHeight: settingsRoot.reui ? 22 : 21
        radius: settingsRoot.keyRadius
        color: theme.keycap
        border.color: settingsRoot.reui && !settingsRoot.t3 ? "transparent" : theme.keycapBorder
        border.width: 1

        Text {
            id: skTxt
            anchors.centerIn: parent
            text: parent.label
            textFormat: Text.PlainText
            color: theme.muted
            font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
            font.pixelSize: settingsRoot.reui ? 11 : 10
            font.weight: Font.Medium
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ── Settings Header ──
        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: settingsRoot.reui ? 56 : 50

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: settingsRoot.t3 ? 16 : 14
                anchors.rightMargin: settingsRoot.t3 ? 16 : 14
                spacing: 10

                Rectangle {
                    Layout.preferredWidth: settingsRoot.reui ? 32 : 28
                    Layout.preferredHeight: settingsRoot.reui ? 32 : 28
                    radius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.keyRadius
                    color: backHover.hovered ? (settingsRoot.reui ? theme.pill : theme.selection) : "transparent"
                    border.color: backHover.hovered && !settingsRoot.reui ? theme.borderSubtle : "transparent"
                    border.width: 1
                    activeFocusOnTab: true

                    Accessible.role: Accessible.Button
                    Accessible.name: "Back to launcher"
                    Accessible.focusable: true
                    Accessible.onPressAction: backend.closeSettings()

                    Keys.onSpacePressed: backend.closeSettings()
                    Keys.onReturnPressed: backend.closeSettings()
                    Keys.onEnterPressed: backend.closeSettings()

                    FocusRing { baseRadius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.keyRadius }

                    HoverHandler {
                        id: backHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        onTapped: backend.closeSettings()
                    }

                    Text {
                        anchors.centerIn: parent
                        text: "\u{F004D}"
                        textFormat: Text.PlainText
                        color: backHover.hovered ? theme.foregroundBright : (settingsRoot.t3 ? theme.dim : theme.muted)
                        font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                        font.pixelSize: settingsRoot.reui ? 16 : 15
                    }
                }

                Text {
                    text: "Settings"
                    textFormat: Text.PlainText
                    color: theme.foregroundBright
                    font.family: theme.uiFontFamily
                    font.pixelSize: settingsRoot.reui ? 16 : 15
                    font.weight: settingsRoot.reui ? Font.DemiBold : Font.Medium
                }

                Item { Layout.fillWidth: true }

                Text {
                    text: backend.fileCount + " files · " + backend.bookmarkCount + " bookmarks"
                    textFormat: Text.PlainText
                    color: settingsRoot.t3 ? theme.dim : (settingsRoot.reui ? theme.muted : theme.dim)
                    font.family: settingsRoot.t3 ? theme.uiFontFamily : theme.monoFontFamily
                    font.pixelSize: settingsRoot.t3 ? 12 : 11
                }

                Rectangle {
                    Layout.preferredWidth: Math.max(36, escTxt.implicitWidth + 12)
                    Layout.preferredHeight: settingsRoot.reui ? 28 : 24
                    radius: settingsRoot.t3 ? settingsRoot.keyRadius : (settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.keyRadius)
                    color: settingsRoot.t3
                           ? (escHover.hovered ? theme.pill : "transparent")
                           : (escHover.hovered ? theme.pill : (settingsRoot.reui ? theme.background : theme.surfaceElevated))
                    border.color: settingsRoot.t3
                                  ? (escHover.hovered ? theme.pillBorder : "transparent")
                                  : (settingsRoot.reui ? theme.border : theme.pillBorder)
                    border.width: 1
                    activeFocusOnTab: true

                    Accessible.role: Accessible.Button
                    Accessible.name: "Close settings"
                    Accessible.focusable: true
                    Accessible.onPressAction: backend.closeSettings()

                    Keys.onSpacePressed: backend.closeSettings()
                    Keys.onReturnPressed: backend.closeSettings()
                    Keys.onEnterPressed: backend.closeSettings()

                    FocusRing { baseRadius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.keyRadius }

                    HoverHandler {
                        id: escHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        onTapped: backend.closeSettings()
                    }

                    Text {
                        id: escTxt
                        anchors.centerIn: parent
                        text: "esc"
                        textFormat: Text.PlainText
                        color: escHover.hovered ? theme.foregroundBright : (settingsRoot.t3 ? theme.dim : theme.muted)
                        font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                        font.pixelSize: settingsRoot.reui ? 11 : 10
                        font.weight: Font.Medium
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: settingsRoot.t3 ? theme.border : theme.borderSubtle
        }

        // ── Split Body: Sidebar + Scrollable Content ──
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // Left Sidebar
            Item {
                Layout.preferredWidth: settingsRoot.t3 ? 168 : (settingsRoot.reui ? 160 : 154)
                Layout.fillHeight: true

                // T3 Code sidebar sits on true black; ReUI/legacy keep the panel canvas.
                Rectangle {
                    anchors.fill: parent
                    visible: settingsRoot.t3
                    color: theme.frame
                }

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 4

                    NavItem { tabIndex: 0; iconGlyph: "\u{F00C0}"; label: "Bookmarks" }
                    NavItem { tabIndex: 4; iconGlyph: "\u{F0349}"; label: "Search" }
                    NavItem { tabIndex: 1; iconGlyph: "\u{F03D8}"; label: "Appearance" }
                    NavItem { tabIndex: 2; iconGlyph: "\u{F0493}"; label: "General" }
                    NavItem { tabIndex: 3; iconGlyph: "\u{F030C}"; label: "Shortcuts" }

                    Item { Layout.fillHeight: true }

                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: settingsRoot.reui ? 32 : 30
                        radius: settingsRoot.rowRadius
                        color: resetHover.hovered || resetRow.activeFocus ? theme.selectionHover : "transparent"
                        activeFocusOnTab: true
                        id: resetRow

                        Accessible.role: Accessible.Button
                        Accessible.name: "Reset defaults"
                        Accessible.focusable: true
                        Accessible.onPressAction: resetRow.activate()

                        function activate() {
                            backend.resetSettings()
                            settingsRoot.systemApplyNote = "Defaults restored"
                        }

                        Keys.onSpacePressed: resetRow.activate()
                        Keys.onReturnPressed: resetRow.activate()
                        Keys.onEnterPressed: resetRow.activate()

                        FocusRing { baseRadius: settingsRoot.rowRadius }

                        HoverHandler {
                            id: resetHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: resetRow.activate()
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 8
                            spacing: 7

                            Text {
                                text: "\u{F0453}"
                                textFormat: Text.PlainText
                                color: resetHover.hovered ? theme.foregroundBright : (settingsRoot.reui ? theme.muted : theme.dim)
                                font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                font.pixelSize: 13
                            }

                            Text {
                                text: "Reset defaults"
                                textFormat: Text.PlainText
                                color: resetHover.hovered ? theme.foregroundBright : (settingsRoot.reui ? theme.muted : theme.dim)
                                font.family: theme.uiFontFamily
                                font.pixelSize: settingsRoot.reui ? 12 : 11
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.preferredWidth: 1
                Layout.fillHeight: true
                color: settingsRoot.t3 ? theme.border : theme.borderSubtle
            }

            // Right Scrollable Pane
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Flickable {
                    id: paneScroll
                    anchors.fill: parent
                    contentWidth: width
                    contentHeight: paneCol.implicitHeight + ((settingsRoot.systemApplyNote.length > 0 || backend.prefixError.length > 0) ? 64 : 28)
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    ColumnLayout {
                        id: paneCol
                        x: 16
                        y: settingsRoot.reui ? 14 : 12
                        width: paneScroll.width - 32
                        spacing: settingsRoot.reui ? 10 : 8

                        // ── TAB 0: BOOKMARKS ──
                        ColumnLayout {
                            visible: settingsRoot.activeTab === 0
                            Layout.fillWidth: true
                            spacing: 8

                            SectionLabel { label: "BOOKMARK SEARCH" }

                            SettingRow {
                                title: "Enable browser bookmarks"
                                description: "Search imported bookmarks from selected browsers"
                                checked: backend.bookmarksEnabled
                                onToggled: function(next) { backend.bookmarksEnabled = next }
                            }

                            // Trigger prefix card
                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: prefixCol.implicitHeight + (settingsRoot.reui ? 24 : 20)
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                ColumnLayout {
                                    id: prefixCol
                                    anchors.fill: parent
                                    anchors.margins: settingsRoot.reui ? 12 : 10
                                    spacing: 8

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 10

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 2

                                            Text {
                                                text: "Shortcut prefix"
                                                textFormat: Text.PlainText
                                                color: theme.foregroundBright
                                                font.family: theme.uiFontFamily
                                                font.pixelSize: settingsRoot.reui ? 13 : 12
                                                font.weight: Font.Medium
                                            }

                                            Text {
                                                text: "Type \"" + backend.bookmarkPrefix + "\" or \"" + backend.bookmarkPrefix + " docs\" to browse bookmarks"
                                                textFormat: Text.PlainText
                                                color: settingsRoot.reui ? theme.muted : theme.dim
                                                font.family: theme.uiFontFamily
                                                font.pixelSize: settingsRoot.reui ? 12 : 11
                                                elide: Text.ElideRight
                                                Layout.fillWidth: true
                                            }
                                        }

                                        Rectangle {
                                            Layout.preferredWidth: settingsRoot.reui ? 72 : 70
                                            Layout.preferredHeight: settingsRoot.reui ? 32 : 28
                                            radius: settingsRoot.reui ? settingsRoot.controlRadius : settingsRoot.pillRadius
                                            color: settingsRoot.t3 ? theme.surfaceElevated : (settingsRoot.reui ? theme.background : theme.keycap)
                                            border.color: prefixInput.activeFocus
                                                          ? (settingsRoot.reui ? theme.ring : theme.accent)
                                                          : (settingsRoot.t3 ? theme.pillBorder : (settingsRoot.reui ? theme.border : theme.keycapBorder))
                                            border.width: settingsRoot.t3 ? 0 : 1

                                            FocusRing {
                                                shown: prefixInput.activeFocus && !settingsRoot.t3
                                                baseRadius: settingsRoot.reui ? settingsRoot.controlRadius : settingsRoot.pillRadius
                                            }

                                            TextInput {
                                                id: prefixInput
                                                objectName: "bookmarkPrefixInput"
                                                activeFocusOnTab: true
                                                Accessible.name: "Bookmark shortcut prefix"
                                                anchors.fill: parent
                                                anchors.leftMargin: 8
                                                anchors.rightMargin: 8
                                                verticalAlignment: TextInput.AlignVCenter
                                                horizontalAlignment: TextInput.AlignHCenter
                                                maximumLength: 6
                                                text: backend.bookmarkPrefix
                                                color: theme.foregroundBright
                                                selectionColor: settingsRoot.reui ? theme.accent : theme.pill
                                                selectedTextColor: settingsRoot.reui ? theme.accentForeground : theme.foregroundBright
                                                font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                                font.pixelSize: settingsRoot.reui ? 13 : 12
                                                onEditingFinished: {
                                                    if (text.trim().length > 0)
                                                        backend.bookmarkPrefix = text
                                                    text = backend.bookmarkPrefix
                                                }
                                            }

                                            Connections {
                                                target: backend
                                                function onSettingsChanged() {
                                                    if (!prefixInput.activeFocus && prefixInput.text !== backend.bookmarkPrefix)
                                                        prefixInput.text = backend.bookmarkPrefix
                                                }
                                            }
                                        }
                                    }

                                    RowLayout {
                                        spacing: 6
                                        Text {
                                            text: "Presets:"
                                            textFormat: Text.PlainText
                                            color: settingsRoot.reui ? theme.muted : theme.dim
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: settingsRoot.reui ? 12 : 11
                                        }
                                        ActionChip { label: "br"; active: backend.bookmarkPrefix === "br"; onClicked: backend.bookmarkPrefix = "br" }
                                        ActionChip { label: "b"; active: backend.bookmarkPrefix === "b"; onClicked: backend.bookmarkPrefix = "b" }
                                        ActionChip { label: "bm"; active: backend.bookmarkPrefix === "bm"; onClicked: backend.bookmarkPrefix = "bm" }
                                        ActionChip { label: "k"; active: backend.bookmarkPrefix === "k"; onClicked: backend.bookmarkPrefix = "k" }
                                    }
                                }
                            }

                            SettingRow {
                                title: "Include in global search"
                                description: "Show matching bookmarks even without typing the prefix"
                                checked: backend.includeBookmarksInGlobalSearch
                                onToggled: function(next) { backend.includeBookmarksInGlobalSearch = next }
                            }

                            SettingRow {
                                title: "Open in source browser"
                                description: "Launch bookmarks in the browser they came from when installed"
                                checked: backend.openBookmarksInSourceBrowser
                                onToggled: function(next) { backend.openBookmarksInSourceBrowser = next }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 6

                                SectionLabel {
                                    label: "BROWSERS TO IMPORT"
                                    Layout.topMargin: 0
                                    Layout.bottomMargin: 0
                                }

                                Item { Layout.fillWidth: true }

                                ActionChip {
                                    label: backend.bookmarksScanning ? "Scanning..." : "Rescan"
                                    onClicked: {
                                        if (!backend.bookmarksScanning) {
                                            backend.rescanBookmarks()
                                            settingsRoot.systemApplyNote = "Rescanning browser profiles..."
                                        }
                                    }
                                }
                            }

                            Rectangle {
                                visible: backend.bookmarkSources.length === 0
                                Layout.fillWidth: true
                                implicitHeight: 54
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                ColumnLayout {
                                    anchors.centerIn: parent
                                    spacing: 2

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "No supported browsers found on this OS"
                                        textFormat: Text.PlainText
                                        color: theme.foreground
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: settingsRoot.reui ? 13 : 12
                                        font.weight: Font.Medium
                                    }

                                    Text {
                                        Layout.alignment: Qt.AlignHCenter
                                        text: "Install Brave, Chrome, Chromium, Firefox, or Zen and click Rescan"
                                        textFormat: Text.PlainText
                                        color: settingsRoot.reui ? theme.muted : theme.dim
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: settingsRoot.reui ? 12 : 11
                                    }
                                }
                            }

                            Repeater {
                                model: backend.bookmarkSources

                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: settingsRoot.reui ? 54 : 50
                                    radius: settingsRoot.panelRadius
                                    color: bHover.hovered ? (settingsRoot.t3 ? theme.selection : theme.selectionHover) : theme.surface
                                    border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                    border.width: 1
                                    activeFocusOnTab: true

                                    Accessible.role: Accessible.CheckBox
                                    Accessible.name: modelData.displayName
                                    Accessible.checkable: true
                                    Accessible.checked: modelData.enabled === true
                                    Accessible.focusable: true
                                    Accessible.onPressAction: backend.setBrowserEnabled(modelData.id, !modelData.enabled)

                                    Keys.onSpacePressed: backend.setBrowserEnabled(modelData.id, !modelData.enabled)
                                    Keys.onReturnPressed: backend.setBrowserEnabled(modelData.id, !modelData.enabled)
                                    Keys.onEnterPressed: backend.setBrowserEnabled(modelData.id, !modelData.enabled)

                                    FocusRing { baseRadius: settingsRoot.panelRadius }

                                    HoverHandler {
                                        id: bHover
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                    TapHandler {
                                        onTapped: backend.setBrowserEnabled(modelData.id, !modelData.enabled)
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 12
                                        anchors.rightMargin: 12
                                        spacing: 10

                                        // Real browser app icon when resolved, else clean globe glyph
                                        Item {
                                            Layout.preferredWidth: 20
                                            Layout.preferredHeight: 20
                                            Layout.alignment: Qt.AlignVCenter

                                            Image {
                                                id: bIconImg
                                                anchors.fill: parent
                                                visible: modelData.iconUrl && modelData.iconUrl.length > 0 && status === Image.Ready
                                                source: modelData.iconUrl ? modelData.iconUrl : ""
                                                sourceSize: Qt.size(40, 40)
                                                fillMode: Image.PreserveAspectFit
                                                smooth: true
                                                cache: true
                                                opacity: modelData.enabled ? 1.0 : 0.45
                                            }

                                            Text {
                                                anchors.centerIn: parent
                                                visible: !bIconImg.visible
                                                text: "\u{F059F}"
                                                textFormat: Text.PlainText
                                                color: modelData.enabled && modelData.detected ? theme.foregroundBright : theme.dim
                                                font.family: theme.monoFontFamily
                                                font.pixelSize: 15
                                            }
                                        }

                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            spacing: 1

                                            Text {
                                                text: modelData.displayName
                                                textFormat: Text.PlainText
                                                color: theme.foregroundBright
                                                font.family: theme.uiFontFamily
                                                font.pixelSize: settingsRoot.reui ? 13 : 12
                                                font.weight: Font.Medium
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                text: {
                                                    if (modelData.lastError && modelData.lastError.length > 0)
                                                        return modelData.lastError
                                                    if (!modelData.detected)
                                                        return "Installed · no bookmarks file found yet"
                                                    if (!modelData.enabled)
                                                        return "Detected (" + modelData.profileCount + " profile" + (modelData.profileCount === 1 ? "" : "s") + ") · import disabled"
                                                    return modelData.bookmarkCount + " bookmarks · " + modelData.profileCount + " profile" + (modelData.profileCount === 1 ? "" : "s")
                                                }
                                                textFormat: Text.PlainText
                                                color: (modelData.lastError && modelData.lastError.length > 0)
                                                       ? theme.warning
                                                       : (settingsRoot.reui ? theme.muted : theme.dim)
                                                font.family: theme.uiFontFamily
                                                font.pixelSize: settingsRoot.reui ? 12 : 11
                                                elide: Text.ElideRight
                                            }
                                        }

                                        ToggleSwitch {
                                            checked: modelData.enabled === true
                                            accessibleName: modelData.displayName
                                            onToggled: function(next) { backend.setBrowserEnabled(modelData.id, next) }
                                        }
                                    }
                                }
                            }

                            SectionLabel { label: "CUSTOM BOOKMARK PATHS" }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: customCol.implicitHeight + (settingsRoot.reui ? 24 : 18)
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                ColumnLayout {
                                    id: customCol
                                    anchors.fill: parent
                                    anchors.margins: settingsRoot.reui ? 12 : 9
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: settingsRoot.reui ? 32 : 28
                                            radius: settingsRoot.reui ? settingsRoot.controlRadius : settingsRoot.pillRadius
                                            color: settingsRoot.t3 ? theme.surfaceElevated : (settingsRoot.reui ? theme.background : theme.keycap)
                                            border.color: customPathInput.activeFocus
                                                          ? (settingsRoot.reui ? theme.ring : theme.accent)
                                                          : (settingsRoot.t3 ? theme.pillBorder : (settingsRoot.reui ? theme.border : theme.keycapBorder))
                                            border.width: settingsRoot.t3 ? 0 : 1

                                            FocusRing {
                                                shown: customPathInput.activeFocus && !settingsRoot.t3
                                                baseRadius: settingsRoot.reui ? settingsRoot.controlRadius : settingsRoot.pillRadius
                                            }

                                            TextInput {
                                                id: customPathInput
                                                activeFocusOnTab: true
                                                Accessible.name: "Custom bookmark path"
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                verticalAlignment: TextInput.AlignVCenter
                                                color: theme.foregroundBright
                                                selectionColor: settingsRoot.reui ? theme.accent : theme.pill
                                                selectedTextColor: settingsRoot.reui ? theme.accentForeground : theme.foregroundBright
                                                font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                                font.pixelSize: settingsRoot.reui ? 13 : 11
                                                clip: true

                                                Text {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    visible: customPathInput.text.length === 0
                                                    text: "~/.config/my-browser or /path/to/Bookmarks"
                                                    textFormat: Text.PlainText
                                                    color: settingsRoot.reui ? theme.muted : theme.dim
                                                    font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                                    font.pixelSize: settingsRoot.reui ? 12 : 10
                                                }
                                            }
                                        }

                                        ActionChip {
                                            label: "Add"
                                            onClicked: {
                                                const reason = backend.customBookmarkPathError(customPathInput.text)
                                                if (reason.length === 0 && backend.addCustomBookmarkPath(customPathInput.text)) {
                                                    customPathInput.text = ""
                                                    settingsRoot.customPathError = ""
                                                } else {
                                                    settingsRoot.customPathError = reason.length > 0 ? reason : "Could not add bookmark path"
                                                }
                                            }
                                        }
                                    }

                                    Text {
                                        visible: settingsRoot.customPathError.length > 0
                                        text: settingsRoot.customPathError
                                        textFormat: Text.PlainText
                                        color: theme.warning
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 10
                                    }

                                    Repeater {
                                        model: backend.customBookmarkPaths
                                        delegate: RowLayout {
                                            required property string modelData
                                            Layout.fillWidth: true
                                            spacing: 8

                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData
                                                textFormat: Text.PlainText
                                                color: theme.muted
                                                font.family: theme.monoFontFamily
                                                font.pixelSize: 10
                                                elide: Text.ElideMiddle
                                            }

                                            ActionChip {
                                                label: "Remove"
                                                accessibleName: "Remove " + modelData
                                                onClicked: backend.removeCustomBookmarkPath(modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // ── TAB 1: APPEARANCE ──
                        ColumnLayout {
                            visible: settingsRoot.activeTab === 1
                            Layout.fillWidth: true
                            spacing: 8

                            RowLayout {
                                Layout.fillWidth: true

                                SectionLabel {
                                    label: "THEME"
                                    Layout.topMargin: 0
                                    Layout.bottomMargin: 0
                                }

                                Item { Layout.fillWidth: true }

                                Item {
                                    id: applyDeskLink
                                    visible: theme.activeThemeId.startsWith("omarchy:")
                                    Layout.preferredWidth: applyDeskTxt.implicitWidth
                                    Layout.preferredHeight: applyDeskTxt.implicitHeight
                                    activeFocusOnTab: true

                                    function activate() {
                                        const ok = theme.applyThemeToSystem(theme.activeThemeId)
                                        settingsRoot.systemApplyNote = ok ? "Applied to Omarchy" : "omarchy-theme-set unavailable"
                                    }

                                    Accessible.role: Accessible.Button
                                    Accessible.name: "Apply theme to desktop"
                                    Accessible.focusable: true
                                    Accessible.onPressAction: applyDeskLink.activate()

                                    Keys.onSpacePressed: applyDeskLink.activate()
                                    Keys.onReturnPressed: applyDeskLink.activate()
                                    Keys.onEnterPressed: applyDeskLink.activate()

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: -4
                                        radius: settingsRoot.rowRadius + 3
                                        color: "transparent"
                                        border.width: 3
                                        border.color: theme.ring
                                        opacity: 0.5
                                        visible: applyDeskLink.activeFocus
                                    }

                                    Text {
                                        id: applyDeskTxt
                                        anchors.centerIn: parent
                                        text: "Apply to desktop"
                                        textFormat: Text.PlainText
                                        color: applyDeskHover.hovered ? theme.foregroundBright : theme.muted
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 11
                                    }

                                    HoverHandler {
                                        id: applyDeskHover
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                    TapHandler {
                                        onTapped: applyDeskLink.activate()
                                    }
                                }
                            }

                            GridLayout {
                                Layout.fillWidth: true
                                columns: 2
                                columnSpacing: 8
                                rowSpacing: 8

                                Repeater {
                                    model: theme.availableThemes

                                    delegate: Rectangle {
                                        required property var modelData
                                        readonly property bool selected: theme.activeThemeId === modelData.id

                                        function choose() {
                                            backend.themeId = modelData.id
                                            settingsRoot.systemApplyNote = ""
                                        }

                                        Layout.fillWidth: true
                                        implicitHeight: settingsRoot.reui ? 40 : 38
                                        radius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.rowRadius
                                        // T3 one-state model: selected is a neutral primary tint, never a louder border.
                                        color: selected
                                               ? (settingsRoot.t3 ? theme.accentSoft : theme.selection)
                                               : (tHover.hovered ? (settingsRoot.t3 ? theme.selection : theme.selectionHover) : theme.surface)
                                        border.color: settingsRoot.reui
                                                      ? theme.border
                                                      : (selected ? theme.accent : theme.borderSubtle)
                                        border.width: 1
                                        activeFocusOnTab: true

                                        Accessible.role: Accessible.RadioButton
                                        Accessible.name: modelData.name
                                        Accessible.checkable: true
                                        Accessible.checked: selected
                                        Accessible.focusable: true
                                        Accessible.onPressAction: choose()

                                        Keys.onSpacePressed: choose()
                                        Keys.onReturnPressed: choose()
                                        Keys.onEnterPressed: choose()

                                        FocusRing { baseRadius: settingsRoot.reui ? settingsRoot.buttonRadius : settingsRoot.rowRadius }

                                        HoverHandler {
                                            id: tHover
                                            cursorShape: Qt.PointingHandCursor
                                        }
                                        TapHandler {
                                            onTapped: choose()
                                        }

                                        RowLayout {
                                            anchors.fill: parent
                                            anchors.leftMargin: settingsRoot.reui ? 12 : 10
                                            anchors.rightMargin: settingsRoot.reui ? 12 : 10
                                            spacing: settingsRoot.reui ? 10 : 8

                                            // Compact 3-swatch color preview
                                            Row {
                                                spacing: 2
                                                Rectangle { width: settingsRoot.reui ? 12 : 10; height: width; radius: width / 2; color: modelData.bg; border.color: theme.border; border.width: 1 }
                                                Rectangle { width: settingsRoot.reui ? 12 : 10; height: width; radius: width / 2; color: modelData.accent }
                                                Rectangle { width: settingsRoot.reui ? 12 : 10; height: width; radius: width / 2; color: modelData.fg }
                                            }

                                            Text {
                                                Layout.fillWidth: true
                                                Layout.minimumWidth: 0
                                                text: modelData.name
                                                textFormat: Text.PlainText
                                                color: selected ? theme.foregroundBright : theme.foreground
                                                font.family: theme.uiFontFamily
                                                font.pixelSize: settingsRoot.reui ? 13 : 11
                                                font.weight: selected ? Font.Medium : Font.Normal
                                                elide: Text.ElideRight
                                            }

                                            // Chosen tile: primary tint plus a check mark (T3 design-system rule).
                                            Text {
                                                visible: selected
                                                Layout.alignment: Qt.AlignVCenter
                                                text: "\u{F012C}"
                                                textFormat: Text.PlainText
                                                color: theme.accent
                                                font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                                font.pixelSize: settingsRoot.reui ? 14 : 12
                                            }
                                        }
                                    }
                                }
                            }

                            SectionLabel { label: "CORNER RADIUS" }

                            RowLayout {
                                spacing: 6
                                ActionChip { label: "Auto"; active: backend.cornerRadiusOverride < 0; onClicked: backend.cornerRadiusOverride = -1 }
                                ActionChip { label: "0"; active: backend.cornerRadiusOverride === 0; onClicked: backend.cornerRadiusOverride = 0 }
                                ActionChip { label: "4"; active: backend.cornerRadiusOverride === 4; onClicked: backend.cornerRadiusOverride = 4 }
                                ActionChip { label: "8"; active: backend.cornerRadiusOverride === 8; onClicked: backend.cornerRadiusOverride = 8 }
                                ActionChip { label: "12"; active: backend.cornerRadiusOverride === 12; onClicked: backend.cornerRadiusOverride = 12 }
                                ActionChip { label: "16"; active: backend.cornerRadiusOverride === 16; onClicked: backend.cornerRadiusOverride = 16 }
                            }

                            SectionLabel { label: "DISPLAY" }

                            SettingRow {
                                title: "Compact rows"
                                description: "Tighter row spacing to fit more results at once"
                                checked: backend.compactRows
                                onToggled: function(next) { backend.compactRows = next }
                            }

                            SettingRow {
                                title: "Show icons"
                                description: "Display application icons and monochrome glyphs"
                                checked: backend.showIcons
                                onToggled: function(next) { backend.showIcons = next }
                            }

                            SettingRow {
                                title: "Show section headers"
                                description: "Group empty-query results into Worktrees, Windows, Apps"
                                checked: backend.showSectionHeaders
                                onToggled: function(next) { backend.showSectionHeaders = next }
                            }

                            SettingRow {
                                title: "Show footer keycap hints"
                                description: "Display navigation and shortcut hints at the bottom"
                                checked: backend.showFooterHints
                                onToggled: function(next) { backend.showFooterHints = next }
                            }
                        }

                        // ── TAB 2: GENERAL ──
                        ColumnLayout {
                            visible: settingsRoot.activeTab === 2
                            Layout.fillWidth: true
                            spacing: 8

                            SectionLabel { label: "ENABLED SOURCES" }

                            SettingRow {
                                title: "Applications"
                                description: "Show installed desktop applications"
                                checked: backend.showApps
                                onToggled: function(next) { backend.showApps = next }
                            }

                            SettingRow {
                                title: "Open windows"
                                description: "Track and focus live Hyprland windows"
                                checked: backend.showWindows
                                onToggled: function(next) { backend.showWindows = next }
                            }

                            SettingRow {
                                title: "System controls"
                                description: "Allowlisted Omarchy commands (Night Light, DND, Capture, Restart)"
                                checked: backend.showSystemControls
                                onToggled: function(next) { backend.showSystemControls = next }
                            }

                            SectionLabel { label: "ADAPTIVE RANKING" }

                            SettingRow {
                                title: "Learn from usage"
                                description: "Boost frequently and recently used items locally (opaque IDs only)"
                                checked: backend.adaptiveRankingEnabled
                                onToggled: function(next) { backend.adaptiveRankingEnabled = next }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: 44
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        text: "Stored usage items: " + backend.usageItemCount
                                        textFormat: Text.PlainText
                                        color: theme.muted
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 11
                                    }

                                    ActionChip {
                                        label: "Reset ranking"
                                        onClicked: {
                                            backend.resetUsageHistory()
                                            settingsRoot.systemApplyNote = "Local usage ranking cleared"
                                        }
                                    }
                                }
                            }

                            SectionLabel { label: "BEHAVIOR" }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: settingsRoot.reui ? 68 : 62
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                ColumnLayout {
                                    anchors.fill: parent
                                    anchors.margins: settingsRoot.reui ? 12 : 10
                                    spacing: settingsRoot.reui ? 8 : 6

                                    Text {
                                        text: "Max default results"
                                        textFormat: Text.PlainText
                                        color: theme.foregroundBright
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: settingsRoot.reui ? 13 : 12
                                        font.weight: Font.Medium
                                    }

                                    RowLayout {
                                        spacing: 6
                                        ActionChip { label: "8"; active: backend.maxVisibleResults === 8; onClicked: backend.maxVisibleResults = 8 }
                                        ActionChip { label: "12"; active: backend.maxVisibleResults === 12; onClicked: backend.maxVisibleResults = 12 }
                                        ActionChip { label: "20"; active: backend.maxVisibleResults === 20; onClicked: backend.maxVisibleResults = 20 }
                                        ActionChip { label: "30"; active: backend.maxVisibleResults === 30; onClicked: backend.maxVisibleResults = 30 }
                                        ActionChip { label: "50"; active: backend.maxVisibleResults === 50; onClicked: backend.maxVisibleResults = 50 }
                                    }
                                }
                            }

                            SettingRow {
                                title: "Clear query on open"
                                description: "Start with a fresh search input each time you toggle"
                                checked: backend.clearQueryOnOpen
                                onToggled: function(next) { backend.clearQueryOnOpen = next }
                            }

                            SettingRow {
                                title: "Restore focus on cancel"
                                description: "Return focus to your prior window when pressing Esc"
                                checked: backend.restoreFocusOnCancel
                                onToggled: function(next) { backend.restoreFocusOnCancel = next }
                            }

                            SettingRow {
                                title: "Dismiss on blur"
                                description: "Hide the palette automatically when keyboard focus leaves"
                                checked: backend.closeOnBlur
                                onToggled: function(next) { backend.closeOnBlur = next }
                            }
                        }

                        // ── TAB 3: SHORTCUTS & INFO ──
                        ColumnLayout {
                            visible: settingsRoot.activeTab === 3
                            Layout.fillWidth: true
                            spacing: 8

                            SectionLabel { label: "KEYBOARD SHORTCUTS" }

                            Repeater {
                                model: [
                                    { keys: "Alt+Space", desc: "Toggle launcher (Super+Space stays Omarchy menu)" },
                                    { keys: backend.filePrefix + " <q>", desc: "Search indexed local files" },
                                    { keys: backend.emojiPrefix + " <q>", desc: "Open emoji picker grid with labels" },
                                    { keys: backend.clipboardPrefix + " <q>", desc: "Browse Omarchy clipboard history (opt-in)" },
                                    { keys: backend.bookmarkPrefix + " <q>", desc: "Search imported browser bookmarks" },
                                    { keys: backend.googleSearchPrefix + " <q>", desc: "Search Google with live suggestions (opt-in)" },
                                    { keys: "= <expr>", desc: "Evaluate math, percentages, bases, or units" },
                                    { keys: "Ctrl+K", desc: "Open actions drawer for selected item" },
                                    { keys: "Ctrl+,", desc: "Open or close Settings" },
                                    { keys: "Ctrl+U", desc: "Clear current query" },
                                    { keys: "Ctrl+Bksp", desc: "Delete preceding word" },
                                    { keys: "Ctrl+N / P", desc: "Move selection down / up" },
                                    { keys: "Esc", desc: "Go back or close palette" }
                                ]

                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: settingsRoot.reui ? 40 : 34
                                    radius: settingsRoot.panelRadius
                                    color: theme.surface
                                    border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                    border.width: 1

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: settingsRoot.reui ? 14 : 12
                                        anchors.rightMargin: settingsRoot.reui ? 14 : 12
                                        spacing: 10

                                        Text {
                                            Layout.fillWidth: true
                                            text: modelData.desc
                                            textFormat: Text.PlainText
                                            color: theme.foreground
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: settingsRoot.reui ? 12 : 11
                                            elide: Text.ElideRight
                                        }

                                        SmallKeyCap { label: modelData.keys }
                                    }
                                }
                            }

                            SectionLabel { label: "DIAGNOSTICS" }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: diagCol.implicitHeight + (settingsRoot.reui ? 24 : 18)
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                ColumnLayout {
                                    id: diagCol
                                    anchors.fill: parent
                                    anchors.margins: settingsRoot.reui ? 12 : 10
                                    spacing: 4

                                    Text {
                                        text: "Renderer: " + backend.backendName + " · layer-shell: " + (backend.layerShell ? "active" : "inactive")
                                        textFormat: Text.PlainText
                                        color: theme.foreground
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        text: "Theme: " + theme.activeThemeName + " · radius: " + settingsRoot.cardRadius + "px"
                                        textFormat: Text.PlainText
                                        color: theme.muted
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 11
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "Config: " + backend.settingsConfigPath
                                        textFormat: Text.PlainText
                                        color: theme.dim
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 10
                                        elide: Text.ElideMiddle
                                    }
                                }
                            }
                        }

                        // ── TAB 4: SEARCH (FILES, CLIPBOARD, CALCULATOR) ──
                        ColumnLayout {
                            visible: settingsRoot.activeTab === 4
                            Layout.fillWidth: true
                            spacing: 8

                            SectionLabel { label: "CALCULATOR" }

                            SettingRow {
                                title: "Inline calculator"
                                description: "Evaluate arithmetic, percentages, bases, and unit conversions"
                                checked: backend.calculatorEnabled
                                onToggled: function(next) { backend.calculatorEnabled = next }
                            }

                            SectionLabel { label: "EMOJI PICKER" }

                            SettingRow {
                                title: "Enable emoji picker"
                                description: "Browse and copy emojis in a labeled grid layout"
                                checked: backend.emojiEnabled
                                onToggled: function(next) { backend.emojiEnabled = next }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Text {
                                    text: "Prefix:"
                                    textFormat: Text.PlainText
                                    color: settingsRoot.reui ? theme.muted : theme.dim
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: settingsRoot.reui ? 12 : 11
                                }
                                ActionChip { label: "em"; active: backend.emojiPrefix === "em"; onClicked: backend.emojiPrefix = "em" }
                                ActionChip { label: "e"; active: backend.emojiPrefix === "e"; onClicked: backend.emojiPrefix = "e" }
                                ActionChip { label: ":"; active: backend.emojiPrefix === ":"; onClicked: backend.emojiPrefix = ":" }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                Layout.topMargin: 6

                                SectionLabel {
                                    label: "FILE SEARCH"
                                    Layout.topMargin: 0
                                    Layout.bottomMargin: 0
                                }

                                Item { Layout.fillWidth: true }

                                ActionChip {
                                    label: backend.filesScanning ? "Indexing..." : "Rescan (" + backend.fileCount + ")"
                                    onClicked: {
                                        if (!backend.filesScanning) {
                                            backend.rescanFiles()
                                            settingsRoot.systemApplyNote = "Rebuilding file index..."
                                        }
                                    }
                                }
                            }

                            SettingRow {
                                title: "Enable file search"
                                description: "Index filenames asynchronously using a compact memory arena"
                                checked: backend.fileSearchEnabled
                                onToggled: function(next) { backend.fileSearchEnabled = next }
                            }

                            SettingRow {
                                title: "Include files in global search"
                                description: "Show matching files when typing 2+ characters without prefix"
                                checked: backend.includeFilesInGlobalSearch
                                onToggled: function(next) { backend.includeFilesInGlobalSearch = next }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                implicitHeight: fileRootsCol.implicitHeight + (settingsRoot.reui ? 24 : 18)
                                radius: settingsRoot.panelRadius
                                color: theme.surface
                                border.color: settingsRoot.reui ? theme.border : theme.borderSubtle
                                border.width: 1

                                ColumnLayout {
                                    id: fileRootsCol
                                    anchors.fill: parent
                                    anchors.margins: settingsRoot.reui ? 12 : 9
                                    spacing: 6

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        Text {
                                            text: "Prefix:"
                                            textFormat: Text.PlainText
                                            color: theme.dim
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 11
                                        }
                                        ActionChip { label: "f"; active: backend.filePrefix === "f"; onClicked: backend.filePrefix = "f" }
                                        ActionChip { label: "file"; active: backend.filePrefix === "file"; onClicked: backend.filePrefix = "file" }
                                        ActionChip { label: "fd"; active: backend.filePrefix === "fd"; onClicked: backend.filePrefix = "fd" }
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8

                                        Rectangle {
                                            Layout.fillWidth: true
                                            Layout.preferredHeight: settingsRoot.reui ? 32 : 28
                                            radius: settingsRoot.reui ? settingsRoot.controlRadius : settingsRoot.pillRadius
                                            color: settingsRoot.t3 ? theme.surfaceElevated : (settingsRoot.reui ? theme.background : theme.keycap)
                                            border.color: fileRootInput.activeFocus
                                                          ? (settingsRoot.reui ? theme.ring : theme.accent)
                                                          : (settingsRoot.t3 ? theme.pillBorder : (settingsRoot.reui ? theme.border : theme.keycapBorder))
                                            border.width: settingsRoot.t3 ? 0 : 1

                                            FocusRing {
                                                shown: fileRootInput.activeFocus && !settingsRoot.t3
                                                baseRadius: settingsRoot.reui ? settingsRoot.controlRadius : settingsRoot.pillRadius
                                            }

                                            TextInput {
                                                id: fileRootInput
                                                activeFocusOnTab: true
                                                Accessible.name: "File search root path"
                                                anchors.fill: parent
                                                anchors.leftMargin: 10
                                                anchors.rightMargin: 10
                                                verticalAlignment: TextInput.AlignVCenter
                                                color: theme.foregroundBright
                                                selectionColor: settingsRoot.reui ? theme.accent : theme.pill
                                                selectedTextColor: settingsRoot.reui ? theme.accentForeground : theme.foregroundBright
                                                font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                                font.pixelSize: settingsRoot.reui ? 13 : 11
                                                clip: true

                                                Text {
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    visible: fileRootInput.text.length === 0
                                                    text: "~/Work or /absolute/folder"
                                                    textFormat: Text.PlainText
                                                    color: settingsRoot.reui ? theme.muted : theme.dim
                                                    font.family: settingsRoot.reui ? theme.uiFontFamily : theme.monoFontFamily
                                                    font.pixelSize: settingsRoot.reui ? 12 : 10
                                                }
                                            }
                                        }

                                        ActionChip {
                                            label: "Add"
                                            onClicked: {
                                                const reason = backend.fileSearchRootError(fileRootInput.text)
                                                if (reason.length === 0 && backend.addFileSearchRoot(fileRootInput.text)) {
                                                    fileRootInput.text = ""
                                                    settingsRoot.fileRootError = ""
                                                } else {
                                                    settingsRoot.fileRootError = reason.length > 0 ? reason : "Could not add file search root"
                                                }
                                            }
                                        }
                                    }

                                    Text {
                                        visible: settingsRoot.fileRootError.length > 0
                                        text: settingsRoot.fileRootError
                                        textFormat: Text.PlainText
                                        color: theme.warning
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 10
                                    }

                                    Repeater {
                                        model: backend.effectiveFileRoots
                                        delegate: RowLayout {
                                            required property string modelData
                                            Layout.fillWidth: true
                                            spacing: 8

                                            Text {
                                                Layout.fillWidth: true
                                                text: modelData
                                                textFormat: Text.PlainText
                                                color: theme.muted
                                                font.family: theme.monoFontFamily
                                                font.pixelSize: 10
                                                elide: Text.ElideMiddle
                                            }

                                            ActionChip {
                                                label: "Remove"
                                                accessibleName: "Remove " + modelData
                                                onClicked: backend.removeFileSearchRoot(modelData)
                                            }
                                        }
                                    }
                                }
                            }

                            SectionLabel { label: "CLIPBOARD HISTORY (OPT-IN)" }

                            SettingRow {
                                title: "Enable clipboard search"
                                description: "Reads Omarchy's local clipboard-history.json on demand; never logs contents"
                                checked: backend.clipboardEnabled
                                onToggled: function(next) { backend.clipboardEnabled = next }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Text {
                                    text: "Prefix:"
                                    textFormat: Text.PlainText
                                    color: settingsRoot.reui ? theme.muted : theme.dim
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: settingsRoot.reui ? 12 : 11
                                }
                                ActionChip { label: "cb"; active: backend.clipboardPrefix === "cb"; onClicked: backend.clipboardPrefix = "cb" }
                                ActionChip { label: "clip"; active: backend.clipboardPrefix === "clip"; onClicked: backend.clipboardPrefix = "clip" }
                                ActionChip { label: "v"; active: backend.clipboardPrefix === "v"; onClicked: backend.clipboardPrefix = "v" }
                            }

                            SectionLabel { label: "GOOGLE SEARCH (OPT-IN)" }

                            SettingRow {
                                title: "Enable Google search"
                                description: "Type prefix + query to open google.com in your default browser; off by default"
                                checked: backend.googleSearchEnabled
                                onToggled: function(next) { backend.googleSearchEnabled = next }
                            }

                            SettingRow {
                                title: "Show live suggestions"
                                description: "Fetches Google autocomplete as you type; sends the typed query to Google"
                                checked: backend.googleSuggestionsEnabled
                                onToggled: function(next) { backend.googleSuggestionsEnabled = next }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Text {
                                    text: "Prefix:"
                                    textFormat: Text.PlainText
                                    color: settingsRoot.reui ? theme.muted : theme.dim
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: settingsRoot.reui ? 12 : 11
                                }
                                ActionChip { label: "gg"; active: backend.googleSearchPrefix === "gg"; onClicked: backend.googleSearchPrefix = "gg" }
                                ActionChip { label: "g"; active: backend.googleSearchPrefix === "g"; onClicked: backend.googleSearchPrefix = "g" }
                                ActionChip { label: "google"; active: backend.googleSearchPrefix === "google"; onClicked: backend.googleSearchPrefix = "google" }
                            }
                        }
                    }
                }

                // Minimalist 3px scroll thumb
                Rectangle {
                    visible: paneScroll.contentHeight > paneScroll.height + 2
                    anchors.right: parent.right
                    anchors.rightMargin: settingsRoot.t3 ? 5 : 3
                    y: paneScroll.visibleArea.yPosition * paneScroll.height + 4
                    width: 3
                    height: Math.max(24, paneScroll.visibleArea.heightRatio * paneScroll.height - 8)
                    radius: 2
                    color: theme.dim
                    opacity: 0.45
                }

                // Fixed status/error note so confirmations stay visible on long tabs.
                Rectangle {
                    id: statusNote
                    objectName: "settingsStatusNote"
                    readonly property string message: backend.prefixError.length > 0 ? backend.prefixError : settingsRoot.systemApplyNote
                    readonly property bool isError: backend.prefixError.length > 0
                    visible: message.length > 0
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.bottomMargin: 10
                    height: noteText.implicitHeight + 12
                    radius: settingsRoot.panelRadius
                    color: settingsRoot.t3 ? theme.surfaceElevated : theme.surface
                    border.color: statusNote.isError ? theme.warningBorder : (settingsRoot.reui ? theme.border : theme.borderSubtle)
                    border.width: 1
                    z: 50

                    Text {
                        id: noteText
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.topMargin: 6
                        text: statusNote.message
                        textFormat: Text.PlainText
                        color: statusNote.isError ? theme.warning : theme.accent
                        font.family: theme.uiFontFamily
                        font.pixelSize: 11
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }
}

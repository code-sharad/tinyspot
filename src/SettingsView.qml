import QtQuick
import QtQuick.Layouts

// Settings mirrors Tinycast's macOS Settings window: a tinted sidebar with
// search and sectional navigation, a toolbar with history controls and title,
// and grouped cards on a quieter content pane.
FocusScope {
    id: settingsRoot
    objectName: "settingsView"
    focus: true

    Component.onCompleted: settingsRoot.forceActiveFocus()

    onSystemApplyNoteChanged: {
        if (systemApplyNote.length > 0)
            applyNoteTimer.restart()
        else
            applyNoteTimer.stop()
    }

    Timer {
        id: applyNoteTimer
        interval: 2400
        onTriggered: settingsRoot.systemApplyNote = ""
    }

    property int activeTab: 0
    // Compatibility/diagnostic radius consumed by existing checks; the actual
    // window radius follows the Tinycast palette default unless overridden.
    readonly property int cardRadius: Math.min(16, Math.max(0, theme.radius))
    readonly property int panelRadius: theme.radiusOverride >= 0
                                       ? Math.min(26, Math.max(0, theme.radius))
                                       : 26
    readonly property int sidebarWidth: 232
    readonly property int toolbarHeight: 52

    property string systemApplyNote: ""
    property string customPathError: ""
    property string fileRootError: ""
    property string sidebarQuery: ""

    readonly property var tabMeta: [
        { tab: 0, title: "Bookmarks", iconName: "bookmark", tintTop: "#4aa3ff", tintBottom: "#0b6bf5" },
        { tab: 4, title: "Search", iconName: "search", tintTop: "#ffad42", tintBottom: "#ff8600" },
        { tab: 1, title: "Appearance", iconName: "palette", tintTop: "#c96bf7", tintBottom: "#a235db" },
        { tab: 2, title: "General", iconName: "gear", tintTop: "#a9a9af", tintBottom: "#77777d" },
        { tab: 3, title: "Shortcuts", iconName: "keyboard", tintTop: "#8583ff", tintBottom: "#5451e0" }
    ]

    function matchesSidebar(label) {
        const q = sidebarQuery.trim().toLowerCase()
        return q.length === 0 || String(label).toLowerCase().indexOf(q) >= 0
    }

    function anySidebarMatch(labels) {
        for (let i = 0; i < labels.length; ++i) {
            if (matchesSidebar(labels[i]))
                return true
        }
        return false
    }

    function currentTabTitle() {
        for (let i = 0; i < tabMeta.length; ++i) {
            if (tabMeta[i].tab === activeTab)
                return tabMeta[i].title
        }
        return "Settings"
    }

    // ── Shared components ─────────────────────────────────────────────────

    component FocusRing: Rectangle {
        id: ringRoot
        property real baseRadius: 8
        property bool shown: parent ? parent.activeFocus : false
        anchors.fill: parent
        anchors.margins: -2
        radius: ringRoot.baseRadius + 2
        color: "transparent"
        border.width: 2
        border.color: theme.tinyAccent
        opacity: 0.55
        visible: ringRoot.shown
        z: 100
    }

    component ToggleSwitch: Item {
        id: swRoot
        property bool checked: false
        property string accessibleName: ""
        readonly property bool focusable: false
        signal toggled(bool next)

        implicitWidth: 32
        implicitHeight: 18
        activeFocusOnTab: false

        Rectangle {
            id: swTrack
            anchors.fill: parent
            radius: height / 2
            color: swRoot.checked ? theme.tinyAccent : theme.tinyControlHover
            border.color: swRoot.checked ? theme.tinyAccent : theme.tinyControlBorder
            border.width: 1

            Rectangle {
                width: 14
                height: 14
                radius: 7
                y: 2
                x: swRoot.checked ? swTrack.width - width - 2 : 2
                color: swRoot.checked ? "#ffffff" : theme.tinyTextSecondary
            }
        }

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }
    }

    component SettingRow: Rectangle {
        id: sRow
        property string title: ""
        property string description: ""
        property bool checked: false
        property bool interactiveToggle: true
        signal toggled(bool next)

        Layout.fillWidth: true
        implicitHeight: description.length > 0 ? 50 : 42
        radius: 9
        color: rowHover.hovered && sRow.interactiveToggle
               ? theme.tinySettingsRowHover
               : "transparent"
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

        FocusRing { baseRadius: 9 }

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
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 12

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 2

                Text {
                    Layout.fillWidth: true
                    text: sRow.title
                    textFormat: Text.PlainText
                    color: theme.tinyTextPrimary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    elide: Text.ElideRight
                }

                Text {
                    visible: sRow.description.length > 0
                    Layout.fillWidth: true
                    text: sRow.description
                    textFormat: Text.PlainText
                    color: theme.tinyTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 11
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

    component SettingsCard: Rectangle {
        id: cardRoot
        default property alias content: cardColumn.data

        Layout.fillWidth: true
        implicitHeight: cardColumn.implicitHeight
        radius: 10
        color: theme.tinySettingsCard
        border.color: theme.tinySettingsCardStroke
        border.width: 1
        clip: true

        ColumnLayout {
            id: cardColumn
            x: 0
            y: 0
            width: cardRoot.width
            spacing: 0
        }
    }

    component SettingsDivider: Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.leftMargin: 12
        color: theme.tinySettingsCardStroke
    }

    component SectionLabel: Text {
        property string label: ""
        text: label
        textFormat: Text.PlainText
        color: theme.tinyTextSecondary
        font.family: theme.uiFontFamily
        font.pixelSize: 13
        font.weight: Font.DemiBold
        Layout.topMargin: 12
        Layout.bottomMargin: 6
        Layout.leftMargin: 2
    }

    component ActionChip: Rectangle {
        id: chipRoot
        property string label: ""
        property string accessibleName: label
        property bool active: false
        property bool checkable: false
        signal clicked()

        implicitWidth: Math.max(32, chipTxt.implicitWidth + 20)
        implicitHeight: 26
        radius: 7
        color: chipRoot.active
               ? theme.tinyAccent
               : (chipHover.hovered ? theme.tinyControlHover : theme.tinySettingsControl)
        border.color: chipRoot.active ? theme.tinyAccent : theme.tinySettingsCardStroke
        border.width: 1
        activeFocusOnTab: true

        Accessible.role: chipRoot.checkable ? Accessible.RadioButton : Accessible.Button
        Accessible.name: chipRoot.accessibleName
        Accessible.checkable: chipRoot.checkable
        Accessible.checked: chipRoot.checkable ? chipRoot.active : false
        Accessible.focusable: true
        Accessible.onPressAction: chipRoot.clicked()

        Keys.onSpacePressed: chipRoot.clicked()
        Keys.onReturnPressed: chipRoot.clicked()
        Keys.onEnterPressed: chipRoot.clicked()

        FocusRing { baseRadius: 7 }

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
            color: chipRoot.active ? "#ffffff" : theme.tinyTextPrimary
            font.family: theme.uiFontFamily
            font.pixelSize: 12
            font.weight: chipRoot.active ? Font.DemiBold : Font.Medium
        }
    }

    component NavItem: Rectangle {
        id: navRoot
        property int tabIndex: 0
        property string iconName: "gear"
        property string label: ""
        property string tintTop: "#a9a9af"
        property string tintBottom: "#77777d"
        readonly property bool isCurrent: settingsRoot.activeTab === tabIndex

        function activate() {
            settingsRoot.activeTab = navRoot.tabIndex
            settingsRoot.systemApplyNote = ""
        }

        Layout.fillWidth: true
        Layout.preferredHeight: 32
        radius: 7
        color: navRoot.isCurrent
               ? theme.tinySettingsSidebarSelection
               : (navHover.hovered ? theme.tinySettingsRowHover : "transparent")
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

        FocusRing { baseRadius: 7 }

        HoverHandler {
            id: navHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            onTapped: navRoot.activate()
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            spacing: 8

            IconTile {
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20
                Layout.alignment: Qt.AlignVCenter
                diameter: 20
                cornerRatio: 0.25
                iconRatio: 0.60
                strokeWidth: 2.0
                iconName: navRoot.iconName
                tintTop: navRoot.tintTop
                tintBottom: navRoot.tintBottom
                iconColor: "#ffffff"
            }

            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: navRoot.label
                textFormat: Text.PlainText
                color: theme.tinyTextPrimary
                font.family: theme.uiFontFamily
                font.pixelSize: 13
                font.weight: navRoot.isCurrent ? Font.Medium : Font.Normal
                elide: Text.ElideRight
            }
        }
    }

    component SmallKeyCap: Rectangle {
        property string label: ""
        implicitWidth: Math.max(20, skTxt.implicitWidth + 10)
        implicitHeight: 20
        radius: 6
        color: "transparent"
        border.color: theme.tinyControlBorder
        border.width: 1

        Text {
            id: skTxt
            anchors.centerIn: parent
            text: parent.label
            textFormat: Text.PlainText
            color: theme.tinyTextSecondary
            font.family: theme.uiFontFamily
            font.pixelSize: 12
            font.weight: Font.Medium
        }
    }

    // ── Window surface: sidebar + content pane ────────────────────────────

    Rectangle {
        anchors.fill: parent
        radius: settingsRoot.panelRadius
        color: theme.tinySettingsBackground
    }

    // Sidebar background with rounded outer corners and a square inner edge.
    Rectangle {
        id: sidebarBg
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: settingsRoot.sidebarWidth
        radius: settingsRoot.panelRadius
        color: theme.tinySettingsSidebar
    }
    Rectangle {
        x: settingsRoot.sidebarWidth - 26
        y: 0
        width: 26
        height: 26
        color: theme.tinySettingsSidebar
    }
    Rectangle {
        x: settingsRoot.sidebarWidth - 26
        anchors.bottom: parent.bottom
        width: 26
        height: 26
        color: theme.tinySettingsSidebar
    }
    Rectangle {
        x: settingsRoot.sidebarWidth - 1
        y: 0
        width: 1
        height: parent.height
        color: theme.tinySettingsCardStroke
        opacity: 0.7
    }

    // ── Sidebar ───────────────────────────────────────────────────────────

    Item {
        id: sidebarSearch
        x: 10
        y: 11
        width: settingsRoot.sidebarWidth - 20
        height: 30

        Rectangle {
            anchors.fill: parent
            radius: 8
            color: theme.tinySettingsControl
            border.color: sidebarSearchInput.activeFocus ? theme.tinyAccent : theme.tinySettingsCardStroke
            border.width: 1
        }

        IconView {
            anchors.left: parent.left
            anchors.leftMargin: 9
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            color: theme.tinyTextSecondary
            size: 14
            strokeWidth: 1.7
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 30
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            visible: sidebarSearchInput.text.length === 0
            text: "Search"
            textFormat: Text.PlainText
            color: theme.tinyTextTertiary
            font.family: theme.uiFontFamily
            font.pixelSize: 13
        }

        TextInput {
            id: sidebarSearchInput
            objectName: "settingsSearchInput"
            focus: true
            activeFocusOnTab: true
            Accessible.name: "Search settings"
            anchors.left: parent.left
            anchors.leftMargin: 30
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            color: theme.tinyTextPrimary
            selectionColor: theme.tinyControlHover
            selectedTextColor: theme.tinyTextPrimary
            font.family: theme.uiFontFamily
            font.pixelSize: 13
            clip: true
            text: settingsRoot.sidebarQuery
            onTextEdited: settingsRoot.sidebarQuery = text
            Keys.onEscapePressed: {
                if (settingsRoot.sidebarQuery.length > 0) {
                    settingsRoot.sidebarQuery = ""
                    event.accepted = true
                }
            }
        }
    }

    ColumnLayout {
        anchors.left: parent.left
        anchors.top: sidebarSearch.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: 8
        anchors.topMargin: 12
        anchors.bottomMargin: 10
        width: settingsRoot.sidebarWidth - 16
        spacing: 2

        Text {
            visible: settingsRoot.anySidebarMatch(["Bookmarks", "Search"])
            text: "Launcher"
            textFormat: Text.PlainText
            color: theme.tinyTextTertiary
            font.family: theme.uiFontFamily
            font.pixelSize: 11
            font.weight: Font.DemiBold
            Layout.leftMargin: 8
            Layout.topMargin: 2
            Layout.bottomMargin: 2
        }

        NavItem {
            visible: settingsRoot.matchesSidebar("Bookmarks")
            tabIndex: 0
            iconName: "bookmark"
            label: "Bookmarks"
            tintTop: "#4aa3ff"
            tintBottom: "#0b6bf5"
        }
        NavItem {
            visible: settingsRoot.matchesSidebar("Search")
            tabIndex: 4
            iconName: "search"
            label: "Search"
            tintTop: "#ffad42"
            tintBottom: "#ff8600"
        }

        Text {
            visible: settingsRoot.anySidebarMatch(["Appearance", "General", "Shortcuts"])
            text: "General"
            textFormat: Text.PlainText
            color: theme.tinyTextTertiary
            font.family: theme.uiFontFamily
            font.pixelSize: 11
            font.weight: Font.DemiBold
            Layout.leftMargin: 8
            Layout.topMargin: 12
            Layout.bottomMargin: 2
        }

        NavItem {
            visible: settingsRoot.matchesSidebar("Appearance")
            tabIndex: 1
            iconName: "palette"
            label: "Appearance"
            tintTop: "#c96bf7"
            tintBottom: "#a235db"
        }
        NavItem {
            visible: settingsRoot.matchesSidebar("General")
            tabIndex: 2
            iconName: "gear"
            label: "General"
            tintTop: "#a9a9af"
            tintBottom: "#77777d"
        }
        NavItem {
            visible: settingsRoot.matchesSidebar("Shortcuts")
            tabIndex: 3
            iconName: "keyboard"
            label: "Shortcuts"
            tintTop: "#8583ff"
            tintBottom: "#5451e0"
        }

        Item { Layout.fillHeight: true }

        Rectangle {
            id: resetRow
            Layout.fillWidth: true
            Layout.preferredHeight: 32
            radius: 7
            color: resetHover.hovered || resetRow.activeFocus
                   ? theme.tinySettingsRowHover
                   : "transparent"
            activeFocusOnTab: true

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

            FocusRing { baseRadius: 7 }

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
                spacing: 8

                IconView {
                    name: "restore"
                    color: theme.tinyTextSecondary
                    size: 13
                    strokeWidth: 1.7
                }
                Text {
                    Layout.fillWidth: true
                    text: "Reset defaults"
                    textFormat: Text.PlainText
                    color: theme.tinyTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 12
                    elide: Text.ElideRight
                }
            }
        }
    }

    // ── Content toolbar ───────────────────────────────────────────────────

    Item {
        id: toolbar
        x: settingsRoot.sidebarWidth
        y: 0
        width: settingsRoot.width - settingsRoot.sidebarWidth
        height: settingsRoot.toolbarHeight
        z: 5

        Rectangle {
            id: backGroup
            x: 12
            y: 11
            width: 68
            height: 30
            radius: 15
            color: theme.tinySettingsControl
            border.color: theme.tinySettingsCardStroke
            border.width: 1

            Row {
                anchors.fill: parent

                Item {
                    width: 34
                    height: 30
                    activeFocusOnTab: true

                    IconView {
                        anchors.centerIn: parent
                        name: "chevron-left"
                        color: backHover.hovered ? theme.tinyTextPrimary : theme.tinyTextSecondary
                        size: 15
                        strokeWidth: 1.8
                    }

                    Accessible.role: Accessible.Button
                    Accessible.name: "Back to launcher"
                    Accessible.focusable: true
                    Accessible.onPressAction: backend.closeSettings()

                    Keys.onSpacePressed: backend.closeSettings()
                    Keys.onReturnPressed: backend.closeSettings()
                    Keys.onEnterPressed: backend.closeSettings()

                    FocusRing { baseRadius: 7 }

                    HoverHandler {
                        id: backHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        onTapped: backend.closeSettings()
                    }
                }

                Rectangle {
                    width: 1
                    height: 16
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.tinySettingsCardStroke
                }

                Item {
                    width: 33
                    height: 30

                    IconView {
                        anchors.centerIn: parent
                        name: "chevron-right"
                        color: theme.tinyTextTertiary
                        size: 15
                        strokeWidth: 1.8
                        opacity: 0.55
                    }
                }
            }
        }

        Text {
            x: backGroup.x + backGroup.width + 12
            anchors.verticalCenter: parent.verticalCenter
            text: settingsRoot.currentTabTitle()
            textFormat: Text.PlainText
            color: theme.tinyTextPrimary
            font.family: theme.uiFontFamily
            font.pixelSize: 16
            font.weight: Font.DemiBold
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: backend.fileCount + " files \u00B7 " + backend.bookmarkCount + " bookmarks"
                textFormat: Text.PlainText
                color: theme.tinyTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 11
            }

            Rectangle {
                id: escButton
                width: Math.max(34, escTxt.implicitWidth + 14)
                height: 24
                radius: 6
                color: escHover.hovered ? theme.tinySettingsRowHover : "transparent"
                border.color: theme.tinyControlBorder
                border.width: 1
                activeFocusOnTab: true

                Accessible.role: Accessible.Button
                Accessible.name: "Close settings"
                Accessible.focusable: true
                Accessible.onPressAction: backend.closeSettings()

                Keys.onSpacePressed: backend.closeSettings()
                Keys.onReturnPressed: backend.closeSettings()
                Keys.onEnterPressed: backend.closeSettings()

                FocusRing { baseRadius: 6 }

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
                    color: theme.tinyTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 11
                    font.weight: Font.Medium
                }
            }
        }
    }

    // ── Scrollable settings pane ──────────────────────────────────────────

    Item {
        id: contentArea
        x: settingsRoot.sidebarWidth
        y: settingsRoot.toolbarHeight
        width: settingsRoot.width - settingsRoot.sidebarWidth
        height: settingsRoot.height - settingsRoot.toolbarHeight

        Flickable {
            id: paneScroll
            objectName: "settingsScrollPane"
            anchors.fill: parent
            contentWidth: width
            contentHeight: paneCol.implicitHeight + 36
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: paneCol
                x: 20
                y: 8
                width: paneScroll.width - 40
                spacing: 0

                // ── TAB 0: BOOKMARKS ──────────────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 0
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    SectionLabel { label: "Bookmark Search"; Layout.topMargin: 0 }

                    SettingsCard {
                        SettingRow {
                            title: "Enable browser bookmarks"
                            description: "Search imported bookmarks from selected browsers"
                            checked: backend.bookmarksEnabled
                            onToggled: function(next) { backend.bookmarksEnabled = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Include in global search"
                            description: "Show matching bookmarks even without typing the prefix"
                            checked: backend.includeBookmarksInGlobalSearch
                            onToggled: function(next) { backend.includeBookmarksInGlobalSearch = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Open in source browser"
                            description: "Launch bookmarks in the browser they came from when installed"
                            checked: backend.openBookmarksInSourceBrowser
                            onToggled: function(next) { backend.openBookmarksInSourceBrowser = next }
                        }
                    }

                    SectionLabel { label: "Shortcut Prefix" }

                    SettingsCard {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 54
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2

                                Text {
                                    Layout.fillWidth: true
                                    text: "Shortcut prefix"
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "Type \"" + backend.bookmarkPrefix + "\" then Space, or \"" + backend.bookmarkPrefix + " docs\" to browse bookmarks"
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 12
                                    elide: Text.ElideRight
                                }
                            }

                            Rectangle {
                                Layout.preferredWidth: 72
                                Layout.preferredHeight: 28
                                radius: 7
                                color: theme.tinySettingsControl
                                border.color: prefixInput.activeFocus ? theme.tinyAccent : theme.tinySettingsCardStroke
                                border.width: 1

                                FocusRing {
                                    shown: prefixInput.activeFocus
                                    baseRadius: 7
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
                                    color: theme.tinyTextPrimary
                                    selectionColor: theme.tinyControlHover
                                    selectedTextColor: theme.tinyTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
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

                        SettingsDivider {}

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 6

                            Text {
                                text: "Presets:"
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }
                            ActionChip { label: "br"; checkable: true; active: backend.bookmarkPrefix === "br"; onClicked: backend.bookmarkPrefix = "br" }
                            ActionChip { label: "b"; checkable: true; active: backend.bookmarkPrefix === "b"; onClicked: backend.bookmarkPrefix = "b" }
                            ActionChip { label: "bm"; checkable: true; active: backend.bookmarkPrefix === "bm"; onClicked: backend.bookmarkPrefix = "bm" }
                            ActionChip { label: "k"; checkable: true; active: backend.bookmarkPrefix === "k"; onClicked: backend.bookmarkPrefix = "k" }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 12
                        Layout.bottomMargin: 6
                        spacing: 8

                        Text {
                            text: "Browsers to Import"
                            textFormat: Text.PlainText
                            color: theme.tinyTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            Layout.leftMargin: 2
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

                    SettingsCard {
                        Item {
                            visible: backend.bookmarkSources.length === 0
                            Layout.fillWidth: true
                            implicitHeight: 58

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "No supported browsers found on this OS"
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "Install Brave, Chrome, Chromium, Firefox, or Zen and click Rescan"
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 12
                                }
                            }
                        }

                        Repeater {
                            model: backend.bookmarkSources

                            delegate: Rectangle {
                                id: browserRow
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                implicitHeight: 54
                                radius: 9
                                color: bHover.hovered ? theme.tinySettingsRowHover : "transparent"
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

                                FocusRing { baseRadius: 9 }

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

                                    Item {
                                        Layout.preferredWidth: 20
                                        Layout.preferredHeight: 20
                                        Layout.alignment: Qt.AlignVCenter

                                        IconTile {
                                            anchors.fill: parent
                                            visible: !(bIconImg.visible)
                                            diameter: 20
                                            cornerRatio: 0.25
                                            iconRatio: 0.65
                                            strokeWidth: 1.7
                                            iconName: "globe"
                                            iconColor: theme.tinyTextPrimary
                                            borderWidth: 0
                                            borderColor: "transparent"
                                            tintTop: modelData.enabled && modelData.detected
                                                     ? theme.tinyAccent
                                                     : theme.tinyControlSurface
                                            tintBottom: modelData.enabled && modelData.detected
                                                        ? theme.tinyAccent
                                                        : theme.tinyControlSurface
                                        }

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
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 2

                                        Text {
                                            text: modelData.displayName
                                            textFormat: Text.PlainText
                                            color: theme.tinyTextPrimary
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: {
                                                if (modelData.lastError && modelData.lastError.length > 0)
                                                    return modelData.lastError
                                                if (!modelData.detected)
                                                    return "Installed \u00B7 no bookmarks file found yet"
                                                if (!modelData.enabled)
                                                    return "Detected (" + modelData.profileCount + " profile" + (modelData.profileCount === 1 ? "" : "s") + ") \u00B7 import disabled"
                                                return modelData.bookmarkCount + " bookmarks \u00B7 " + modelData.profileCount + " profile" + (modelData.profileCount === 1 ? "" : "s")
                                            }
                                            textFormat: Text.PlainText
                                            color: (modelData.lastError && modelData.lastError.length > 0)
                                                   ? theme.warning
                                                   : theme.tinyTextSecondary
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 12
                                            elide: Text.ElideRight
                                        }
                                    }

                                    ToggleSwitch {
                                        checked: modelData.enabled === true
                                        accessibleName: modelData.displayName
                                        onToggled: function(next) { backend.setBrowserEnabled(modelData.id, next) }
                                    }
                                }

                                Rectangle {
                                    visible: browserRow.index < backend.bookmarkSources.length - 1
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.leftMargin: 12
                                    height: 1
                                    color: theme.tinySettingsCardStroke
                                }
                            }
                        }
                    }

                    SectionLabel { label: "Custom Bookmark Paths" }

                    SettingsCard {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.topMargin: 10
                            Layout.bottomMargin: 6
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 28
                                radius: 7
                                color: theme.tinySettingsControl
                                border.color: customPathInput.activeFocus ? theme.tinyAccent : theme.tinySettingsCardStroke
                                border.width: 1

                                FocusRing {
                                    shown: customPathInput.activeFocus
                                    baseRadius: 7
                                }

                                TextInput {
                                    id: customPathInput
                                    activeFocusOnTab: true
                                    Accessible.name: "Custom bookmark path"
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: theme.tinyTextPrimary
                                    selectionColor: theme.tinyControlHover
                                    selectedTextColor: theme.tinyTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    clip: true

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: customPathInput.text.length === 0
                                        text: "~/.config/my-browser or /path/to/Bookmarks"
                                        textFormat: Text.PlainText
                                        color: theme.tinyTextTertiary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 12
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
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.bottomMargin: 4
                            text: settingsRoot.customPathError
                            textFormat: Text.PlainText
                            color: theme.warning
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        Repeater {
                            model: backend.customBookmarkPaths
                            delegate: RowLayout {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: 12
                                Layout.rightMargin: 12
                                Layout.topMargin: 4
                                Layout.bottomMargin: 4
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextSecondary
                                    font.family: theme.monoFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }

                                ActionChip {
                                    label: "Remove"
                                    accessibleName: "Remove " + modelData
                                    onClicked: backend.removeCustomBookmarkPath(modelData)
                                }
                            }
                        }

                        Item { Layout.preferredHeight: 6; Layout.fillWidth: true }
                    }
                }

                // ── TAB 1: APPEARANCE ─────────────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 1
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.bottomMargin: 6
                        spacing: 8

                        Text {
                            text: "Theme"
                            textFormat: Text.PlainText
                            color: theme.tinyTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            Layout.leftMargin: 2
                        }

                        Item { Layout.fillWidth: true }

                        Item {
                            id: applyDeskLink
                            visible: theme.activeThemeId.startsWith("omarchy:")
                            Layout.preferredWidth: applyDeskRow.implicitWidth
                            Layout.preferredHeight: 22
                            activeFocusOnTab: visible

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

                            FocusRing { baseRadius: 6 }

                            HoverHandler {
                                id: applyDeskHover
                                cursorShape: Qt.PointingHandCursor
                            }
                            TapHandler {
                                onTapped: applyDeskLink.activate()
                            }

                            Row {
                                id: applyDeskRow
                                anchors.centerIn: parent
                                spacing: 4

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "Apply to desktop"
                                    textFormat: Text.PlainText
                                    color: applyDeskHover.hovered ? theme.tinyTextPrimary : theme.tinyAccent
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                            }
                        }
                    }

                    SettingsCard {
                        GridLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 8
                            Layout.rightMargin: 8
                            Layout.topMargin: 8
                            Layout.bottomMargin: 8
                            columns: 2
                            columnSpacing: 4
                            rowSpacing: 2

                            Repeater {
                                model: theme.availableThemes

                                delegate: Rectangle {
                                    id: themeTile
                                    required property var modelData
                                    readonly property bool selected: theme.activeThemeId === modelData.id

                                    function choose() {
                                        backend.themeId = modelData.id
                                        settingsRoot.systemApplyNote = ""
                                    }

                                    Layout.fillWidth: true
                                    implicitHeight: 36
                                    radius: 8
                                    color: selected
                                           ? theme.tinySelection
                                           : (tHover.hovered ? theme.tinyHover : "transparent")
                                    activeFocusOnTab: true

                                    Accessible.role: Accessible.RadioButton
                                    Accessible.name: modelData.name
                                    Accessible.checkable: true
                                    Accessible.checked: selected
                                    Accessible.focusable: true
                                    Accessible.onPressAction: themeTile.choose()

                                    Keys.onSpacePressed: themeTile.choose()
                                    Keys.onReturnPressed: themeTile.choose()
                                    Keys.onEnterPressed: themeTile.choose()

                                    FocusRing { baseRadius: 8 }

                                    HoverHandler {
                                        id: tHover
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                    TapHandler {
                                        onTapped: themeTile.choose()
                                    }

                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 8

                                        Row {
                                            Layout.alignment: Qt.AlignVCenter
                                            spacing: 2
                                            Rectangle { width: 10; height: 10; radius: 5; color: modelData.bg; border.color: theme.tinyControlBorder; border.width: 1 }
                                            Rectangle { width: 10; height: 10; radius: 5; color: modelData.accent }
                                            Rectangle { width: 10; height: 10; radius: 5; color: modelData.fg }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            text: modelData.name
                                            textFormat: Text.PlainText
                                            color: theme.tinyTextPrimary
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 13
                                            font.weight: selected ? Font.Medium : Font.Normal
                                            elide: Text.ElideRight
                                        }

                                        IconView {
                                            visible: selected
                                            Layout.alignment: Qt.AlignVCenter
                                            name: "check"
                                            color: theme.tinyAccent
                                            size: 13
                                            strokeWidth: 1.9
                                        }
                                    }
                                }
                            }
                        }
                    }

                    SectionLabel { label: "Corner Radius" }

                    SettingsCard {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 6

                            Text {
                                text: "Window corner radius"
                                textFormat: Text.PlainText
                                color: theme.tinyTextPrimary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 13
                                font.weight: Font.Medium
                                Layout.fillWidth: true
                            }

                            ActionChip { label: "Auto"; checkable: true; active: backend.cornerRadiusOverride < 0; onClicked: backend.cornerRadiusOverride = -1 }
                            ActionChip { label: "0"; checkable: true; active: backend.cornerRadiusOverride === 0; onClicked: backend.cornerRadiusOverride = 0 }
                            ActionChip { label: "4"; checkable: true; active: backend.cornerRadiusOverride === 4; onClicked: backend.cornerRadiusOverride = 4 }
                            ActionChip { label: "8"; checkable: true; active: backend.cornerRadiusOverride === 8; onClicked: backend.cornerRadiusOverride = 8 }
                            ActionChip { label: "12"; checkable: true; active: backend.cornerRadiusOverride === 12; onClicked: backend.cornerRadiusOverride = 12 }
                            ActionChip { label: "16"; checkable: true; active: backend.cornerRadiusOverride === 16; onClicked: backend.cornerRadiusOverride = 16 }
                        }
                    }

                    SectionLabel { label: "Display" }

                    SettingsCard {
                        SettingRow {
                            title: "Compact rows"
                            description: "Tighter row spacing to fit more results at once"
                            checked: backend.compactRows
                            onToggled: function(next) { backend.compactRows = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Show icons"
                            description: "Display application icons and monochrome glyphs"
                            checked: backend.showIcons
                            onToggled: function(next) { backend.showIcons = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Show section headers"
                            description: "Group empty-query results into Worktrees, Windows, Apps"
                            checked: backend.showSectionHeaders
                            onToggled: function(next) { backend.showSectionHeaders = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Show footer strip"
                            description: "Show the bottom bar with the Options menu"
                            checked: backend.showFooterStrip
                            onToggled: function(next) { backend.showFooterStrip = next }
                        }
                    }
                }

                // ── TAB 2: GENERAL ────────────────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 2
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    SectionLabel { label: "Welcome Guide"; Layout.topMargin: 0 }

                    SettingsCard {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 58
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 12

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 2

                                Text {
                                    Layout.fillWidth: true
                                    text: "Welcome Guide"
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "Explore TinySpot's features and shortcuts again"
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            ActionChip {
                                objectName: "showWelcomeButton"
                                label: "Show Again"
                                accessibleName: "Show the Welcome Guide again"
                                onClicked: backend.openOnboarding()
                            }
                        }
                    }

                    SectionLabel { label: "Enabled Sources" }

                    SettingsCard {
                        SettingRow {
                            title: "Applications"
                            description: "Show installed desktop applications"
                            checked: backend.showApps
                            onToggled: function(next) { backend.showApps = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Open windows"
                            description: "Track and focus live Hyprland windows"
                            checked: backend.showWindows
                            onToggled: function(next) { backend.showWindows = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "System controls"
                            description: "Allowlisted Omarchy commands (Night Light, DND, Capture, Restart)"
                            checked: backend.showSystemControls
                            onToggled: function(next) { backend.showSystemControls = next }
                        }
                    }

                    SectionLabel { label: "Adaptive Ranking" }

                    SettingsCard {
                        SettingRow {
                            title: "Learn from usage"
                            description: "Boost frequently and recently used items locally (opaque IDs only)"
                            checked: backend.adaptiveRankingEnabled
                            onToggled: function(next) { backend.adaptiveRankingEnabled = next }
                        }
                        SettingsDivider {}
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 10

                            Text {
                                Layout.fillWidth: true
                                text: "Stored usage items: " + backend.usageItemCount
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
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

                    SectionLabel { label: "Behavior" }

                    SettingsCard {
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.topMargin: 10
                            Layout.bottomMargin: 10
                            spacing: 8

                            Text {
                                text: "Max default results"
                                textFormat: Text.PlainText
                                color: theme.tinyTextPrimary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 13
                                font.weight: Font.Medium
                            }

                            RowLayout {
                                spacing: 6
                                ActionChip { label: "8"; checkable: true; active: backend.maxVisibleResults === 8; onClicked: backend.maxVisibleResults = 8 }
                                ActionChip { label: "12"; checkable: true; active: backend.maxVisibleResults === 12; onClicked: backend.maxVisibleResults = 12 }
                                ActionChip { label: "20"; checkable: true; active: backend.maxVisibleResults === 20; onClicked: backend.maxVisibleResults = 20 }
                                ActionChip { label: "30"; checkable: true; active: backend.maxVisibleResults === 30; onClicked: backend.maxVisibleResults = 30 }
                                ActionChip { label: "50"; checkable: true; active: backend.maxVisibleResults === 50; onClicked: backend.maxVisibleResults = 50 }
                            }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Clear query on open"
                            description: "Start with a fresh search input each time you toggle"
                            checked: backend.clearQueryOnOpen
                            onToggled: function(next) { backend.clearQueryOnOpen = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Restore focus on cancel"
                            description: "Return focus to your prior window when pressing Esc"
                            checked: backend.restoreFocusOnCancel
                            onToggled: function(next) { backend.restoreFocusOnCancel = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Dismiss on blur"
                            description: "Hide the palette automatically when keyboard focus leaves"
                            checked: backend.closeOnBlur
                            onToggled: function(next) { backend.closeOnBlur = next }
                        }
                    }
                }

                // ── TAB 3: SHORTCUTS & INFO ───────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 3
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    SectionLabel { label: "Keyboard Shortcuts"; Layout.topMargin: 0 }

                    SettingsCard {
                        Repeater {
                            model: [
                                { keys: "Alt+Space", desc: "Toggle launcher (Super+Space stays Omarchy menu)" },
                                { keys: backend.filePrefix + " Space <q>", desc: "Search indexed local files" },
                                { keys: backend.emojiPrefix + " Space <q>", desc: "Open emoji picker grid with labels" },
                                { keys: backend.clipboardPrefix + " Space <q>", desc: "Browse Omarchy clipboard history (opt-in)" },
                                { keys: backend.bookmarkPrefix + " Space <q>", desc: "Search imported browser bookmarks" },
                                { keys: backend.googleSearchPrefix + " Space <q>", desc: "Search Google with live suggestions (opt-in)" },
                                { keys: "= <expr>", desc: "Evaluate math, percentages, bases, or units" },
                                { keys: "Ctrl+K", desc: "Open actions menu for selected item" },
                                { keys: "Ctrl+,", desc: "Open or close Settings" },
                                { keys: "Ctrl+Shift+P", desc: "Toggle preview pane in file or clipboard search" },
                                { keys: "Ctrl+U", desc: "Clear current query" },
                                { keys: "Ctrl+Bksp", desc: "Delete preceding word" },
                                { keys: "Ctrl+N / P", desc: "Move selection down / up" },
                                { keys: "Alt+Down", desc: "Open emoji category picker in emoji mode" },
                                { keys: "Esc", desc: "Clear query, go back, or close palette" }
                            ]

                            delegate: Rectangle {
                                id: shortcutRow
                                required property var modelData
                                required property int index
                                Layout.fillWidth: true
                                implicitHeight: 42
                                color: "transparent"

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    spacing: 10

                                    Text {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        text: shortcutRow.modelData.desc
                                        textFormat: Text.PlainText
                                        color: theme.tinyTextPrimary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 13
                                        elide: Text.ElideRight
                                    }

                                    SmallKeyCap { label: shortcutRow.modelData.keys }
                                }

                                Rectangle {
                                    visible: shortcutRow.index < 13
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.leftMargin: 12
                                    height: 1
                                    color: theme.tinySettingsCardStroke
                                }
                            }
                        }
                    }

                    SectionLabel { label: "Diagnostics" }

                    SettingsCard {
                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.topMargin: 12
                            Layout.bottomMargin: 12
                            spacing: 5

                            Text {
                                text: "Renderer: " + backend.backendName + " \u00B7 layer-shell: " + (backend.layerShell ? "active" : "inactive")
                                textFormat: Text.PlainText
                                color: theme.tinyTextPrimary
                                font.family: theme.monoFontFamily
                                font.pixelSize: 12
                            }
                            Text {
                                text: "Theme: " + theme.activeThemeName + " \u00B7 radius: " + settingsRoot.cardRadius + "px"
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.monoFontFamily
                                font.pixelSize: 12
                            }
                            Text {
                                Layout.fillWidth: true
                                text: "Config: " + backend.settingsConfigPath
                                textFormat: Text.PlainText
                                color: theme.tinyTextTertiary
                                font.family: theme.monoFontFamily
                                font.pixelSize: 11
                                elide: Text.ElideMiddle
                            }
                        }
                    }
                }

                // ── TAB 4: SEARCH ─────────────────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 4
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    SectionLabel { label: "Calculator"; Layout.topMargin: 0 }

                    SettingsCard {
                        SettingRow {
                            title: "Inline calculator"
                            description: "Evaluate arithmetic, percentages, bases, and unit conversions"
                            checked: backend.calculatorEnabled
                            onToggled: function(next) { backend.calculatorEnabled = next }
                        }
                    }

                    SectionLabel { label: "Emoji Picker" }

                    SettingsCard {
                        SettingRow {
                            title: "Enable emoji picker"
                            description: "Browse and copy emojis in a labeled grid layout"
                            checked: backend.emojiEnabled
                            onToggled: function(next) { backend.emojiEnabled = next }
                        }
                        SettingsDivider {}
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 6

                            Text {
                                text: "Prefix"
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }
                            ActionChip { label: "em"; checkable: true; active: backend.emojiPrefix === "em"; onClicked: backend.emojiPrefix = "em" }
                            ActionChip { label: "e"; checkable: true; active: backend.emojiPrefix === "e"; onClicked: backend.emojiPrefix = "e" }
                            ActionChip { label: ":"; checkable: true; active: backend.emojiPrefix === ":"; onClicked: backend.emojiPrefix = ":" }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 12
                        Layout.bottomMargin: 6
                        spacing: 8

                        Text {
                            text: "File Search"
                            textFormat: Text.PlainText
                            color: theme.tinyTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            Layout.leftMargin: 2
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

                    SettingsCard {
                        SettingRow {
                            title: "Enable file search"
                            description: "Index filenames asynchronously using a compact memory arena"
                            checked: backend.fileSearchEnabled
                            onToggled: function(next) { backend.fileSearchEnabled = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Include files in global search"
                            description: "Show matching files when typing 2+ characters without prefix"
                            checked: backend.includeFilesInGlobalSearch
                            onToggled: function(next) { backend.includeFilesInGlobalSearch = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Show previews"
                            description: "Expand dedicated file and clipboard search with a preview pane (Ctrl+Shift+P)"
                            checked: backend.filePreviewEnabled
                            onToggled: function(next) { backend.filePreviewEnabled = next }
                        }
                        SettingsDivider {}

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 6

                            Text {
                                text: "Prefix"
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }
                            ActionChip { label: "f"; checkable: true; active: backend.filePrefix === "f"; onClicked: backend.filePrefix = "f" }
                            ActionChip { label: "file"; checkable: true; active: backend.filePrefix === "file"; onClicked: backend.filePrefix = "file" }
                            ActionChip { label: "fd"; checkable: true; active: backend.filePrefix === "fd"; onClicked: backend.filePrefix = "fd" }
                        }

                        SettingsDivider {}

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.topMargin: 10
                            Layout.bottomMargin: 6
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 28
                                radius: 7
                                color: theme.tinySettingsControl
                                border.color: fileRootInput.activeFocus ? theme.tinyAccent : theme.tinySettingsCardStroke
                                border.width: 1

                                FocusRing {
                                    shown: fileRootInput.activeFocus
                                    baseRadius: 7
                                }

                                TextInput {
                                    id: fileRootInput
                                    activeFocusOnTab: true
                                    Accessible.name: "File search root path"
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: theme.tinyTextPrimary
                                    selectionColor: theme.tinyControlHover
                                    selectedTextColor: theme.tinyTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    clip: true

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: fileRootInput.text.length === 0
                                        text: "~/Work or /absolute/folder"
                                        textFormat: Text.PlainText
                                        color: theme.tinyTextTertiary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 12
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
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.bottomMargin: 4
                            text: settingsRoot.fileRootError
                            textFormat: Text.PlainText
                            color: theme.warning
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        Repeater {
                            model: backend.effectiveFileRoots
                            delegate: RowLayout {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.leftMargin: 12
                                Layout.rightMargin: 12
                                Layout.topMargin: 4
                                Layout.bottomMargin: 4
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData
                                    textFormat: Text.PlainText
                                    color: theme.tinyTextSecondary
                                    font.family: theme.monoFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }

                                ActionChip {
                                    label: "Remove"
                                    accessibleName: "Remove " + modelData
                                    onClicked: backend.removeFileSearchRoot(modelData)
                                }
                            }
                        }

                        Item { Layout.preferredHeight: 6; Layout.fillWidth: true }
                    }

                    SectionLabel { label: "Clipboard History (Opt-In)" }

                    SettingsCard {
                        SettingRow {
                            title: "Enable clipboard search"
                            description: "Reads Omarchy's local clipboard-history.json on demand; never logs contents"
                            checked: backend.clipboardEnabled
                            onToggled: function(next) { backend.clipboardEnabled = next }
                        }
                        SettingsDivider {}
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 6

                            Text {
                                text: "Prefix"
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }
                            ActionChip { label: "cb"; checkable: true; active: backend.clipboardPrefix === "cb"; onClicked: backend.clipboardPrefix = "cb" }
                            ActionChip { label: "clip"; checkable: true; active: backend.clipboardPrefix === "clip"; onClicked: backend.clipboardPrefix = "clip" }
                            ActionChip { label: "v"; checkable: true; active: backend.clipboardPrefix === "v"; onClicked: backend.clipboardPrefix = "v" }
                        }
                    }

                    SectionLabel { label: "Google Search (Opt-In)" }

                    SettingsCard {
                        SettingRow {
                            title: "Enable Google search"
                            description: "Type prefix + query to open google.com in your default browser; off by default"
                            checked: backend.googleSearchEnabled
                            onToggled: function(next) { backend.googleSearchEnabled = next }
                        }
                        SettingsDivider {}
                        SettingRow {
                            title: "Show live suggestions"
                            description: "Fetches Google autocomplete as you type; sends the typed query to Google"
                            checked: backend.googleSuggestionsEnabled
                            onToggled: function(next) { backend.googleSuggestionsEnabled = next }
                        }
                        SettingsDivider {}
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            spacing: 6

                            Text {
                                text: "Prefix"
                                textFormat: Text.PlainText
                                color: theme.tinyTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }
                            ActionChip { label: "gg"; checkable: true; active: backend.googleSearchPrefix === "gg"; onClicked: backend.googleSearchPrefix = "gg" }
                            ActionChip { label: "g"; checkable: true; active: backend.googleSearchPrefix === "g"; onClicked: backend.googleSearchPrefix = "g" }
                            ActionChip { label: "google"; checkable: true; active: backend.googleSearchPrefix === "google"; onClicked: backend.googleSearchPrefix = "google" }
                        }
                    }
                }
            }
        }

        // Thin overlay scroll thumb for the settings pane.
        ScrollThumb {
            id: settingsScrollThumb
            objectName: "settingsScrollThumb"
            flickable: paneScroll
            topOffset: paneScroll.y
            trackInset: 4
            anchors.right: parent.right
            anchors.rightMargin: 3
            width: 6
            color: theme.tinyTextPrimary
            opacity: 0.30
            visible: hasOverflow
        }

        // Fixed status/error note so confirmations stay visible on long tabs.
        Rectangle {
            id: statusNote
            objectName: "settingsStatusNote"
            readonly property string message: backend.prefixError.length > 0
                                               ? backend.prefixError
                                               : (backend.settingsSaveError.length > 0
                                                  ? backend.settingsSaveError
                                                  : settingsRoot.systemApplyNote)
            readonly property bool isError: backend.prefixError.length > 0
                                            || backend.settingsSaveError.length > 0
            visible: message.length > 0
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.bottomMargin: 10
            height: noteText.implicitHeight + 14
            radius: 10
            color: theme.tinySettingsCard
            border.color: statusNote.isError ? theme.warningBorder : theme.tinySettingsCardStroke
            border.width: 1
            z: 50

            Text {
                id: noteText
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                anchors.topMargin: 7
                text: statusNote.message
                textFormat: Text.PlainText
                color: statusNote.isError ? theme.warning : theme.tinyAccent
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
                wrapMode: Text.Wrap
            }
        }
    }
}

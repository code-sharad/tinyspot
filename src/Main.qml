import QtQuick
import QtQuick.Layouts

Window {
    id: root
    width: 680
    height: 520
    visible: false
    color: "transparent"
    title: "Omarchy Launcher"
    flags: Qt.FramelessWindowHint | Qt.Window

    // Every theme uses the T3 Code layout/geometry profile; themes only swap the
    // color tokens from Theme. (The old ReUI/legacy layout forks are no longer selected.)
    readonly property bool reui: true
    readonly property bool t3: true
    readonly property int cardRadius: t3
        ? (theme.radiusOverride >= 0 ? Math.min(16, theme.radiusOverride) : 12)
        : (reui
            ? (theme.radiusOverride >= 0 ? Math.min(16, theme.radiusOverride) : 14)
            : (theme.radius > 0 ? Math.min(16, theme.radius) : 12))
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
    // T3 selected/hover bars are 40px tall so a 24px action pill has 8px padding
    // top, bottom and right, nesting pill radius 6 inside bar radius 14 (14 - 8 = 6).
    readonly property int rowBarHeight: t3
        ? (backend.compactRows ? 36 : 40)
        : (backend.compactRows ? 32 : (reui ? 36 : 38))
    readonly property int rowHeight: t3 ? rowBarHeight + 4 : rowBarHeight

    // T3 Code keeps navigation labels in sentence case instead of tracked caps.
    function sectionTitle(label) {
        if (!root.t3 || !label)
            return label
        const lower = String(label).toLowerCase()
        return lower.charAt(0).toUpperCase() + lower.slice(1)
    }
    readonly property Gradient legacyCardGradient: Gradient {
        GradientStop { position: 0.0; color: theme.background }
        GradientStop { position: 1.0; color: theme.backgroundBottom }
    }
    readonly property var emojiCategoryTabs: {
        const tabs = []
        if (backend.frequentEmojis.length > 0) {
            tabs.push({
                id: "Frequent",
                title: "Frequently used",
                icon: "\u{F02DA}",
                count: backend.frequentEmojis.length
            })
        }
        const cats = backend.emojiCategories
        for (let i = 0; i < cats.length; ++i)
            tabs.push(cats[i])
        return tabs
    }

    function focusSearch() {
        if (backend.settingsOpen)
            return
        searchInput.forceActiveFocus()
        searchInput.cursorPosition = searchInput.text.length
    }

    function focusSettings() {
        if (!backend.settingsOpen)
            return
        const view = settingsLoader.item as Item
        if (view) {
            view.forceActiveFocus()
        } else {
            Qt.callLater(root.focusSettings)
        }
    }

    Connections {
        target: backend
        function onSettingsOpenChanged() {
            if (backend.settingsOpen)
                Qt.callLater(root.focusSettings)
            else
                root.focusSearch()
        }
    }

    function primaryVerbLabel() {
        if (backend.actionsOpen)
            return "run"
        if (backend.resultCount > 0 && backend.selectedEntryVerb.length > 0)
            return backend.selectedEntryVerb.toLowerCase()
        return "open"
    }

    Shortcut {
        sequence: "Ctrl+K"
        enabled: !backend.settingsOpen
        onActivated: {
            backend.markKeyEventStart()
            backend.toggleActions()
            root.focusSearch()
        }
    }

    Shortcut {
        sequence: "Ctrl+,"
        onActivated: {
            backend.toggleSettings()
        }
    }

    Shortcut {
        sequence: "Escape"
        onActivated: backend.pressEscape()
    }

    Shortcut {
        sequence: "Ctrl+U"
        enabled: !backend.settingsOpen
        onActivated: {
            backend.markKeyEventStart()
            backend.clearActiveQuery()
            root.focusSearch()
        }
    }

    // Recessed keycap used in the footer bar and action shortcuts.
    component KeyCap: Rectangle {
        property string label: ""
        property bool lifted: false
        implicitWidth: root.reui ? Math.max(20, capText.implicitWidth + 12) : Math.max(22, capText.implicitWidth + 10)
        implicitHeight: root.reui ? 20 : 22
        radius: root.keyRadius
        color: lifted ? (root.reui ? theme.background : theme.pill) : theme.keycap
        border.color: lifted ? (root.reui ? theme.border : theme.pillBorder) : theme.keycapBorder
        border.width: 1

        Text {
            id: capText
            anchors.centerIn: parent
            text: parent.label
            textFormat: Text.PlainText
            color: parent.lifted ? theme.foregroundBright : theme.muted
            font.family: root.reui ? theme.uiFontFamily : theme.monoFontFamily
            font.pixelSize: root.reui ? 11 : 10
            font.weight: Font.Medium
        }
    }

    // ReUI double-hairline frame: muted outer gutter + white inner panel.
    // Other themes retain the smoked-graphite monolithic shell.
    Rectangle {
        id: card
        anchors.fill: parent
        radius: root.cardRadius
        border.color: theme.border
        border.width: 1
        color: root.t3 ? theme.background : (root.reui ? theme.frame : "transparent")
        gradient: root.reui ? null : root.legacyCardGradient
    }

    // ReUI double-hairline frame; T3 Code Dark uses one clean surface.
    Rectangle {
        id: innerPanel
        visible: root.reui && !root.t3
        anchors.fill: parent
        anchors.margins: 2
        radius: root.cardRadius
        color: theme.background
        border.color: theme.border
        border.width: 1
    }

        ColumnLayout {
            visible: !backend.settingsOpen
            anchors.fill: parent
            anchors.margins: root.reui && !root.t3 ? 3 : 1
            spacing: 0

            // ── Search Header (minimalist monochrome, generous breathing room) ──
            Item {
                id: header
                Layout.fillWidth: true
                Layout.preferredHeight: root.t3 ? 60 : 56

                // ReUI focus ring (3px at 50% ring color) behind the command input shell.
                // T3 Code Dark keeps the search surface borderless.
                Rectangle {
                    id: searchRing
                    visible: root.reui && !root.t3 && searchInput.activeFocus
                    anchors.fill: searchBox
                    anchors.margins: -3
                    radius: searchBox.radius + 3
                    color: "transparent"
                    border.width: 3
                    border.color: theme.ring
                    opacity: 0.5
                }

                // ReUI input/command shell: 1px hairline, 10px radius, focused border -> ring color.
                // T3 Code Dark has no inner box: the whole header row is the input row.
                Rectangle {
                    id: searchBox
                    visible: root.reui && !root.t3
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: 12
                    anchors.rightMargin: 12
                    anchors.topMargin: root.t3 ? 12 : 10
                    anchors.bottomMargin: root.t3 ? 12 : 10
                    radius: root.t3 ? 12 : root.controlRadius
                    color: root.t3 ? theme.surface : theme.background
                    border.width: root.t3 ? 0 : 1
                    border.color: searchInput.activeFocus
                                  ? theme.ring
                                  : theme.border
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: root.t3 ? 24 : (root.reui ? 22 : 18)
                    anchors.rightMargin: root.t3 ? 24 : (root.reui ? 20 : 16)
                    spacing: root.t3 ? 10 : (root.reui ? 8 : 12)

                    // Subtle search or active mode glyph
                    Text {
                        visible: !backend.actionsOpen
                        text: backend.bookmarkMode ? "\u{F00C0}"
                              : (backend.fileMode ? "\u{F024B}"
                                 : (backend.clipboardMode ? "\u{F0147}"
                                    : (backend.emojiMode ? "\u{F01F5}" : "\u{F0349}")))
                        textFormat: Text.PlainText
                        color: (backend.bookmarkMode || backend.fileMode || backend.clipboardMode || backend.emojiMode || backend.googleMode)
                               ? theme.accent
                               : (root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim))
                        font.family: root.reui ? theme.uiFontFamily : theme.monoFontFamily
                        font.pixelSize: root.t3 ? 17 : (root.reui ? 16 : 17)
                        Layout.alignment: Qt.AlignVCenter
                    }

                    // Quiet monochrome breadcrumb in action mode
                    RowLayout {
                        visible: backend.actionsOpen
                        Layout.alignment: Qt.AlignVCenter
                        Layout.maximumWidth: 230
                        spacing: 7

                        Item {
                            Layout.preferredWidth: 18
                            Layout.preferredHeight: 18
                            Layout.alignment: Qt.AlignVCenter

                            Image {
                                id: crumbIconImg
                                anchors.fill: parent
                                visible: backend.selectedEntryIconUrl.length > 0 && status === Image.Ready
                                source: backend.selectedEntryIconUrl
                                sourceSize: Qt.size(36, 36)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                cache: true
                            }

                            Text {
                                anchors.centerIn: parent
                                visible: !crumbIconImg.visible
                                text: backend.selectedEntryIcon
                                textFormat: Text.PlainText
                                color: theme.muted
                                font.family: theme.monoFontFamily
                                font.pixelSize: 15
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: backend.selectedEntryTitle
                            textFormat: Text.PlainText
                            color: theme.foregroundBright
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                        }

                        Text {
                            text: "\u{F0142}"
                            textFormat: Text.PlainText
                            color: theme.dim
                            font.family: theme.monoFontFamily
                            font.pixelSize: 13
                        }
                    }

                    // Commanding search input
                    Item {
                        Layout.fillWidth: true
                        Layout.fillHeight: true

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            visible: searchInput.text.length === 0
                            text: backend.actionsOpen
                                  ? "Filter actions..."
                                  : (backend.googleSearchEnabled
                                     ? "Search apps, windows, files, math, or " + backend.googleSearchPrefix + " to Google"
                                     : "Search apps, windows, files, math, or commands")
                            textFormat: Text.PlainText
                            color: root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: root.t3 ? 15 : (root.reui ? 14 : 15)
                            elide: Text.ElideRight
                        }

                        TextInput {
                            id: searchInput
                            objectName: "searchInput"
                            Accessible.name: "Search"
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            color: theme.foregroundBright
                            selectionColor: root.reui ? theme.accent : theme.pill
                            selectedTextColor: root.reui ? theme.accentForeground : theme.foregroundBright
                            font.family: theme.uiFontFamily
                            font.pixelSize: root.t3 ? 15 : (root.reui ? 14 : 15)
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
                                backend.moveSelection(backend.emojiMode && !backend.actionsOpen ? -backend.emojiGridColumns : -1)
                            }
                            Keys.onDownPressed: {
                                backend.markKeyEventStart()
                                backend.moveSelection(backend.emojiMode && !backend.actionsOpen ? backend.emojiGridColumns : 1)
                            }
                            Keys.onLeftPressed: function(event) {
                                if (backend.emojiMode && !backend.actionsOpen) {
                                    backend.markKeyEventStart()
                                    backend.moveSelection(-1)
                                    event.accepted = true
                                } else {
                                    event.accepted = false
                                }
                            }
                            Keys.onRightPressed: function(event) {
                                if (backend.emojiMode && !backend.actionsOpen) {
                                    backend.markKeyEventStart()
                                    backend.moveSelection(1)
                                    event.accepted = true
                                } else {
                                    event.accepted = false
                                }
                            }
                            Keys.onTabPressed: {
                                backend.markKeyEventStart()
                                backend.moveSelection(1)
                            }
                            Keys.onBacktabPressed: {
                                backend.markKeyEventStart()
                                backend.moveSelection(-1)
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

                    // Subtle clickable clear glyph while typing
                    Rectangle {
                        visible: searchInput.text.length > 0
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: root.t3 ? 26 : 24
                        Layout.preferredHeight: root.t3 ? 26 : 24
                        radius: root.reui ? Math.min(8, root.controlRadius) : root.keyRadius
                        color: clearHover.hovered ? theme.selection : "transparent"

                        Accessible.role: Accessible.Button
                        Accessible.name: "Clear query"
                        Accessible.onPressAction: {
                            backend.markKeyEventStart()
                            backend.clearActiveQuery()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: clearHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.markKeyEventStart()
                                backend.clearActiveQuery()
                                root.focusSearch()
                            }
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "\u{F0156}"
                            textFormat: Text.PlainText
                            color: clearHover.hovered ? theme.foregroundBright : (root.t3 ? theme.dim : theme.muted)
                            font.family: theme.monoFontFamily
                            font.pixelSize: 13
                        }
                    }

                    // Corner shortcut chip: ReUI outline button (32px scale -> 28px in 36px shell).
                    Rectangle {
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: Math.max(root.t3 ? 34 : (root.reui ? 32 : 30), headerBadgeText.implicitWidth + 12)
                        Layout.preferredHeight: root.t3 ? 30 : (root.reui ? 28 : 26)
                        radius: root.reui ? Math.min(8, root.controlRadius) : root.keyRadius
                        color: root.t3
                               ? (headerBadgeHover.hovered ? theme.selection : "transparent")
                               : (root.reui
                                   ? (headerBadgeHover.hovered ? theme.pill : theme.background)
                                   : (headerBadgeHover.hovered ? theme.pill : theme.surfaceElevated))
                        border.color: root.t3
                                      ? (headerBadgeHover.hovered ? theme.pillBorder : "transparent")
                                      : (root.reui ? theme.border : theme.pillBorder)
                        border.width: 1

                        Accessible.role: Accessible.Button
                        Accessible.name: backend.actionsOpen ? "Close actions" : "Open actions"
                        Accessible.onPressAction: {
                            if (backend.actionsOpen) {
                                backend.closeActions()
                                root.focusSearch()
                            } else if (backend.resultCount > 0) {
                                backend.markKeyEventStart()
                                backend.openActions()
                                root.focusSearch()
                            }
                        }

                        HoverHandler {
                            id: headerBadgeHover
                            cursorShape: (!backend.actionsOpen && backend.resultCount > 0)
                                         ? Qt.PointingHandCursor
                                         : Qt.ArrowCursor
                        }
                        TapHandler {
                            onTapped: {
                                if (!backend.actionsOpen && backend.resultCount > 0) {
                                    backend.markKeyEventStart()
                                    backend.openActions()
                                    root.focusSearch()
                                } else if (backend.actionsOpen) {
                                    backend.closeActions()
                                    root.focusSearch()
                                }
                            }
                        }

                        Text {
                            id: headerBadgeText
                            anchors.centerIn: parent
                            text: backend.actionsOpen ? "esc" : "^K"
                            textFormat: Text.PlainText
                            color: headerBadgeHover.hovered ? theme.foregroundBright : (root.t3 ? theme.dim : theme.muted)
                            font.family: root.reui ? theme.uiFontFamily : theme.monoFontFamily
                            font.pixelSize: root.t3 ? 12 : 11
                            font.weight: Font.Medium
                        }
                    }

                    // Quiet Settings button (Ctrl+,)
                    Rectangle {
                        objectName: "settingsHeaderButton"
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: root.t3 ? 30 : (root.reui ? 28 : 26)
                        Layout.preferredHeight: root.t3 ? 30 : (root.reui ? 28 : 26)
                        radius: root.reui ? Math.min(8, root.controlRadius) : root.keyRadius
                        color: settingsBtnHover.hovered ? (root.t3 ? theme.selection : theme.pill) : "transparent"
                        border.color: settingsBtnHover.hovered ? (root.t3 ? "transparent" : (root.reui ? theme.border : theme.pillBorder)) : "transparent"
                        border.width: 1

                        Accessible.role: Accessible.Button
                        Accessible.name: "Open settings"
                        Accessible.onPressAction: backend.openSettings()

                        HoverHandler {
                            id: settingsBtnHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: backend.openSettings()
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "\u{F0493}"
                            textFormat: Text.PlainText
                            color: settingsBtnHover.hovered ? theme.foregroundBright : (root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim))
                            font.family: root.reui ? theme.uiFontFamily : theme.monoFontFamily
                            font.pixelSize: root.t3 ? 15 : 14
                        }
                    }
                }
            }

            // Whisper hairline below search header
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.borderSubtle
            }

            // ── Status / Warning Banner (muted warm tone, zero harsh box) ──
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(32, bannerRow.implicitHeight + 10)
                visible: backend.statusBanner.length > 0
                color: theme.warningSoft

                RowLayout {
                    id: bannerRow
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 18
                    anchors.rightMargin: 16
                    spacing: 8

                    Text {
                        text: "\u{F0026}"
                        textFormat: Text.PlainText
                        color: theme.warning
                        font.family: theme.monoFontFamily
                        font.pixelSize: 13
                    }

                    Text {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: backend.statusBanner
                        textFormat: Text.PlainText
                        color: theme.foreground
                        font.family: theme.uiFontFamily
                        font.pixelSize: 12
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: theme.warningBorder
                }
            }

            // ── Body: Clean Single-Line Monochrome Rows or Action Panel ──
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                // Main Results View (ListView normally, icon category tabs + dense emoji grid in emoji mode)
                Item {
                    anchors.fill: parent
                    visible: !backend.actionsOpen

                    // Emoji category tabs (icon-only, with hairline below)
                    Item {
                        id: emojiCategoryBar
                        objectName: "emojiCategoryBar"
                        visible: backend.emojiMode
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 42

                        Row {
                            anchors.centerIn: parent
                            spacing: 6

                            Repeater {
                                model: root.emojiCategoryTabs

                                delegate: Item {
                                    id: emojiCategoryTab
                                    required property var modelData
                                    readonly property bool active: !backend.emojiSearchActive && backend.emojiCategory === modelData.id

                                    width: 42
                                    height: 38

                                    Accessible.role: Accessible.PageTab
                                    Accessible.name: emojiCategoryTab.modelData.title
                                    Accessible.selectable: true
                                    Accessible.selected: emojiCategoryTab.active
                                    Accessible.onPressAction: backend.selectEmojiCategory(modelData.id)

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.topMargin: 3
                                        anchors.bottomMargin: 5
                                        radius: root.rowRadius
                                        color: emojiCategoryTab.active
                                               ? theme.selection
                                               : (catHover.hovered ? theme.selectionHover : "transparent")
                                        // T3 one-state model: selection is a fill, not a border.
                                        border.width: emojiCategoryTab.active && !root.reui ? 1 : 0
                                        border.color: theme.borderSubtle
                                    }

                                    HoverHandler {
                                        id: catHover
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                    TapHandler {
                                        onTapped: {
                                            backend.selectEmojiCategory(modelData.id)
                                            root.focusSearch()
                                        }
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        anchors.verticalCenterOffset: -2
                                        text: emojiCategoryTab.modelData.icon
                                        textFormat: Text.PlainText
                                        color: emojiCategoryTab.active
                                               ? theme.foregroundBright
                                               : (catHover.hovered ? theme.foreground : theme.muted)
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 18
                                    }

                                    Rectangle {
                                        visible: emojiCategoryTab.active
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        anchors.bottom: parent.bottom
                                        width: 20
                                        height: 2
                                        radius: 1
                                        color: theme.accent
                                    }
                                }
                            }
                        }

                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            height: 1
                            color: theme.borderSubtle
                        }
                    }

                    // Selected category title / search context row
                    Item {
                        id: emojiSectionHeader
                        visible: backend.emojiMode
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: emojiCategoryBar.bottom
                        anchors.leftMargin: root.t3 ? 24 : 18
                        anchors.rightMargin: root.t3 ? 24 : 18
                        height: 28

                        Text {
                            objectName: "emojiSectionTitle"
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            text: backend.emojiSearchActive ? "Search results" : backend.emojiCategoryTitle
                            textFormat: Text.PlainText
                            color: theme.muted
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        Text {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            text: backend.resultCount + (backend.resultCount === 1 ? " emoji" : " emojis")
                            textFormat: Text.PlainText
                            color: theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 10
                        }
                    }

                    // Dense 8-column emoji grid; labels appear in the bottom preview bar on hover
                    GridView {
                        id: emojiGrid
                        objectName: "emojiGrid"
                        Accessible.name: "Emoji grid"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: emojiSectionHeader.bottom
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 6
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        clip: true
                        model: backend.emojiMode ? backend.results : []
                        currentIndex: backend.selectedIndex
                        cellWidth: Math.floor(width / backend.emojiGridColumns)
                        cellHeight: 56
                        boundsBehavior: Flickable.StopAtBounds
                        highlightMoveDuration: 0
                        visible: backend.emojiMode && backend.resultCount > 0

                        property int hoveredIndex: -1
                        property string hoveredGlyph: ""
                        property string hoveredLabel: ""

                        function clearHover() {
                            hoveredIndex = -1
                            hoveredGlyph = ""
                            hoveredLabel = ""
                        }

                        Connections {
                            target: backend
                            function onResultsChanged() { emojiGrid.clearHover() }
                        }

                        onCurrentIndexChanged: {
                            if (visible && currentIndex >= 0 && currentIndex < count)
                                positionViewAtIndex(currentIndex, GridView.Contain)
                        }

                        delegate: Item {
                            id: emojiCell
                            required property int index
                            required property var modelData
                            readonly property bool isSelected: index === backend.selectedIndex

                            width: emojiGrid.cellWidth
                            height: emojiGrid.cellHeight

                            Accessible.role: Accessible.ListItem
                            Accessible.name: emojiCell.modelData.primaryTitle
                            Accessible.selectable: true
                            Accessible.selected: emojiCell.isSelected
                            Accessible.onPressAction: backend.activateIndex(emojiCell.index)

                            Rectangle {
                                anchors.centerIn: parent
                                width: Math.max(32, Math.min(48, emojiGrid.cellWidth - 8))
                                height: 46
                                radius: root.rowRadius > 0 ? root.rowRadius + 2 : 0
                                color: emojiCell.isSelected
                                       ? theme.selection
                                       : (emHover.hovered ? theme.selectionHover : "transparent")
                                // T3 one-state model: selection uses the neutral fill with no accent border.
                                border.width: emojiCell.isSelected && !root.reui ? 1 : 0
                                border.color: theme.accentBorder
                            }

                            HoverHandler {
                                id: emHover
                                cursorShape: Qt.PointingHandCursor
                                onHoveredChanged: {
                                    if (hovered) {
                                        emojiGrid.hoveredIndex = emojiCell.index
                                        emojiGrid.hoveredGlyph = emojiCell.modelData.icon
                                        emojiGrid.hoveredLabel = emojiCell.modelData.primaryTitle
                                    } else if (emojiGrid.hoveredIndex === emojiCell.index) {
                                        emojiGrid.clearHover()
                                    }
                                }
                            }
                            TapHandler {
                                onTapped: backend.activateIndex(emojiCell.index)
                            }

                            Text {
                                anchors.centerIn: parent
                                text: emojiCell.modelData.icon
                                textFormat: Text.PlainText
                                font.family: "Noto Color Emoji"
                                font.pixelSize: 28
                                horizontalAlignment: Text.AlignHCenter
                                verticalAlignment: Text.AlignVCenter
                            }
                        }
                    }

                    // Minimalist 3px scroll thumb for emoji grid
                    Rectangle {
                        visible: backend.emojiMode && emojiGrid.contentHeight > emojiGrid.height + 2
                        anchors.right: parent.right
                        anchors.rightMargin: root.t3 ? 5 : 3
                        y: emojiGrid.y + emojiGrid.visibleArea.yPosition * emojiGrid.height
                        width: 3
                        height: Math.max(24, emojiGrid.visibleArea.heightRatio * emojiGrid.height - 8)
                        radius: 2
                        color: theme.dim
                        opacity: 0.45
                    }

                    ListView {
                        id: resultList
                        objectName: "resultList"
                        Accessible.name: "Results"
                        anchors.fill: parent
                        anchors.topMargin: root.t3 ? 12 : (root.reui ? 8 : 6)
                        anchors.bottomMargin: root.t3 ? 10 : (root.reui ? 8 : 6)
                        clip: true
                        model: backend.emojiMode ? [] : backend.results
                        currentIndex: backend.selectedIndex
                        boundsBehavior: Flickable.StopAtBounds
                        highlightMoveDuration: 0
                        highlightResizeDuration: 0
                        visible: !backend.emojiMode && backend.resultCount > 0

                        delegate: Item {
                            id: rowWrap
                            required property int index
                            required property var modelData
                            readonly property bool isSelected: index === backend.selectedIndex
                            readonly property bool hasGroup: backend.showSectionHeaders && modelData.showGroup === true
                            readonly property bool isFirstGroup: hasGroup && index === 0
                            readonly property int headerHeight: hasGroup ? (isFirstGroup ? 26 : 40) : 0

                            width: resultList.width
                            height: headerHeight + root.rowHeight

                            // Inset hairline between sections, aligned to the 24px content gutter.
                            Rectangle {
                                visible: rowWrap.hasGroup && !rowWrap.isFirstGroup
                                x: 24
                                y: 4
                                width: rowWrap.width - 48
                                height: 1
                                color: root.t3 ? theme.border : theme.borderSubtle
                            }

                            // Quiet section header row (matches the content gutter + right Clear link)
                            Item {
                                visible: rowWrap.hasGroup
                                x: 24
                                y: rowWrap.isFirstGroup ? 4 : 18
                                width: rowWrap.width - 48
                                height: 16

                                Text {
                                    anchors.left: parent.left
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: root.t3 ? root.sectionTitle(rowWrap.modelData.groupLabel) : rowWrap.modelData.groupLabel
                                    textFormat: Text.PlainText
                                    color: root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim)
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: root.t3 ? 12 : (root.reui ? 11 : 10)
                                    font.weight: Font.Medium
                                    font.letterSpacing: root.t3 ? 0 : (root.reui ? 1.2 : 0.7)
                                }

                                Text {
                                    visible: rowWrap.index === 0 && backend.query.length > 0
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "Clear"
                                    textFormat: Text.PlainText
                                    color: clearSectionHover.hovered ? theme.foregroundBright : (root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim))
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: root.t3 ? 12 : (root.reui ? 11 : 10)
                                    font.weight: Font.Medium

                                    Accessible.role: Accessible.Button
                                    Accessible.name: "Clear query"
                                    Accessible.onPressAction: {
                                        backend.markKeyEventStart()
                                        backend.clearActiveQuery()
                                        root.focusSearch()
                                    }

                                    HoverHandler {
                                        id: clearSectionHover
                                        cursorShape: Qt.PointingHandCursor
                                    }
                                    TapHandler {
                                        onTapped: {
                                            backend.markKeyEventStart()
                                            backend.clearActiveQuery()
                                            root.focusSearch()
                                        }
                                    }
                                }
                            }

                            // Floating tonal row highlight (pure velvet luminance lift, no loud borders)
                            Rectangle {
                                id: rowSurface
                                x: 8
                                y: rowWrap.headerHeight
                                // 14px right inset leaves a clean gutter for the 3px scrollbar (5px from the edge).
                                width: rowWrap.width - (root.t3 ? 22 : 16)
                                // T3 rows leave a 4px breathing gap between adjacent hover/selected bars.
                                height: root.rowBarHeight
                                radius: root.t3 ? 8 : root.rowRadius
                                color: rowWrap.isSelected
                                       ? theme.selection
                                       : (rowHover.hovered ? theme.selectionHover : "transparent")
                                border.width: rowWrap.isSelected && !root.reui ? 1 : 0
                                border.color: theme.borderSubtle

                                Accessible.role: Accessible.ListItem
                                Accessible.name: rowWrap.modelData.primaryTitle
                                Accessible.description: rowWrap.modelData.detail
                                Accessible.selectable: true
                                Accessible.selected: rowWrap.isSelected
                                Accessible.onPressAction: backend.activateIndex(rowWrap.index)

                                HoverHandler {
                                    id: rowHover
                                    cursorShape: Qt.PointingHandCursor
                                }
                                TapHandler {
                                    onTapped: backend.activateIndex(rowWrap.index)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: root.t3 ? 16 : (root.reui ? 8 : 10)
                                    anchors.rightMargin: root.t3 ? 8 : (root.reui ? 8 : 10)
                                    spacing: root.t3 ? 10 : (root.reui ? 8 : 11)

                                    // Real app icon when resolved, else crisp monochrome glyph
                                    Item {
                                        visible: backend.showIcons
                                        Layout.preferredWidth: root.reui ? 18 : 20
                                        Layout.preferredHeight: root.reui ? 18 : 20
                                        Layout.alignment: Qt.AlignVCenter

                                        Image {
                                            id: rowIconImg
                                            anchors.fill: parent
                                            visible: rowWrap.modelData.iconUrl.length > 0 && status === Image.Ready
                                            source: rowWrap.modelData.iconUrl
                                            sourceSize: Qt.size(40, 40)
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                            cache: true
                                            opacity: rowWrap.isSelected ? 1.0 : 0.92
                                        }

                                        Text {
                                            anchors.centerIn: parent
                                            visible: !rowIconImg.visible
                                            text: rowWrap.modelData.icon
                                            textFormat: Text.PlainText
                                            color: rowWrap.modelData.kind === "CALC"
                                                   ? theme.accent
                                                   : (rowWrap.isSelected ? theme.foregroundBright : (root.t3 ? theme.dim : theme.muted))
                                            font.family: root.reui ? theme.uiFontFamily : theme.monoFontFamily
                                            font.pixelSize: root.reui ? 14 : 15
                                        }
                                    }

                                    // Primary title + calm inline context clue (single clean line)
                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: 7

                                        Text {
                                            Layout.maximumWidth: rowWrap.modelData.kind === "CALC" ? 320 : 260
                                            text: rowWrap.modelData.primaryTitle
                                            textFormat: Text.PlainText
                                            color: rowWrap.isSelected ? theme.foregroundBright : theme.foreground
                                            font.family: rowWrap.modelData.kind === "CALC" ? theme.monoFontFamily : theme.uiFontFamily
                                            font.pixelSize: rowWrap.modelData.kind === "CALC" ? 15 : 13
                                            font.weight: (rowWrap.isSelected || rowWrap.modelData.kind === "CALC" || root.t3) ? Font.Medium : Font.Normal
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            visible: rowWrap.modelData.titleTag.length > 0
                                            Layout.maximumWidth: 170
                                            text: rowWrap.modelData.titleTag
                                            textFormat: Text.PlainText
                                            color: rowWrap.isSelected ? (root.t3 ? theme.muted : theme.foreground) : (root.t3 ? theme.dim : theme.muted)
                                            font.family: theme.monoFontFamily
                                            font.pixelSize: 11
                                            elide: Text.ElideMiddle
                                        }

                                        Text {
                                            visible: rowWrap.modelData.ambiguous === true
                                            text: "multiple"
                                            textFormat: Text.PlainText
                                            color: theme.warning
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 11
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            text: rowWrap.modelData.detail
                                            textFormat: Text.PlainText
                                            color: root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim)
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                    }

                                    // Quiet workspace label when present (always readable, zero clutter)
                                    Text {
                                        visible: rowWrap.modelData.workspaceLabel.length > 0
                                        Layout.alignment: Qt.AlignVCenter
                                        text: rowWrap.modelData.workspaceLabel
                                        textFormat: Text.PlainText
                                        color: rowWrap.isSelected ? theme.muted : theme.dim
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 10
                                    }

                                    // Primary-text action pill on the selected row.
                                    // ReUI uses the filled 8px primary button (accent bg, accentForeground text).
                                    Rectangle {
                                        visible: rowWrap.isSelected && rowWrap.modelData.verb.length > 0
                                        Layout.alignment: Qt.AlignVCenter
                                        radius: root.t3 ? 4 : (root.reui ? Math.min(8, root.controlRadius) : root.pillRadius)
                                        color: root.reui ? theme.accent : theme.pill
                                        border.color: root.reui ? theme.accent : theme.pillBorder
                                        border.width: 1
                                        implicitWidth: verbLabel.implicitWidth + (root.reui ? 20 : 16)
                                        implicitHeight: root.reui ? 24 : 22

                                        Text {
                                            id: verbLabel
                                            anchors.centerIn: parent
                                            text: rowWrap.modelData.verb === "Focus"
                                                  ? "Jump to"
                                                  : rowWrap.modelData.verb
                                            textFormat: Text.PlainText
                                            color: root.reui ? theme.accentForeground : theme.foregroundBright
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: root.reui ? 12 : 11
                                            font.weight: Font.Medium
                                        }
                                    }

                                    // Whisper chevron on unselected rows
                                    Text {
                                        visible: !rowWrap.isSelected
                                        Layout.preferredWidth: 14
                                        Layout.rightMargin: root.t3 ? 4 : 0
                                        horizontalAlignment: Text.AlignRight
                                        Layout.alignment: Qt.AlignVCenter
                                        text: "\u{F0142}"
                                        textFormat: Text.PlainText
                                        color: root.reui ? theme.muted : theme.dim
                                        font.family: theme.monoFontFamily
                                        font.pixelSize: 13
                                    }
                                }
                            }
                        }
                    }

                    // Minimalist 3px scroll thumb (only when genuinely overflowing)
                    Rectangle {
                        visible: !backend.emojiMode && resultList.contentHeight > resultList.height + 2
                        anchors.right: parent.right
                        anchors.rightMargin: root.t3 ? 5 : 3
                        y: resultList.visibleArea.yPosition * resultList.height + 6
                        width: 3
                        height: Math.max(24, resultList.visibleArea.heightRatio * resultList.height - 12)
                        radius: 2
                        color: theme.dim
                        opacity: 0.45
                    }

                    // Calm empty state (ReUI: 40px muted icon tile, 10px radius).
                    ColumnLayout {
                        anchors.centerIn: parent
                        width: parent.width - 64
                        visible: backend.resultCount === 0
                        spacing: root.reui ? 10 : 6

                        Rectangle {
                            visible: root.reui
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredWidth: 40
                            Layout.preferredHeight: 40
                            radius: root.controlRadius
                            color: theme.keycap

                            Text {
                                anchors.centerIn: parent
                                text: backend.windowsAvailable ? "\u{F0349}" : "\u{F0026}"
                                textFormat: Text.PlainText
                                color: backend.windowsAvailable ? theme.foreground : theme.warning
                                font.family: theme.monoFontFamily
                                font.pixelSize: 20
                            }
                        }

                        Text {
                            visible: !root.reui
                            Layout.alignment: Qt.AlignHCenter
                            text: backend.windowsAvailable ? "\u{F0349}" : "\u{F0026}"
                            textFormat: Text.PlainText
                            color: backend.windowsAvailable ? theme.dim : theme.warning
                            font.family: theme.monoFontFamily
                            font.pixelSize: 26
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: backend.emptyMessage
                            textFormat: Text.PlainText
                            color: theme.foreground
                            font.family: theme.uiFontFamily
                            font.pixelSize: 14
                            font.weight: Font.Medium
                            elide: Text.ElideMiddle
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: backend.googleMode
                                  ? "Suggestions load as you type; Enter opens Google"
                                  : (backend.bookmarkMode
                                     ? "Open Settings (Ctrl+,) to choose browsers or rescan"
                                     : (backend.fileMode
                                        ? "Open Settings (Ctrl+,) to configure indexed folders"
                                        : (backend.clipboardMode
                                           ? "Clipboard history reads Omarchy's local history on demand"
                                           : (backend.windowsAvailable
                                              ? "Try a shorter keyword or press Ctrl+U to clear"
                                              : "Installed applications and system controls remain available"))))
                            textFormat: Text.PlainText
                            color: root.reui ? theme.muted : theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }
                }

                // Contextual Action Panel (Ctrl+K) — matches main list visual calm
                ColumnLayout {
                    anchors.fill: parent
                    anchors.topMargin: 8
                    anchors.bottomMargin: 6
                    spacing: 4
                    visible: backend.actionsOpen

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: root.t3 ? 24 : (root.reui ? 16 : 18)
                        Layout.rightMargin: root.t3 ? 24 : (root.reui ? 16 : 18)
                        Layout.topMargin: root.t3 ? 4 : 2
                        Layout.bottomMargin: root.reui ? 4 : 2

                        Text {
                            text: root.t3 ? "Actions" : "ACTIONS"
                            textFormat: Text.PlainText
                            color: root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: root.t3 ? 12 : (root.reui ? 11 : 10)
                            font.weight: Font.Medium
                            font.letterSpacing: root.t3 ? 0 : (root.reui ? 1.2 : 0.7)
                        }

                        Item { Layout.fillWidth: true }

                        Text {
                            visible: backend.selectedEntryWorkspace.length > 0
                            text: backend.selectedEntryWorkspace
                            textFormat: Text.PlainText
                            color: theme.dim
                            font.family: theme.monoFontFamily
                            font.pixelSize: 10
                        }
                    }

                    ListView {
                        id: actionList
                        objectName: "actionList"
                        Accessible.name: "Actions"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        spacing: root.t3 ? 0 : 2
                        model: backend.currentActions
                        currentIndex: backend.actionSelectedIndex
                        boundsBehavior: Flickable.StopAtBounds
                        highlightMoveDuration: 0
                        highlightResizeDuration: 0
                        visible: backend.actionCount > 0

                        delegate: Item {
                            id: actWrap
                            required property int index
                            required property var modelData
                            readonly property bool isSelected: index === backend.actionSelectedIndex

                            width: actionList.width
                            height: root.t3 ? 36 : (root.reui ? 36 : 40)

                            Rectangle {
                                x: 8
                                y: 0
                                width: actWrap.width - (root.t3 ? 22 : 16)
                                height: root.t3 ? 32 : (root.reui ? 36 : 40)
                                radius: root.t3 ? 8 : root.rowRadius
                                color: actWrap.isSelected
                                       ? theme.selection
                                       : (actHover.hovered ? theme.selectionHover : "transparent")
                                border.width: actWrap.isSelected && !root.reui ? 1 : 0
                                border.color: theme.borderSubtle

                                Accessible.role: Accessible.ListItem
                                Accessible.name: actWrap.modelData.title
                                Accessible.description: actWrap.modelData.detail
                                Accessible.selectable: true
                                Accessible.selected: actWrap.isSelected
                                Accessible.onPressAction: backend.activateIndex(actWrap.index)

                                HoverHandler {
                                    id: actHover
                                    cursorShape: Qt.PointingHandCursor
                                }
                                TapHandler {
                                    onTapped: backend.activateIndex(actWrap.index)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: root.t3 ? 16 : (root.reui ? 8 : 10)
                                    anchors.rightMargin: root.t3 ? 8 : (root.reui ? 8 : 10)
                                    spacing: root.t3 ? 10 : (root.reui ? 8 : 11)

                                    // Naked monochrome outline glyph
                                    Text {
                                        Layout.preferredWidth: 18
                                        horizontalAlignment: Text.AlignHCenter
                                        Layout.alignment: Qt.AlignVCenter
                                        text: actWrap.modelData.icon
                                        textFormat: Text.PlainText
                                        color: actWrap.isSelected ? theme.foregroundBright : (root.t3 ? theme.dim : theme.muted)
                                        font.family: root.reui ? theme.uiFontFamily : theme.monoFontFamily
                                        font.pixelSize: root.reui ? 14 : 15
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        Layout.alignment: Qt.AlignVCenter
                                        spacing: 8

                                        Text {
                                            text: actWrap.modelData.title
                                            textFormat: Text.PlainText
                                            color: actWrap.isSelected ? theme.foregroundBright : theme.foreground
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 13
                                            font.weight: actWrap.isSelected ? Font.Medium : Font.Normal
                                            elide: Text.ElideRight
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            Layout.minimumWidth: 0
                                            text: actWrap.modelData.detail
                                            textFormat: Text.PlainText
                                            color: root.t3 ? theme.dim : (root.reui ? theme.muted : theme.dim)
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 12
                                            elide: Text.ElideMiddle
                                        }
                                    }

                                    KeyCap {
                                        visible: actWrap.modelData.shortcut.length > 0
                                        label: actWrap.modelData.shortcut
                                        lifted: actWrap.isSelected
                                    }
                                }
                            }
                        }
                    }

                    // Calm action empty state
                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: backend.actionCount === 0
                        spacing: 4

                        Item { Layout.fillHeight: true }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "No matching actions"
                            textFormat: Text.PlainText
                            color: theme.foreground
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.Medium
                        }

                        Text {
                            Layout.alignment: Qt.AlignHCenter
                            text: "Press esc to return to results"
                            textFormat: Text.PlainText
                            color: theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }

                        Item { Layout.fillHeight: true }
                    }
                }
            }

            // Whisper hairline above footer
            Rectangle {
                visible: backend.showFooterHints || (backend.emojiMode && !backend.actionsOpen)
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: theme.borderSubtle
            }

            // Emoji hover / selection preview bar (replaces key hints while picking emoji)
            Item {
                id: emojiPreviewBar
                objectName: "emojiPreviewBar"
                readonly property bool hasHover: emojiGrid.hoveredIndex >= 0 && emojiGrid.hoveredLabel.length > 0
                readonly property bool hasSelection: backend.resultCount > 0 && backend.selectedIndex >= 0 && backend.selectedIndex < backend.results.length
                readonly property string previewGlyph: hasHover ? emojiGrid.hoveredGlyph : (hasSelection ? backend.selectedEntryIcon : "")
                readonly property string previewLabel: hasHover ? emojiGrid.hoveredLabel : (hasSelection ? backend.selectedEntryTitle : "")

                visible: backend.emojiMode && !backend.actionsOpen
                Layout.fillWidth: true
                Layout.preferredHeight: root.reui ? 44 : 46

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: root.t3 ? 24 : (root.reui ? 12 : 16)
                    anchors.rightMargin: root.t3 ? 24 : (root.reui ? 12 : 16)
                    spacing: 11

                    Rectangle {
                        visible: emojiPreviewBar.previewGlyph.length > 0
                        Layout.alignment: Qt.AlignVCenter
                        Layout.preferredWidth: 34
                        Layout.preferredHeight: 34
                        radius: root.rowRadius > 0 ? root.rowRadius + 2 : 0
                        color: theme.surface
                        border.color: theme.borderSubtle
                        border.width: 1

                        Text {
                            anchors.centerIn: parent
                            text: emojiPreviewBar.previewGlyph
                            textFormat: Text.PlainText
                            font.family: "Noto Color Emoji"
                            font.pixelSize: 22
                        }
                    }

                    Text {
                        objectName: "emojiPreviewLabel"
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        text: emojiPreviewBar.previewLabel.length > 0 ? emojiPreviewBar.previewLabel : "No matching emoji"
                        textFormat: Text.PlainText
                        color: emojiPreviewBar.previewLabel.length > 0 ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                        font.family: theme.uiFontFamily
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }

                    RowLayout {
                        visible: emojiPreviewBar.hasSelection
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 6

                        KeyCap { label: "\u{F0311}" }
                        Text {
                            text: "copy"
                            textFormat: Text.PlainText
                            color: root.reui ? theme.muted : theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }
                }
            }

            // ── Calm Monochrome Keycap Footer (inspired by reference bar) ──
            Item {
                visible: backend.showFooterHints && !(backend.emojiMode && !backend.actionsOpen)
                Layout.fillWidth: true
                Layout.preferredHeight: root.reui ? 40 : 42

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: root.t3 ? 24 : (root.reui ? 12 : 16)
                    anchors.rightMargin: root.t3 ? 24 : (root.reui ? 12 : 16)
                    spacing: root.t3 ? 12 : (root.reui ? 12 : 14)

                    // ↑ ↓ navigate
                    RowLayout {
                        visible: backend.actionsOpen ? backend.actionCount > 1 : backend.resultCount > 1
                        spacing: 5

                        KeyCap { label: "↑" }
                        KeyCap { label: "↓" }
                        Text {
                            text: "navigate"
                            textFormat: Text.PlainText
                            color: root.reui ? theme.muted : theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                            leftPadding: 2
                        }
                    }

                    // ↵ open / focus / run
                    RowLayout {
                        visible: backend.actionsOpen ? backend.actionCount > 0 : backend.resultCount > 0
                        spacing: 6

                        KeyCap { label: "\u{F0311}" }
                        Text {
                            text: root.primaryVerbLabel()
                            textFormat: Text.PlainText
                            color: root.reui ? theme.muted : theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    // esc close / back
                    RowLayout {
                        spacing: 6

                        KeyCap { label: "esc" }
                        Text {
                            text: backend.actionsOpen ? "back" : "close"
                            textFormat: Text.PlainText
                            color: root.reui ? theme.muted : theme.dim
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    // ^K actions (main mode) or ← parent (action mode)
                    RowLayout {
                        visible: !backend.actionsOpen && backend.resultCount > 0
                        spacing: 6

                        Accessible.role: Accessible.Button
                        Accessible.name: "Show actions"
                        Accessible.onPressAction: {
                            backend.markKeyEventStart()
                            backend.openActions()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: actionsHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.markKeyEventStart()
                                backend.openActions()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: "^K" }
                        Text {
                            text: "actions"
                            textFormat: Text.PlainText
                            color: actionsHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        visible: backend.actionsOpen
                        spacing: 6

                        Accessible.role: Accessible.Button
                        Accessible.name: "Back to results"
                        Accessible.onPressAction: {
                            backend.closeActions()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: parentHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.closeActions()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: "←" }
                        Text {
                            text: "parent"
                            textFormat: Text.PlainText
                            color: parentHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    Item { Layout.fillWidth: true }

                    // Subtle quick-mode hints when idle (files, emoji, clipboard, bookmarks)
                    RowLayout {
                        visible: !backend.actionsOpen && backend.fileSearchEnabled && !backend.fileMode && !backend.emojiMode && !backend.bookmarkMode && !backend.clipboardMode && !backend.googleMode && backend.lastStatus.length === 0
                        spacing: 5

                        Accessible.role: Accessible.Button
                        Accessible.name: "Search files"
                        Accessible.onPressAction: {
                            backend.enterFileMode()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: fileHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.enterFileMode()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: backend.filePrefix }
                        Text {
                            text: "files"
                            textFormat: Text.PlainText
                            color: fileHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        visible: !backend.actionsOpen && backend.emojiEnabled && !backend.emojiMode && !backend.fileMode && !backend.bookmarkMode && !backend.clipboardMode && !backend.googleMode && backend.lastStatus.length === 0
                        spacing: 5

                        Accessible.role: Accessible.Button
                        Accessible.name: "Open emoji picker"
                        Accessible.onPressAction: {
                            backend.enterEmojiMode()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: emojiHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.enterEmojiMode()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: backend.emojiPrefix }
                        Text {
                            text: "emoji"
                            textFormat: Text.PlainText
                            color: emojiHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        visible: !backend.actionsOpen && backend.clipboardEnabled && !backend.clipboardMode && !backend.emojiMode && !backend.bookmarkMode && !backend.fileMode && !backend.googleMode && backend.lastStatus.length === 0
                        spacing: 5

                        Accessible.role: Accessible.Button
                        Accessible.name: "Open clipboard history"
                        Accessible.onPressAction: {
                            backend.enterClipboardMode()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: clipHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.enterClipboardMode()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: backend.clipboardPrefix }
                        Text {
                            text: "clip"
                            textFormat: Text.PlainText
                            color: clipHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        visible: !backend.actionsOpen && backend.bookmarksEnabled && !backend.bookmarkMode && !backend.emojiMode && !backend.fileMode && !backend.clipboardMode && !backend.googleMode && backend.lastStatus.length === 0
                        spacing: 5

                        Accessible.role: Accessible.Button
                        Accessible.name: "Search bookmarks"
                        Accessible.onPressAction: {
                            backend.enterBookmarkMode()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: bmHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.enterBookmarkMode()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: backend.bookmarkPrefix }
                        Text {
                            text: "bookmarks"
                            textFormat: Text.PlainText
                            color: bmHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    RowLayout {
                        visible: !backend.actionsOpen && backend.googleSearchEnabled && !backend.googleMode && !backend.emojiMode && !backend.fileMode && !backend.bookmarkMode && !backend.clipboardMode && backend.lastStatus.length === 0
                        spacing: 5

                        Accessible.role: Accessible.Button
                        Accessible.name: "Search Google"
                        Accessible.onPressAction: {
                            backend.enterGoogleMode()
                            root.focusSearch()
                        }

                        HoverHandler {
                            id: googleHintHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            onTapped: {
                                backend.enterGoogleMode()
                                root.focusSearch()
                            }
                        }

                        KeyCap { label: backend.googleSearchPrefix }
                        Text {
                            text: "google"
                            textFormat: Text.PlainText
                            color: googleHintHover.hovered ? theme.foregroundBright : (root.reui ? theme.muted : theme.dim)
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    // Quiet transient status feedback on right edge
                    Text {
                        visible: backend.lastStatus.length > 0
                        Layout.maximumWidth: 220
                        text: backend.lastStatus
                        textFormat: Text.PlainText
                        color: theme.muted
                        font.family: theme.uiFontFamily
                        font.pixelSize: 11
                        elide: Text.ElideRight
                    }
                }
            }
        }

        // Lazy-loaded Settings view (only parsed & created when opened)
        Loader {
            id: settingsLoader
            anchors.fill: parent
            anchors.margins: root.reui && !root.t3 ? 3 : 1
            active: backend.settingsOpen
            visible: backend.settingsOpen
            source: "qrc:/SettingsView.qml"
        }
}

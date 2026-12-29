import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import "icons.js" as Icons

// Settings — "Obsidian Mirror" layout matching TinySpot's floating palette:
// a single unified superellipse glass surface, a borderless search header with
// back chevron and esc keycap, an inline underline tab strip, open-canvas rows
// with dimensional source icons and hairline separators (no box soup), and a
// compact footer strip matching the launcher.
FocusScope {
    id: settingsRoot
    objectName: "settingsView"
    focus: true

    Component.onCompleted: {
        settingsRoot.forceActiveFocus()
        backend.desktopIntegration.refresh()
    }

    onActiveTabChanged: {
        if (activeTab === 2)
            backend.desktopIntegration.refresh()
        if (paneScroll)
            paneScroll.contentY = 0
    }

    Connections {
        target: backend.desktopIntegration
        function onLaunchAtLoginChanged() {
            settingsRoot.launchAtLoginError = ""
        }
    }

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

    // Tab IDs stay stable across tests and CLI flags:
    // 0 = Bookmarks, 1 = Appearance, 2 = General, 3 = Shortcuts, 4 = Search.
    property int activeTab: 0
    readonly property int cardRadius: Math.min(16, Math.max(0, theme.radius))
    readonly property int panelRadius: theme.radiusOverride >= 0
                                       ? Math.min(26, Math.max(0, theme.radius))
                                       : 26
    readonly property int headerExtent: 54
    readonly property int tabBarHeight: 36
    readonly property int footerHeight: 40

    property string systemApplyNote: ""
    property string launchAtLoginError: ""
    property string customPathError: ""
    property string fileRootError: ""
    // Kept as sidebarQuery for compatibility with existing Escape & tests.
    property string sidebarQuery: ""
    property string themeSearchQuery: ""

    function setLaunchAtLogin(next) {
        if (!backend.desktopIntegration.autostartAvailable) {
            launchAtLoginError = "Launch at login is unavailable in this environment."
            return
        }
        if (!backend.desktopIntegration.setLaunchAtLogin(next)) {
            const reason = backend.desktopIntegration.lastError
            launchAtLoginError = reason.length > 0 ? reason : "Could not update launch at login."
        } else {
            launchAtLoginError = ""
        }
    }

    readonly property var defaultThemeOptions:
        settingsRoot.pickThemes(theme.availableThemes, ["tinyspot", "system"])
    readonly property var builtInThemeOptions:
        settingsRoot.pickThemes(theme.availableThemes, ["dark", "light", "t3-dark"])
    readonly property var omarchyThemeOptions:
        settingsRoot.filterOmarchyThemes(theme.availableThemes, themeSearchQuery)

    function handleEscape() {
        if (themeSearchQuery.length > 0) {
            themeSearchQuery = ""
            return true
        }
        if (sidebarQuery.length > 0) {
            sidebarQuery = ""
            return true
        }
        return false
    }

    function pickThemes(all, ids) {
        const out = []
        if (!all)
            return out
        for (let i = 0; i < ids.length; ++i) {
            for (let j = 0; j < all.length; ++j) {
                if (all[j].id === ids[i]) {
                    out.push(all[j])
                    break
                }
            }
        }
        return out
    }

    function filterOmarchyThemes(all, query) {
        const out = []
        if (!all)
            return out
        const q = String(query || "").trim().toLowerCase()
        for (let i = 0; i < all.length; ++i) {
            const item = all[i]
            if (String(item.id || "").indexOf("omarchy:") !== 0)
                continue
            if (q.length > 0
                && String(item.name || "").toLowerCase().indexOf(q) < 0
                && String(item.slug || "").toLowerCase().indexOf(q) < 0)
                continue
            out.push(item)
        }
        return out
    }

    readonly property var tabMeta: [
        {
            tab: 4,
            title: "Search",
            keywords: "search file files index roots preview emoji symbols calculator math clipboard history google web suggestions opt-in prefix"
        },
        {
            tab: 0,
            title: "Bookmarks",
            keywords: "bookmarks browser brave chrome chromium firefox zen import global source prefix custom path rescan"
        },
        {
            tab: 1,
            title: "Appearance",
            keywords: "appearance theme themes palette surface frosted glass solid light dark system variant omarchy catppuccin corner radius compact rows icons section headers footer strip reset"
        },
        {
            tab: 2,
            title: "General",
            keywords: "general welcome guide onboarding startup launch at login autostart applications windows system controls adaptive ranking usage max results clear query restore focus dismiss blur"
        },
        {
            tab: 3,
            title: "Shortcuts",
            keywords: "shortcuts keys keyboard alt space ctrl k comma escape diagnostics renderer layer-shell config path radius"
        }
    ]

    function matchesQuery(text) {
        const q = sidebarQuery.trim().toLowerCase()
        return q.length === 0 || String(text || "").toLowerCase().indexOf(q) >= 0
    }

    function tabMatchesQuery(meta) {
        const q = sidebarQuery.trim().toLowerCase()
        if (q.length === 0)
            return true
        return String(meta.title + " " + meta.keywords).toLowerCase().indexOf(q) >= 0
    }

    readonly property bool hasSearchQuery: sidebarQuery.trim().length > 0

    function currentTabMatchesQuery() {
        for (let i = 0; i < tabMeta.length; ++i) {
            if (tabMeta[i].tab === activeTab)
                return tabMatchesQuery(tabMeta[i])
        }
        return true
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
        border.color: theme.uiAccent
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

        implicitWidth: 30
        implicitHeight: 17
        activeFocusOnTab: false

        Rectangle {
            id: swTrack
            anchors.fill: parent
            radius: height / 2
            color: swRoot.checked ? theme.uiAccent : theme.uiControlHover
            border.color: swRoot.checked ? theme.uiAccent : theme.uiControlBorder
            border.width: 1

            Rectangle {
                width: 13
                height: 13
                radius: 6.5
                y: 2
                x: swRoot.checked ? swTrack.width - width - 2 : 2
                color: swRoot.checked ? theme.uiOnAccent : theme.uiTextSecondary
            }
        }

        HoverHandler {
            cursorShape: Qt.PointingHandCursor
        }
    }

    component DimIconBadge: Item {
        id: dimRoot
        property string iconName: "gear"
        property int size: 24
        implicitWidth: size
        implicitHeight: size
        Layout.preferredWidth: size
        Layout.preferredHeight: size
        Layout.alignment: Qt.AlignVCenter

        Image {
            anchors.fill: parent
            source: Icons.dimensionalSource(dimRoot.iconName, dimRoot.size)
            sourceSize: Qt.size(dimRoot.size, dimRoot.size)
            fillMode: Image.PreserveAspectFit
            smooth: true
            cache: true
        }
    }

    component OptInBadge: Rectangle {
        property string label: "Opt-in"
        implicitWidth: optTxt.implicitWidth + 10
        implicitHeight: 16
        radius: 4
        color: theme.uiAccentSoft
        border.color: theme.uiControlBorder
        border.width: 1

        Text {
            id: optTxt
            anchors.centerIn: parent
            text: parent.label
            textFormat: Text.PlainText
            color: theme.uiTextSecondary
            font.family: theme.uiFontFamily
            font.pixelSize: 10
            font.weight: Font.Medium
        }
    }

    component SettingRow: Rectangle {
        id: sRow
        property string title: ""
        property string description: ""
        property string iconName: ""
        property string badge: ""
        property bool checked: false
        property bool interactiveToggle: true
        property bool indentForIcon: false
        property Item trailingControl: null
        signal toggled(bool next)

        Layout.fillWidth: true
        implicitHeight: description.length > 0 ? 48 : 38
        radius: 10
        color: rowHover.hovered && sRow.interactiveToggle
               ? theme.uiRowHover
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

        FocusRing { baseRadius: 10 }

        HoverHandler {
            id: rowHover
            cursorShape: sRow.interactiveToggle ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
        TapHandler {
            enabled: sRow.interactiveToggle
            gesturePolicy: TapHandler.WithinBounds
            onTapped: sRow.toggled(!sRow.checked)
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            spacing: 11

            DimIconBadge {
                visible: sRow.iconName.length > 0
                iconName: sRow.iconName
                size: 24
            }

            Item {
                visible: sRow.iconName.length === 0 && sRow.indentForIcon
                Layout.preferredWidth: 24
                Layout.preferredHeight: 1
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 1

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 7

                    Text {
                        text: sRow.title
                        textFormat: Text.PlainText
                        color: theme.uiTextPrimary
                        font.family: theme.uiFontFamily
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                        Layout.fillWidth: sRow.badge.length === 0
                        Layout.minimumWidth: 0
                    }

                    OptInBadge {
                        visible: sRow.badge.length > 0
                        label: sRow.badge
                    }

                    Item {
                        visible: sRow.badge.length > 0
                        Layout.fillWidth: true
                    }
                }

                Text {
                    visible: sRow.description.length > 0
                    Layout.fillWidth: true
                    text: sRow.description
                    textFormat: Text.PlainText
                    color: theme.uiTextSecondary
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

    // Open-canvas container: no box borders around groups — keeps rows spacious
    // and visually identical to TinySpot's floating palette.
    component OpenGroup: ColumnLayout {
        Layout.fillWidth: true
        spacing: 2
    }

    component HairlineSep: Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: 1
        Layout.leftMargin: 10
        Layout.rightMargin: 10
        Layout.topMargin: 6
        Layout.bottomMargin: 2
        color: theme.uiSeparator
        opacity: 0.75
    }

    component SectionLabel: Text {
        property string label: ""
        text: label
        textFormat: Text.PlainText
        color: theme.uiTextTertiary
        font.family: theme.uiFontFamily
        font.pixelSize: 11
        font.weight: Font.Medium
        Layout.topMargin: 10
        Layout.bottomMargin: 3
        Layout.leftMargin: 10
    }

    component SegmentedGroup: Rectangle {
        id: segRoot
        default property alias items: segRow.data
        implicitWidth: segRow.implicitWidth + 6
        implicitHeight: 28
        radius: 8
        color: theme.uiControlSurface
        border.color: theme.uiSeparator
        border.width: 1

        Row {
            id: segRow
            anchors.centerIn: parent
            spacing: 2
        }
    }

    component ActionChip: Rectangle {
        id: chipRoot
        property string label: ""
        property string accessibleName: label
        property bool active: false
        property bool checkable: false
        property bool segmented: false
        property bool ghost: false
        signal clicked()

        implicitWidth: Math.max(segmented ? 26 : 32, chipTxt.implicitWidth + (segmented ? 14 : (ghost ? 12 : 20)))
        implicitHeight: segmented ? 22 : 26
        radius: segmented ? 6 : 7
        color: {
            if (chipRoot.segmented)
                return chipRoot.active
                       ? theme.uiRowSelected
                       : (chipHover.hovered ? theme.uiRowHover : "transparent")
            if (chipRoot.ghost)
                return chipHover.hovered ? theme.uiRowHover : "transparent"
            return chipRoot.active
                   ? theme.uiAccent
                   : (chipHover.hovered ? theme.uiControlHover : theme.uiControlSurface)
        }
        border.color: {
            if (chipRoot.segmented)
                return chipRoot.active ? theme.uiControlBorder : "transparent"
            if (chipRoot.ghost)
                return "transparent"
            return chipRoot.active ? theme.uiAccent : theme.uiControlBorder
        }
        border.width: (chipRoot.ghost || (chipRoot.segmented && !chipRoot.active)) ? 0 : 1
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

        FocusRing { baseRadius: chipRoot.radius }

        HoverHandler {
            id: chipHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: chipRoot.clicked()
        }

        Text {
            id: chipTxt
            anchors.centerIn: parent
            text: chipRoot.label
            textFormat: Text.PlainText
            color: {
                if (chipRoot.segmented)
                    return chipRoot.active ? theme.uiTextPrimary : theme.uiTextSecondary
                if (chipRoot.ghost)
                    return chipHover.hovered ? theme.uiTextPrimary : theme.uiTextSecondary
                return chipRoot.active ? theme.uiOnAccent : theme.uiTextPrimary
            }
            font.family: theme.uiFontFamily
            font.pixelSize: 12
            font.weight: chipRoot.active ? Font.DemiBold : Font.Medium
        }
    }

    component ThemeTile: Rectangle {
        id: tile
        property var option: ({})
        readonly property bool selected: theme.activeThemeId === option.id
        readonly property var preview: option && option.preview ? option.preview : ({})
        readonly property color previewBg: preview.bg || "#17181b"
        readonly property color previewSurface: preview.surface || "#26262b"
        readonly property color previewFg: preview.fg || "#f5f5f7"
        readonly property color previewMuted: preview.muted || "#a8a8b0"
        readonly property color previewAccent: preview.accent || "#0a84ff"
        readonly property color previewBorder: preview.border || "#3a3c44"
        readonly property color previewSelection: preview.selection || "#28384f"

        function choose() {
            backend.themeId = option.id
            settingsRoot.systemApplyNote = ""
        }

        Layout.fillWidth: true
        implicitHeight: 78
        radius: 10
        color: tile.selected
               ? theme.uiRowSelected
               : (tileHover.hovered ? theme.uiRowHover : theme.uiSettingsCard)
        border.width: 1
        border.color: tile.selected ? theme.uiAccent : theme.uiSeparator
        activeFocusOnTab: true

        Accessible.role: Accessible.RadioButton
        Accessible.name: "Theme: " + String(option.name || "")
        Accessible.checkable: true
        Accessible.checked: tile.selected
        Accessible.focusable: true
        Accessible.onPressAction: tile.choose()

        Keys.onSpacePressed: tile.choose()
        Keys.onReturnPressed: tile.choose()
        Keys.onEnterPressed: tile.choose()
        Keys.onLeftPressed: function(event) {
            const previous = tile.nextItemInFocusChain(false)
            if (previous)
                previous.forceActiveFocus()
            event.accepted = true
        }
        Keys.onRightPressed: function(event) {
            const next = tile.nextItemInFocusChain(true)
            if (next)
                next.forceActiveFocus()
            event.accepted = true
        }

        FocusRing { baseRadius: 10 }

        HoverHandler {
            id: tileHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: tile.choose()
        }

        // Miniature launcher preview using the theme's resolved tokens.
        Rectangle {
            id: miniPreview
            x: 6
            y: 6
            width: parent.width - 12
            height: 44
            radius: 7
            color: tile.previewBg
            border.color: tile.previewBorder
            border.width: 1
            clip: true

            Rectangle {
                id: miniSearch
                x: 7
                y: 6
                width: parent.width - 14
                height: 11
                radius: 4
                color: tile.previewSurface
                border.color: tile.previewBorder
                border.width: 1

                Rectangle {
                    x: 4
                    y: 3.5
                    width: 4
                    height: 4
                    radius: 2
                    color: tile.previewMuted
                    opacity: 0.85
                }
                Rectangle {
                    x: 11
                    y: 4
                    width: Math.max(16, Math.min(54, miniSearch.width * 0.36))
                    height: 3
                    radius: 1.5
                    color: tile.previewMuted
                    opacity: 0.65
                }
            }

            Rectangle {
                x: 7
                y: 21
                width: parent.width - 14
                height: 10
                radius: 3
                color: tile.previewSelection

                Rectangle {
                    x: 4
                    y: 2
                    width: 6
                    height: 6
                    radius: 3
                    color: tile.previewAccent
                }
                Rectangle {
                    x: 13
                    y: 3.5
                    width: Math.max(24, Math.min(82, parent.width * 0.42))
                    height: 3
                    radius: 1.5
                    color: tile.previewFg
                }
            }

            Rectangle {
                x: 11
                y: 35
                width: 4
                height: 4
                radius: 2
                color: tile.previewMuted
                opacity: 0.5
            }
            Rectangle {
                x: 19
                y: 35.5
                width: Math.max(20, Math.min(58, miniPreview.width * 0.30))
                height: 3
                radius: 1.5
                color: tile.previewMuted
                opacity: 0.45
            }
        }

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.leftMargin: 8
            anchors.rightMargin: 7
            anchors.bottomMargin: 6
            spacing: 4

            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: String(tile.option.name || "")
                textFormat: Text.PlainText
                color: theme.uiTextPrimary
                font.family: theme.uiFontFamily
                font.pixelSize: 11
                font.weight: tile.selected ? Font.DemiBold : Font.Medium
                elide: Text.ElideRight
            }

            Rectangle {
                visible: tile.selected
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: 14
                implicitHeight: 14
                radius: 7
                color: theme.uiAccent

                IconView {
                    anchors.centerIn: parent
                    name: "check"
                    color: theme.uiOnAccent
                    size: 10
                    strokeWidth: 2.2
                }
            }
        }
    }

    component TabButton: Item {
        id: tabBtn
        property int tabIndex: 0
        property string label: ""
        property bool queryMatched: true
        readonly property bool isCurrent: settingsRoot.activeTab === tabIndex

        function activate() {
            settingsRoot.activeTab = tabBtn.tabIndex
            settingsRoot.systemApplyNote = ""
        }

        implicitWidth: tabTxt.implicitWidth + 18
        Layout.preferredWidth: implicitWidth
        Layout.fillHeight: true
        activeFocusOnTab: true
        opacity: (tabBtn.isCurrent || tabBtn.queryMatched) ? 1.0 : 0.42

        Accessible.role: Accessible.PageTab
        Accessible.name: tabBtn.label
        Accessible.selectable: true
        Accessible.selected: tabBtn.isCurrent
        Accessible.focusable: true
        Accessible.onPressAction: tabBtn.activate()

        Keys.onSpacePressed: tabBtn.activate()
        Keys.onReturnPressed: tabBtn.activate()
        Keys.onEnterPressed: tabBtn.activate()

        FocusRing { baseRadius: 7 }

        HoverHandler {
            id: tabHover
            cursorShape: Qt.PointingHandCursor
        }
        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: tabBtn.activate()
        }

        Text {
            id: tabTxt
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -1
            text: tabBtn.label
            textFormat: Text.PlainText
            color: tabBtn.isCurrent
                   ? theme.uiTextPrimary
                   : (tabHover.hovered ? theme.uiTextPrimary : theme.uiTextSecondary)
            font.family: theme.uiFontFamily
            font.pixelSize: 12
            font.weight: tabBtn.isCurrent ? Font.DemiBold : Font.Medium
        }

        Rectangle {
            visible: tabBtn.isCurrent
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 8
            anchors.rightMargin: 8
            anchors.bottom: parent.bottom
            height: 2
            radius: 1
            color: theme.uiTextPrimary
        }

        // Subtle dot when searching indicates another tab has matching settings.
        Rectangle {
            visible: settingsRoot.hasSearchQuery && !tabBtn.isCurrent && tabBtn.queryMatched
            width: 4
            height: 4
            radius: 2
            color: theme.uiAccent
            anchors.left: tabTxt.right
            anchors.leftMargin: 3
            anchors.top: tabTxt.top
            anchors.topMargin: 1
        }
    }

    component SmallKeyCap: Rectangle {
        property string label: ""
        implicitWidth: Math.max(20, skTxt.implicitWidth + 11)
        implicitHeight: 20
        radius: 6
        color: theme.uiControlSurface
        border.color: theme.uiControlBorder
        border.width: 1

        Text {
            id: skTxt
            anchors.centerIn: parent
            text: parent.label
            textFormat: Text.PlainText
            color: theme.uiTextSecondary
            font.family: theme.uiFontFamily
            font.pixelSize: 10
            font.weight: Font.Medium
        }
    }

    // ── Unified window surface (single superellipse glass panel) ──────────

    Shape {
        id: surfaceBg
        objectName: "settingsSurface"
        anchors.fill: parent
        ShapePath {
            fillColor: theme.uiSettingsBackground
            strokeColor: theme.uiPanelStroke
            strokeWidth: 1
            PathSvg {
                path: Icons.smoothRectPath(surfaceBg.width, surfaceBg.height,
                                           settingsRoot.panelRadius, 0.5)
            }
        }
    }

    // ── Search header (mirrors launcher's borderless 54px bar) ────────────

    Item {
        id: headerBar
        x: 0
        y: 0
        width: settingsRoot.width
        height: settingsRoot.headerExtent
        z: 5

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 16
            spacing: 10

            // Back chevron returns to launcher.
            Rectangle {
                id: backBtn
                Layout.preferredWidth: 28
                Layout.preferredHeight: 28
                radius: 8
                color: backHover.hovered ? theme.uiRowHover : "transparent"
                activeFocusOnTab: true

                Accessible.role: Accessible.Button
                Accessible.name: "Back to launcher"
                Accessible.focusable: true
                Accessible.onPressAction: backend.closeSettings()

                Keys.onSpacePressed: backend.closeSettings()
                Keys.onReturnPressed: backend.closeSettings()
                Keys.onEnterPressed: backend.closeSettings()

                FocusRing { baseRadius: 8 }

                HoverHandler {
                    id: backHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: backend.closeSettings()
                }

                IconView {
                    anchors.centerIn: parent
                    name: "chevron-left"
                    color: backHover.hovered ? theme.uiTextPrimary : theme.uiTextSecondary
                    size: 16
                    strokeWidth: 1.9
                }
            }

            IconView {
                Layout.preferredWidth: 18
                Layout.preferredHeight: 18
                name: "search"
                color: theme.uiTextSecondary
                size: 17
                strokeWidth: 1.8
            }

            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 34

                Text {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: sidebarSearchInput.text.length === 0
                    text: "Search settings\u2026"
                    textFormat: Text.PlainText
                    color: theme.uiTextTertiary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 19
                    font.letterSpacing: -0.3
                }

                TextInput {
                    id: sidebarSearchInput
                    objectName: "settingsSearchInput"
                    focus: true
                    activeFocusOnTab: true
                    Accessible.name: "Search settings"
                    anchors.fill: parent
                    verticalAlignment: TextInput.AlignVCenter
                    color: theme.uiTextPrimary
                    selectionColor: theme.uiControlHover
                    selectedTextColor: theme.uiTextPrimary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 19
                    font.letterSpacing: -0.3
                    clip: true
                    text: settingsRoot.sidebarQuery
                    onTextEdited: settingsRoot.sidebarQuery = text
                    Keys.onEscapePressed: function(event) {
                        if (settingsRoot.sidebarQuery.length > 0) {
                            settingsRoot.sidebarQuery = ""
                            event.accepted = true
                        }
                    }
                }
            }

            Rectangle {
                id: escButton
                Layout.preferredWidth: Math.max(32, escTxt.implicitWidth + 14)
                Layout.preferredHeight: 22
                radius: 6
                color: escHover.hovered ? theme.uiRowHover : "transparent"
                border.color: theme.uiControlBorder
                border.width: 1
                activeFocusOnTab: true

                Accessible.role: Accessible.Button
                Accessible.name: settingsRoot.hasSearchQuery ? "Clear search" : "Close settings"
                Accessible.focusable: true
                Accessible.onPressAction: {
                    if (!settingsRoot.handleEscape())
                        backend.closeSettings()
                }

                Keys.onSpacePressed: {
                    if (!settingsRoot.handleEscape())
                        backend.closeSettings()
                }
                Keys.onReturnPressed: {
                    if (!settingsRoot.handleEscape())
                        backend.closeSettings()
                }
                Keys.onEnterPressed: {
                    if (!settingsRoot.handleEscape())
                        backend.closeSettings()
                }

                FocusRing { baseRadius: 6 }

                HoverHandler {
                    id: escHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: {
                        if (!settingsRoot.handleEscape())
                            backend.closeSettings()
                    }
                }

                Text {
                    id: escTxt
                    anchors.centerIn: parent
                    text: "esc"
                    textFormat: Text.PlainText
                    color: escHover.hovered ? theme.uiTextPrimary : theme.uiTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 10
                    font.weight: Font.Medium
                }
            }
        }
    }

    // ── Inline underline tab strip ────────────────────────────────────────

    Item {
        id: tabStrip
        x: 0
        y: settingsRoot.headerExtent
        width: settingsRoot.width
        height: settingsRoot.tabBarHeight
        z: 5

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 20
            spacing: 2

            Repeater {
                model: settingsRoot.tabMeta
                delegate: TabButton {
                    required property var modelData
                    tabIndex: modelData.tab
                    label: modelData.title
                    queryMatched: settingsRoot.tabMatchesQuery(modelData)
                }
            }

            Item { Layout.fillWidth: true }

            Text {
                text: theme.activeThemeName + " \u00B7 "
                      + (backend.surfaceMode === "solid" ? "Solid" : "Frosted")
                textFormat: Text.PlainText
                color: theme.uiTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 11
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: theme.uiSeparator
        }
    }

    // ── Scrollable open-canvas viewport ───────────────────────────────────

    Item {
        id: contentArea
        x: 0
        y: settingsRoot.headerExtent + settingsRoot.tabBarHeight
        width: settingsRoot.width
        height: settingsRoot.height - y - settingsRoot.footerHeight

        Flickable {
            id: paneScroll
            objectName: "settingsScrollPane"
            anchors.fill: parent
            contentWidth: width
            contentHeight: paneCol.implicitHeight + 28
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            layer.enabled: visible && (!atYBeginning || !atYEnd)
            layer.sourceRect: paneScrollFade.sourceRect
            layer.effect: paneScrollFade.effect

            ResultFade { id: paneScrollFade; view: paneScroll }
            WheelScroll { flickable: paneScroll }

            ColumnLayout {
                id: paneCol
                x: 16
                y: 8
                width: paneScroll.width - 32
                spacing: 0

                // Cross-tab hint when the current tab doesn't match the filter query.
                RowLayout {
                    visible: settingsRoot.hasSearchQuery && !settingsRoot.currentTabMatchesQuery()
                    Layout.fillWidth: true
                    Layout.topMargin: 16
                    Layout.bottomMargin: 8
                    Layout.leftMargin: 10
                    Layout.rightMargin: 10
                    spacing: 8

                    Text {
                        text: "No settings in this tab match \"" + settingsRoot.sidebarQuery + "\"."
                        textFormat: Text.PlainText
                        color: theme.uiTextSecondary
                        font.family: theme.uiFontFamily
                        font.pixelSize: 12
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    Repeater {
                        model: settingsRoot.tabMeta
                        delegate: ActionChip {
                            required property var modelData
                            visible: settingsRoot.tabMatchesQuery(modelData)
                            label: modelData.title
                            onClicked: settingsRoot.activeTab = modelData.tab
                        }
                    }
                }

                // ── TAB 4: SEARCH ─────────────────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 4
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 3
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        spacing: 8

                        Text {
                            text: "Local sources"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        ActionChip {
                            ghost: true
                            label: backend.filesScanning ? "Indexing\u2026" : "Rescan index (" + backend.fileCount + ")"
                            onClicked: {
                                if (!backend.filesScanning) {
                                    backend.rescanFiles()
                                    settingsRoot.systemApplyNote = "Rebuilding file index\u2026"
                                }
                            }
                        }
                    }

                    OpenGroup {
                        // File search + inline prefix segmented control
                        Rectangle {
                            id: fileSearchRow
                            Layout.fillWidth: true
                            implicitHeight: 50
                            radius: 10
                            color: fsHover.hovered ? theme.uiRowHover : "transparent"

                            HoverHandler { id: fsHover }
                            TapHandler {
                                gesturePolicy: TapHandler.WithinBounds
                                onTapped: backend.fileSearchEnabled = !backend.fileSearchEnabled
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 11

                                DimIconBadge { iconName: "folder"; size: 24 }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 1

                                    Text {
                                        text: "File search"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextPrimary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "Index filenames asynchronously using a compact memory arena"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextSecondary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                SegmentedGroup {
                                    ActionChip { segmented: true; label: "f"; checkable: true; active: backend.filePrefix === "f"; onClicked: backend.filePrefix = "f" }
                                    ActionChip { segmented: true; label: "file"; checkable: true; active: backend.filePrefix === "file"; onClicked: backend.filePrefix = "file" }
                                    ActionChip { segmented: true; label: "fd"; checkable: true; active: backend.filePrefix === "fd"; onClicked: backend.filePrefix = "fd" }
                                }

                                ToggleSwitch {
                                    checked: backend.fileSearchEnabled
                                    accessibleName: "Enable file search"
                                    onToggled: function(next) { backend.fileSearchEnabled = next }
                                }
                            }
                        }

                        SettingRow {
                            indentForIcon: true
                            title: "Include files in global search"
                            description: "Show matching files when typing 2+ characters without prefix"
                            checked: backend.includeFilesInGlobalSearch
                            onToggled: function(next) { backend.includeFilesInGlobalSearch = next }
                        }

                        SettingRow {
                            iconName: "window"
                            title: "Preview pane"
                            description: "Expand file and clipboard search with thumbnails or excerpts \u00B7 Ctrl+Shift+P"
                            checked: backend.filePreviewEnabled
                            onToggled: function(next) { backend.filePreviewEnabled = next }
                        }

                        // Emoji picker + inline prefix segmented control
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 50
                            radius: 10
                            color: emHover.hovered ? theme.uiRowHover : "transparent"

                            HoverHandler { id: emHover }
                            TapHandler {
                                gesturePolicy: TapHandler.WithinBounds
                                onTapped: backend.emojiEnabled = !backend.emojiEnabled
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 11

                                DimIconBadge { iconName: "face"; size: 24 }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 1

                                    Text {
                                        text: "Emoji & symbols"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextPrimary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "8-column labeled grid with Frequently used section"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextSecondary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                SegmentedGroup {
                                    ActionChip { segmented: true; label: "em"; checkable: true; active: backend.emojiPrefix === "em"; onClicked: backend.emojiPrefix = "em" }
                                    ActionChip { segmented: true; label: "e"; checkable: true; active: backend.emojiPrefix === "e"; onClicked: backend.emojiPrefix = "e" }
                                    ActionChip { segmented: true; label: ":"; checkable: true; active: backend.emojiPrefix === ":"; onClicked: backend.emojiPrefix = ":" }
                                }

                                ToggleSwitch {
                                    checked: backend.emojiEnabled
                                    accessibleName: "Enable emoji picker"
                                    onToggled: function(next) { backend.emojiEnabled = next }
                                }
                            }
                        }

                        SettingRow {
                            iconName: "calculator"
                            title: "Inline calculator"
                            description: "Evaluate arithmetic, percentages, bases, and unit conversions (= expr)"
                            checked: backend.calculatorEnabled
                            onToggled: function(next) { backend.calculatorEnabled = next }
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Privacy & network" }

                    OpenGroup {
                        // Clipboard history (opt-in)
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 50
                            radius: 10
                            color: cbHover.hovered ? theme.uiRowHover : "transparent"

                            HoverHandler { id: cbHover }
                            TapHandler {
                                gesturePolicy: TapHandler.WithinBounds
                                onTapped: backend.clipboardEnabled = !backend.clipboardEnabled
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 11

                                DimIconBadge { iconName: "clipboard-text"; size: 24 }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 1

                                    RowLayout {
                                        spacing: 7
                                        Text {
                                            text: "Clipboard history"
                                            textFormat: Text.PlainText
                                            color: theme.uiTextPrimary
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                        }
                                        OptInBadge { label: "Opt-in" }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "Reads local history on demand; clears memory on hide & lock"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextSecondary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                SegmentedGroup {
                                    ActionChip { segmented: true; label: "cb"; checkable: true; active: backend.clipboardPrefix === "cb"; onClicked: backend.clipboardPrefix = "cb" }
                                    ActionChip { segmented: true; label: "clip"; checkable: true; active: backend.clipboardPrefix === "clip"; onClicked: backend.clipboardPrefix = "clip" }
                                    ActionChip { segmented: true; label: "v"; checkable: true; active: backend.clipboardPrefix === "v"; onClicked: backend.clipboardPrefix = "v" }
                                }

                                ToggleSwitch {
                                    checked: backend.clipboardEnabled
                                    accessibleName: "Enable clipboard search"
                                    onToggled: function(next) { backend.clipboardEnabled = next }
                                }
                            }
                        }

                        // Google search (opt-in)
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 50
                            radius: 10
                            color: ggHover.hovered ? theme.uiRowHover : "transparent"

                            HoverHandler { id: ggHover }
                            TapHandler {
                                gesturePolicy: TapHandler.WithinBounds
                                onTapped: backend.googleSearchEnabled = !backend.googleSearchEnabled
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 10
                                spacing: 11

                                DimIconBadge { iconName: "search"; size: 24 }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 1

                                    RowLayout {
                                        spacing: 7
                                        Text {
                                            text: "Google search"
                                            textFormat: Text.PlainText
                                            color: theme.uiTextPrimary
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 13
                                            font.weight: Font.Medium
                                        }
                                        OptInBadge { label: "Opt-in" }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "Open google.com in your default browser; off by default"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextSecondary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                SegmentedGroup {
                                    ActionChip { segmented: true; label: "gg"; checkable: true; active: backend.googleSearchPrefix === "gg"; onClicked: backend.googleSearchPrefix = "gg" }
                                    ActionChip { segmented: true; label: "g"; checkable: true; active: backend.googleSearchPrefix === "g"; onClicked: backend.googleSearchPrefix = "g" }
                                    ActionChip { segmented: true; label: "google"; checkable: true; active: backend.googleSearchPrefix === "google"; onClicked: backend.googleSearchPrefix = "google" }
                                }

                                ToggleSwitch {
                                    checked: backend.googleSearchEnabled
                                    accessibleName: "Enable Google search"
                                    onToggled: function(next) { backend.googleSearchEnabled = next }
                                }
                            }
                        }

                        SettingRow {
                            indentForIcon: true
                            title: "Show live suggestions"
                            description: "Fetches Google autocomplete as you type; sends the typed query to Google"
                            checked: backend.googleSuggestionsEnabled
                            onToggled: function(next) { backend.googleSuggestionsEnabled = next }
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Indexed folders" }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                radius: 8
                                color: theme.uiControlSurface
                                border.color: fileRootInput.activeFocus ? theme.uiAccent : theme.uiSeparator
                                border.width: 1

                                FocusRing { shown: fileRootInput.activeFocus; baseRadius: 8 }

                                TextInput {
                                    id: fileRootInput
                                    activeFocusOnTab: true
                                    Accessible.name: "File search root path"
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: theme.uiTextPrimary
                                    selectionColor: theme.uiControlHover
                                    selectedTextColor: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 12
                                    clip: true

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: fileRootInput.text.length === 0
                                        text: "~/Work or /absolute/folder"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextTertiary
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
                            text: settingsRoot.fileRootError
                            textFormat: Text.PlainText
                            color: theme.uiWarning
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        Repeater {
                            model: backend.effectiveFileRoots
                            delegate: RowLayout {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                Layout.bottomMargin: 2
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.monoFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }

                                ActionChip {
                                    ghost: true
                                    label: "Remove"
                                    accessibleName: "Remove " + modelData
                                    onClicked: backend.removeFileSearchRoot(modelData)
                                }
                            }
                        }
                    }
                }

                // ── TAB 0: BOOKMARKS ──────────────────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 0
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 3
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        spacing: 8

                        Text {
                            text: "Browser bookmarks"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        ActionChip {
                            ghost: true
                            label: backend.bookmarksScanning ? "Scanning\u2026" : "Rescan"
                            onClicked: {
                                if (!backend.bookmarksScanning) {
                                    backend.rescanBookmarks()
                                    settingsRoot.systemApplyNote = "Rescanning browser profiles\u2026"
                                }
                            }
                        }
                    }

                    OpenGroup {
                        SettingRow {
                            iconName: "bookmark"
                            title: "Enable browser bookmarks"
                            description: "Search imported bookmarks from selected browsers"
                            checked: backend.bookmarksEnabled
                            onToggled: function(next) { backend.bookmarksEnabled = next }
                        }

                        // Inline prefix input + preset segmented control
                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 50
                            radius: 10
                            color: "transparent"

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 45
                                anchors.rightMargin: 10
                                spacing: 10

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    spacing: 1

                                    Text {
                                        text: "Shortcut prefix"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextPrimary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 13
                                        font.weight: Font.Medium
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: "Type \"" + backend.bookmarkPrefix + "\" then Space, or \"" + backend.bookmarkPrefix + " docs\""
                                        textFormat: Text.PlainText
                                        color: theme.uiTextSecondary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 11
                                        elide: Text.ElideRight
                                    }
                                }

                                SegmentedGroup {
                                    ActionChip { segmented: true; label: "br"; checkable: true; active: backend.bookmarkPrefix === "br"; onClicked: backend.bookmarkPrefix = "br" }
                                    ActionChip { segmented: true; label: "b"; checkable: true; active: backend.bookmarkPrefix === "b"; onClicked: backend.bookmarkPrefix = "b" }
                                    ActionChip { segmented: true; label: "bm"; checkable: true; active: backend.bookmarkPrefix === "bm"; onClicked: backend.bookmarkPrefix = "bm" }
                                    ActionChip { segmented: true; label: "k"; checkable: true; active: backend.bookmarkPrefix === "k"; onClicked: backend.bookmarkPrefix = "k" }
                                }

                                Rectangle {
                                    Layout.preferredWidth: 50
                                    Layout.preferredHeight: 28
                                    radius: 7
                                    color: theme.uiControlSurface
                                    border.color: prefixInput.activeFocus ? theme.uiAccent : theme.uiSeparator
                                    border.width: 1

                                    FocusRing { shown: prefixInput.activeFocus; baseRadius: 7 }

                                    TextInput {
                                        id: prefixInput
                                        objectName: "bookmarkPrefixInput"
                                        activeFocusOnTab: true
                                        Accessible.name: "Bookmark shortcut prefix"
                                        anchors.fill: parent
                                        anchors.leftMargin: 6
                                        anchors.rightMargin: 6
                                        verticalAlignment: TextInput.AlignVCenter
                                        horizontalAlignment: TextInput.AlignHCenter
                                        maximumLength: 6
                                        text: backend.bookmarkPrefix
                                        color: theme.uiTextPrimary
                                        selectionColor: theme.uiControlHover
                                        selectedTextColor: theme.uiTextPrimary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 12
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
                        }

                        SettingRow {
                            indentForIcon: true
                            title: "Include in global search"
                            description: "Show matching bookmarks even without typing the prefix"
                            checked: backend.includeBookmarksInGlobalSearch
                            onToggled: function(next) { backend.includeBookmarksInGlobalSearch = next }
                        }

                        SettingRow {
                            indentForIcon: true
                            title: "Open in source browser"
                            description: "Launch bookmarks in the browser they came from when installed"
                            checked: backend.openBookmarksInSourceBrowser
                            onToggled: function(next) { backend.openBookmarksInSourceBrowser = next }
                        }
                    }

                    HairlineSep {}

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        Layout.bottomMargin: 3
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10

                        Text {
                            text: "Detected browsers"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: backend.bookmarkCount + " total"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                        }
                    }

                    OpenGroup {
                        Item {
                            visible: backend.bookmarkSources.length === 0
                            Layout.fillWidth: true
                            implicitHeight: 54

                            ColumnLayout {
                                anchors.centerIn: parent
                                spacing: 2

                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "No supported browsers found on this OS"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.alignment: Qt.AlignHCenter
                                    text: "Install Brave, Chrome, Chromium, Firefox, or Zen and click Rescan"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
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
                                implicitHeight: 48
                                radius: 10
                                color: bHover.hovered ? theme.uiRowHover : "transparent"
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

                                FocusRing { baseRadius: 10 }

                                HoverHandler {
                                    id: bHover
                                    cursorShape: Qt.PointingHandCursor
                                }
                                TapHandler {
                                    gesturePolicy: TapHandler.WithinBounds
                                    onTapped: backend.setBrowserEnabled(modelData.id, !modelData.enabled)
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 11

                                    Item {
                                        Layout.preferredWidth: 22
                                        Layout.preferredHeight: 22
                                        Layout.alignment: Qt.AlignVCenter

                                        IconTile {
                                            anchors.fill: parent
                                            visible: !(bIconImg.visible)
                                            diameter: 22
                                            cornerRatio: 0.25
                                            iconRatio: 0.62
                                            strokeWidth: 1.7
                                            iconName: "globe"
                                            iconColor: theme.uiTextPrimary
                                            borderWidth: 0
                                            borderColor: "transparent"
                                            tintTop: modelData.enabled && modelData.detected
                                                     ? theme.uiAccent
                                                     : theme.uiControlSurface
                                            tintBottom: modelData.enabled && modelData.detected
                                                        ? theme.uiAccent
                                                        : theme.uiControlSurface
                                        }

                                        Image {
                                            id: bIconImg
                                            anchors.fill: parent
                                            visible: modelData.iconUrl && modelData.iconUrl.length > 0 && status === Image.Ready
                                            source: modelData.iconUrl ? modelData.iconUrl : ""
                                            sourceSize: Qt.size(44, 44)
                                            fillMode: Image.PreserveAspectFit
                                            smooth: true
                                            cache: true
                                            opacity: modelData.enabled ? 1.0 : 0.45
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        spacing: 1

                                        Text {
                                            text: modelData.displayName
                                            textFormat: Text.PlainText
                                            color: theme.uiTextPrimary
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
                                                   ? theme.uiWarning
                                                   : theme.uiTextSecondary
                                            font.family: theme.uiFontFamily
                                            font.pixelSize: 11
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
                    }

                    HairlineSep {}
                    SectionLabel { label: "Custom bookmark paths" }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 30
                                radius: 8
                                color: theme.uiControlSurface
                                border.color: customPathInput.activeFocus ? theme.uiAccent : theme.uiSeparator
                                border.width: 1

                                FocusRing { shown: customPathInput.activeFocus; baseRadius: 8 }

                                TextInput {
                                    id: customPathInput
                                    activeFocusOnTab: true
                                    Accessible.name: "Custom bookmark path"
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    color: theme.uiTextPrimary
                                    selectionColor: theme.uiControlHover
                                    selectedTextColor: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 12
                                    clip: true

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        visible: customPathInput.text.length === 0
                                        text: "~/.config/my-browser or /path/to/Bookmarks"
                                        textFormat: Text.PlainText
                                        color: theme.uiTextTertiary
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
                            text: settingsRoot.customPathError
                            textFormat: Text.PlainText
                            color: theme.uiWarning
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        Repeater {
                            model: backend.customBookmarkPaths
                            delegate: RowLayout {
                                required property string modelData
                                Layout.fillWidth: true
                                Layout.topMargin: 2
                                Layout.bottomMargin: 2
                                spacing: 8

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.monoFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideMiddle
                                }

                                ActionChip {
                                    ghost: true
                                    label: "Remove"
                                    accessibleName: "Remove " + modelData
                                    onClicked: backend.removeCustomBookmarkPath(modelData)
                                }
                            }
                        }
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
                        Layout.topMargin: 4
                        Layout.bottomMargin: 3
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        spacing: 8

                        Text {
                            text: "Surface & variant"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }

                        Item { Layout.fillWidth: true }

                        Item {
                            id: applyDeskLink
                            objectName: "applyDesktopLink"
                            visible: theme.activeThemeId.startsWith("omarchy:")
                            Layout.preferredWidth: applyDeskRow.implicitWidth + 8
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
                                gesturePolicy: TapHandler.WithinBounds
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
                                    color: applyDeskHover.hovered ? theme.uiTextPrimary : theme.uiAccent
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 12
                                    font.weight: Font.Medium
                                }
                            }
                        }

                        ActionChip {
                            objectName: "resetAppearanceButton"
                            ghost: true
                            label: "Reset appearance"
                            accessibleName: "Reset appearance to defaults"
                            onClicked: {
                                backend.resetAppearance()
                                settingsRoot.systemApplyNote = "Appearance reset to defaults"
                            }
                        }
                    }

                    OpenGroup {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    text: "Surface style"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: backend.surfaceMode === "solid"
                                          ? "Opaque theme colors, no backdrop blur"
                                          : "Theme-tinted frosted glass over compositor blur"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            SegmentedGroup {
                                ActionChip {
                                    objectName: "surfaceFrostedChip"
                                    segmented: true
                                    label: "Frosted Glass"
                                    accessibleName: "Frosted Glass surface"
                                    checkable: true
                                    active: backend.surfaceMode !== "solid"
                                    onClicked: backend.surfaceMode = "frosted"
                                }
                                ActionChip {
                                    objectName: "surfaceSolidChip"
                                    segmented: true
                                    label: "Solid"
                                    accessibleName: "Solid surface"
                                    checkable: true
                                    active: backend.surfaceMode === "solid"
                                    onClicked: backend.surfaceMode = "solid"
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    text: "Theme variant"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: theme.supportsAppearance
                                          ? "Light, dark, or matched to the Omarchy theme"
                                          : "This theme uses its native appearance"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            SegmentedGroup {
                                ActionChip {
                                    objectName: "appearanceLightChip"
                                    segmented: true
                                    label: "Light"
                                    accessibleName: "Light appearance"
                                    checkable: true
                                    enabled: theme.supportsAppearance
                                    opacity: enabled ? 1.0 : 0.45
                                    active: backend.appearanceMode === "light"
                                    onClicked: backend.appearanceMode = "light"
                                }
                                ActionChip {
                                    objectName: "appearanceDarkChip"
                                    segmented: true
                                    label: "Dark"
                                    accessibleName: "Dark appearance"
                                    checkable: true
                                    enabled: theme.supportsAppearance
                                    opacity: enabled ? 1.0 : 0.45
                                    active: backend.appearanceMode === "dark"
                                    onClicked: backend.appearanceMode = "dark"
                                }
                                ActionChip {
                                    objectName: "appearanceSystemChip"
                                    segmented: true
                                    label: "System"
                                    accessibleName: "System appearance"
                                    checkable: true
                                    enabled: theme.supportsAppearance
                                    opacity: enabled ? 1.0 : 0.45
                                    active: backend.appearanceMode === "system"
                                    onClicked: backend.appearanceMode = "system"
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 46
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    text: "Corner radius"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "Superellipse corner radius for launcher and Settings"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            SegmentedGroup {
                                ActionChip { segmented: true; label: "Auto"; checkable: true; active: backend.cornerRadiusOverride < 0; onClicked: backend.cornerRadiusOverride = -1 }
                                ActionChip { segmented: true; label: "0"; checkable: true; active: backend.cornerRadiusOverride === 0; onClicked: backend.cornerRadiusOverride = 0 }
                                ActionChip { segmented: true; label: "4"; checkable: true; active: backend.cornerRadiusOverride === 4; onClicked: backend.cornerRadiusOverride = 4 }
                                ActionChip { segmented: true; label: "8"; checkable: true; active: backend.cornerRadiusOverride === 8; onClicked: backend.cornerRadiusOverride = 8 }
                                ActionChip { segmented: true; label: "12"; checkable: true; active: backend.cornerRadiusOverride === 12; onClicked: backend.cornerRadiusOverride = 12 }
                                ActionChip { segmented: true; label: "16"; checkable: true; active: backend.cornerRadiusOverride === 16; onClicked: backend.cornerRadiusOverride = 16 }
                            }
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Default themes" }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        Layout.topMargin: 2
                        Layout.bottomMargin: 4
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 8

                        Repeater {
                            model: settingsRoot.defaultThemeOptions
                            delegate: ThemeTile {
                                option: modelData
                            }
                        }
                    }

                    SectionLabel { label: "Built-in themes" }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        Layout.topMargin: 2
                        Layout.bottomMargin: 4
                        columns: 3
                        columnSpacing: 8
                        rowSpacing: 8

                        Repeater {
                            model: settingsRoot.builtInThemeOptions
                            delegate: ThemeTile {
                                option: modelData
                            }
                        }
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 10
                        Layout.bottomMargin: 4
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        spacing: 8

                        Text {
                            text: "Omarchy themes"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }

                        Item { Layout.fillWidth: true }

                        Rectangle {
                            Layout.preferredWidth: 170
                            Layout.preferredHeight: 26
                            radius: 7
                            color: theme.uiControlSurface
                            border.color: themeSearchInput.activeFocus ? theme.uiAccent : theme.uiSeparator
                            border.width: 1

                            IconView {
                                anchors.left: parent.left
                                anchors.leftMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                name: "search"
                                color: theme.uiTextSecondary
                                size: 12
                                strokeWidth: 1.7
                            }

                            Text {
                                anchors.left: parent.left
                                anchors.leftMargin: 25
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                visible: themeSearchInput.text.length === 0
                                text: "Search themes"
                                textFormat: Text.PlainText
                                color: theme.uiTextTertiary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }

                            TextInput {
                                id: themeSearchInput
                                objectName: "themeSearchInput"
                                anchors.left: parent.left
                                anchors.leftMargin: 25
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                activeFocusOnTab: true
                                Accessible.name: "Search Omarchy themes"
                                color: theme.uiTextPrimary
                                selectionColor: theme.uiControlHover
                                selectedTextColor: theme.uiTextPrimary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                                clip: true
                                text: settingsRoot.themeSearchQuery
                                onTextEdited: settingsRoot.themeSearchQuery = text
                                Keys.onEscapePressed: function(event) {
                                    if (settingsRoot.themeSearchQuery.length > 0) {
                                        settingsRoot.themeSearchQuery = ""
                                        event.accepted = true
                                    }
                                }
                            }
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        Layout.topMargin: 2
                        Layout.bottomMargin: 4
                        columns: 3
                        columnSpacing: 8
                        rowSpacing: 8

                        Repeater {
                            model: settingsRoot.omarchyThemeOptions
                            delegate: ThemeTile {
                                option: modelData
                            }
                        }

                        Text {
                            visible: settingsRoot.omarchyThemeOptions.length === 0
                            Layout.columnSpan: 3
                            Layout.fillWidth: true
                            Layout.topMargin: 8
                            Layout.bottomMargin: 8
                            horizontalAlignment: Text.AlignHCenter
                            text: settingsRoot.themeSearchQuery.length > 0
                                  ? "No matching themes"
                                  : "No Omarchy themes installed"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Display" }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 8
                        rowSpacing: 0

                        SettingRow {
                            title: "Compact rows"
                            description: "Tighter spacing to fit more results"
                            checked: backend.compactRows
                            onToggled: function(next) { backend.compactRows = next }
                        }
                        SettingRow {
                            title: "Show icons"
                            description: "App icons and dimensional glyphs"
                            checked: backend.showIcons
                            onToggled: function(next) { backend.showIcons = next }
                        }
                        SettingRow {
                            title: "Show section headers"
                            description: "Group empty-query results"
                            checked: backend.showSectionHeaders
                            onToggled: function(next) { backend.showSectionHeaders = next }
                        }
                        SettingRow {
                            title: "Show footer strip"
                            description: "Bottom bar with Options menu"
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

                    SectionLabel { label: "Startup & onboarding"; Layout.topMargin: 4 }

                    OpenGroup {
                        SettingRow {
                            objectName: "settingsLaunchAtLogin"
                            iconName: "gear"
                            title: "Launch at login"
                            description: backend.desktopIntegration.autostartAvailable
                                         ? (backend.desktopIntegration.usingXdgAutostart
                                            ? "Start TinySpot via XDG autostart (tinyspot.desktop) when you sign in"
                                            : "Start TinySpot in the background when you sign in")
                                         : "Launch at login is unavailable in this environment"
                            checked: backend.desktopIntegration.launchAtLogin
                            interactiveToggle: backend.desktopIntegration.autostartAvailable
                            opacity: backend.desktopIntegration.autostartAvailable ? 1.0 : 0.65
                            onToggled: function(next) { settingsRoot.setLaunchAtLogin(next) }
                        }

                        Text {
                            objectName: "settingsLaunchAtLoginError"
                            visible: settingsRoot.launchAtLoginError.length > 0
                            Layout.fillWidth: true
                            Layout.leftMargin: 45
                            Layout.rightMargin: 10
                            Layout.bottomMargin: 4
                            text: settingsRoot.launchAtLoginError
                            textFormat: Text.PlainText
                            color: theme.uiWarning
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            wrapMode: Text.Wrap
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 48
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 11

                            DimIconBadge { iconName: "palette"; size: 24 }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    text: "Welcome Guide"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: "Explore TinySpot's features and shortcuts again"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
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

                    HairlineSep {}
                    SectionLabel { label: "Enabled sources" }

                    OpenGroup {
                        SettingRow {
                            iconName: "apps"
                            title: "Applications"
                            description: "Show installed desktop applications"
                            checked: backend.showApps
                            onToggled: function(next) { backend.showApps = next }
                        }
                        SettingRow {
                            iconName: "window"
                            title: "Open windows"
                            description: "Track and focus live Hyprland windows"
                            checked: backend.showWindows
                            onToggled: function(next) { backend.showWindows = next }
                        }
                        SettingRow {
                            iconName: "gear"
                            title: "System controls"
                            description: "Allowlisted Omarchy commands (Night Light, DND, Capture, Restart)"
                            checked: backend.showSystemControls
                            onToggled: function(next) { backend.showSystemControls = next }
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Adaptive ranking" }

                    OpenGroup {
                        SettingRow {
                            title: "Learn from usage"
                            description: "Boost frequently and recently used items locally (opaque IDs only)"
                            checked: backend.adaptiveRankingEnabled
                            onToggled: function(next) { backend.adaptiveRankingEnabled = next }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 38
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 10

                            Text {
                                Layout.fillWidth: true
                                text: "Stored usage items: " + backend.usageItemCount
                                textFormat: Text.PlainText
                                color: theme.uiTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                            }

                            ActionChip {
                                ghost: true
                                label: "Reset ranking"
                                onClicked: {
                                    backend.resetUsageHistory()
                                    settingsRoot.systemApplyNote = "Local usage ranking cleared"
                                }
                            }
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Behavior" }

                    OpenGroup {
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 44
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            spacing: 10

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 1

                                Text {
                                    text: "Max default results"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                }
                                Text {
                                    text: "Shown before typing in global search"
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                }
                            }

                            SegmentedGroup {
                                ActionChip { segmented: true; label: "8"; checkable: true; active: backend.maxVisibleResults === 8; onClicked: backend.maxVisibleResults = 8 }
                                ActionChip { segmented: true; label: "12"; checkable: true; active: backend.maxVisibleResults === 12; onClicked: backend.maxVisibleResults = 12 }
                                ActionChip { segmented: true; label: "20"; checkable: true; active: backend.maxVisibleResults === 20; onClicked: backend.maxVisibleResults = 20 }
                                ActionChip { segmented: true; label: "30"; checkable: true; active: backend.maxVisibleResults === 30; onClicked: backend.maxVisibleResults = 30 }
                                ActionChip { segmented: true; label: "50"; checkable: true; active: backend.maxVisibleResults === 50; onClicked: backend.maxVisibleResults = 50 }
                            }
                        }

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 2
                            columnSpacing: 8
                            rowSpacing: 0

                            SettingRow {
                                title: "Clear query on open"
                                description: "Fresh search input each toggle"
                                checked: backend.clearQueryOnOpen
                                onToggled: function(next) { backend.clearQueryOnOpen = next }
                            }
                            SettingRow {
                                title: "Restore focus on cancel"
                                description: "Return focus on Escape"
                                checked: backend.restoreFocusOnCancel
                                onToggled: function(next) { backend.restoreFocusOnCancel = next }
                            }
                            SettingRow {
                                title: "Dismiss on blur"
                                description: "Hide when focus leaves"
                                checked: backend.closeOnBlur
                                onToggled: function(next) { backend.closeOnBlur = next }
                            }
                        }
                    }
                }

                // ── TAB 3: SHORTCUTS & DIAGNOSTICS ────────────────────────
                ColumnLayout {
                    visible: settingsRoot.activeTab === 3
                    enabled: visible
                    Layout.fillWidth: true
                    spacing: 0

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.topMargin: 4
                        Layout.bottomMargin: 4
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10

                        Text {
                            text: "Keyboard shortcuts"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        Item { Layout.fillWidth: true }
                        Text {
                            text: "Super+Space untouched"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                        }
                    }

                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 16
                        rowSpacing: 2

                        Repeater {
                            model: [
                                { keys: "Alt+Space", desc: "Toggle launcher" },
                                { keys: "Ctrl+K", desc: "Open actions menu" },
                                { keys: "Ctrl+,", desc: "Open or close Settings" },
                                { keys: "Ctrl+Shift+P", desc: "Toggle preview pane" },
                                { keys: backend.filePrefix + " Space <q>", desc: "Search indexed files" },
                                { keys: backend.emojiPrefix + " Space <q>", desc: "Open emoji picker grid" },
                                { keys: backend.clipboardPrefix + " Space <q>", desc: "Browse clipboard history" },
                                { keys: backend.bookmarkPrefix + " Space <q>", desc: "Search browser bookmarks" },
                                { keys: backend.googleSearchPrefix + " Space <q>", desc: "Search Google (opt-in)" },
                                { keys: "= <expr>", desc: "Evaluate math or units" },
                                { keys: "Ctrl+U", desc: "Clear current query" },
                                { keys: "Ctrl+Bksp", desc: "Delete preceding word" },
                                { keys: "Ctrl+N / P", desc: "Move selection down / up" },
                                { keys: "Alt+Down", desc: "Open emoji category picker" },
                                { keys: "Esc", desc: "Clear, go back, or close" }
                            ]

                            delegate: Rectangle {
                                id: shortcutRow
                                required property var modelData
                                Layout.fillWidth: true
                                implicitHeight: 28
                                radius: 7
                                color: skHover.hovered ? theme.uiRowHover : "transparent"

                                HoverHandler { id: skHover }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    spacing: 8

                                    Text {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 0
                                        text: shortcutRow.modelData.desc
                                        textFormat: Text.PlainText
                                        color: theme.uiTextSecondary
                                        font.family: theme.uiFontFamily
                                        font.pixelSize: 12
                                        elide: Text.ElideRight
                                    }

                                    SmallKeyCap { label: shortcutRow.modelData.keys }
                                }
                            }
                        }
                    }

                    HairlineSep {}
                    SectionLabel { label: "Diagnostics" }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.leftMargin: 10
                        Layout.rightMargin: 10
                        Layout.topMargin: 2
                        spacing: 4

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            Text {
                                text: "Renderer: " + backend.backendName + " \u00B7 layer-shell: " + (backend.layerShell ? "active" : "inactive")
                                textFormat: Text.PlainText
                                color: theme.uiTextPrimary
                                font.family: theme.monoFontFamily
                                font.pixelSize: 12
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                text: "Theme: " + theme.activeThemeName + " \u00B7 radius: " + settingsRoot.cardRadius + "px"
                                textFormat: Text.PlainText
                                color: theme.uiTextSecondary
                                font.family: theme.monoFontFamily
                                font.pixelSize: 12
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "Config: " + backend.settingsConfigPath
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.monoFontFamily
                            font.pixelSize: 11
                            elide: Text.ElideMiddle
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
            anchors.rightMargin: 4
            width: 4
            z: 20
            color: theme.uiTextPrimary
            opacity: settingsScrollThumb.dragging ? 0.55
                                                  : (settingsScrollThumb.hovered ? 0.45 : 0.30)
            visible: hasOverflow
        }

        // Fixed status/error note floating right above the footer strip.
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
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.bottomMargin: 8
            height: noteText.implicitHeight + 14
            radius: 10
            color: theme.uiPopoverBackground
            border.color: statusNote.isError ? theme.uiWarningBorder : theme.uiPopoverBorder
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
                color: statusNote.isError ? theme.uiWarning : theme.uiAccent
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
                wrapMode: Text.Wrap
            }
        }
    }

    // ── Footer strip (mirrors launcher's 40px footer with superellipse corners) ──

    Item {
        id: footerStrip
        x: 0
        y: settingsRoot.height - settingsRoot.footerHeight
        width: settingsRoot.width
        height: settingsRoot.footerHeight
        z: 6

        Shape {
            anchors.fill: parent
            ShapePath {
                fillColor: theme.uiFooterFill
                strokeColor: "transparent"
                strokeWidth: 0
                PathSvg {
                    path: Icons.smoothBottomPath(footerStrip.width, footerStrip.height,
                                                 settingsRoot.panelRadius, 1)
                }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            height: 1
            color: theme.uiSeparator
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 18
            anchors.rightMargin: 14
            spacing: 10

            Rectangle {
                Layout.preferredWidth: 6
                Layout.preferredHeight: 6
                radius: 3
                color: theme.uiSuccess
            }

            Text {
                text: backend.fileCount + " files \u00B7 " + backend.bookmarkCount + " bookmarks"
                textFormat: Text.PlainText
                color: theme.uiTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 12
            }

            Item { Layout.fillWidth: true }

            ActionChip {
                id: resetRow
                ghost: true
                label: "Reset defaults"
                accessibleName: "Reset defaults"
                onClicked: {
                    backend.resetSettings()
                    settingsRoot.systemApplyNote = "Defaults restored"
                }
            }

            Rectangle {
                id: backFooterHint
                Layout.preferredHeight: 28
                Layout.preferredWidth: backFooterRow.implicitWidth + 10
                radius: 8
                color: backFootHover.hovered ? theme.uiRowHover : "transparent"
                activeFocusOnTab: true

                Accessible.role: Accessible.Button
                Accessible.name: "Back to search"
                Accessible.focusable: true
                Accessible.onPressAction: backend.closeSettings()

                Keys.onSpacePressed: backend.closeSettings()
                Keys.onReturnPressed: backend.closeSettings()
                Keys.onEnterPressed: backend.closeSettings()

                FocusRing { baseRadius: 8 }

                HoverHandler {
                    id: backFootHover
                    cursorShape: Qt.PointingHandCursor
                }
                TapHandler {
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: backend.closeSettings()
                }

                Row {
                    id: backFooterRow
                    anchors.centerIn: parent
                    spacing: 6

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: ctrlCommaTxt.implicitWidth + 10
                        height: 20
                        radius: 6
                        color: theme.uiControlSurface
                        border.color: theme.uiControlBorder
                        border.width: 1

                        Text {
                            id: ctrlCommaTxt
                            anchors.centerIn: parent
                            text: "Ctrl+,"
                            textFormat: Text.PlainText
                            color: theme.uiTextPrimary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 10
                            font.weight: Font.Medium
                        }
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Back to search"
                        textFormat: Text.PlainText
                        color: backFootHover.hovered ? theme.uiTextPrimary : theme.uiTextSecondary
                        font.family: theme.uiFontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }
                }
            }
        }
    }
}

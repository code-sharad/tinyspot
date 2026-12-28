import QtQuick
import QtQuick.Layouts
import QtQuick.Shapes
import "icons.js" as Icons

// TinySpot — Tinycast-derived floating command palette.
// Geometry, type scale and the monochrome alpha ramp mirror Tinycast's design
// system (docs/TINYCAST-UI.md): a translucent scrim over compositor blur, a
// borderless search header, floating list rows that dissolve at the bars, and
// a compact footer strip holding the unified Options menu.
Window {
    id: root
    readonly property int compactWidth: 750
    readonly property int expandedWidth: 1000
    readonly property int previewPaneDefaultWidth: 340
    readonly property int previewPaneMinWidth: 240
    readonly property int previewPaneMaxWidth: 520
    property int previewPaneWidth: root.previewPaneDefaultWidth
    // Test-only override for offscreen runs, whose virtual screen may be narrower than expandedWidth.
    property bool forcePreviewPane: false
    readonly property bool previewPaneFits: root.forcePreviewPane
                                            || !root.screen || root.screen.width <= 0
                                            || root.screen.width >= root.expandedWidth + 24
    readonly property bool filePreviewMode: backend.fileMode && backend.fileSearchEnabled
    readonly property bool clipboardPreviewMode: backend.clipboardMode && backend.clipboardEnabled
    readonly property bool previewRequested: (root.filePreviewMode || root.clipboardPreviewMode)
                                             && backend.filePreviewEnabled
                                             && !backend.settingsOpen && !backend.onboardingOpen
    readonly property bool previewPaneVisible: root.previewRequested && root.previewPaneFits
    readonly property bool emojiGridMode: backend.emojiMode && backend.emojiEnabled
    onEmojiGridModeChanged: {
        if (!emojiGridMode)
            emojiMenuOpen = false
    }
    readonly property bool onboardingActive: backend.onboardingOpen
    readonly property int onboardingWidth: 680
    readonly property int onboardingHeight: 480
    width: root.onboardingActive ? root.onboardingWidth
                                 : (root.previewPaneVisible ? root.expandedWidth : root.compactWidth)
    height: root.onboardingActive ? root.onboardingHeight : 475
    visible: false
    color: "transparent"
    title: "TinySpot"
    flags: Qt.FramelessWindowHint | Qt.Window

    Component.onCompleted: backend.setFilePreviewPaneAvailable(root.previewPaneVisible)
    onPreviewPaneVisibleChanged: backend.setFilePreviewPaneAvailable(root.previewPaneVisible)

    // Kept as the effective theme radius for diagnostics and existing settings;
    // the Tinycast palette itself defaults to its native 26px corner until the
    // user explicitly overrides the corner radius.
    readonly property int cardRadius: Math.min(16, Math.max(0, theme.radius))
    readonly property int panelRadius: theme.radiusOverride >= 0
                                       ? Math.min(26, Math.max(0, theme.radius))
                                       : 26

    // Tinycast geometry tokens.
    readonly property int headerHeight: 42
    readonly property int headerPadding: 14
    readonly property int headerExtent: headerHeight + headerPadding
    readonly property int footerStripHeight: 40
    readonly property int footerReservedHeight: backend.showFooterStrip ? footerStripHeight : 0
    readonly property int listInset: 8
    readonly property int listTopInset: 10
    readonly property int rowIconSize: 26
    readonly property int rowHeight: 36
    readonly property int rowGap: 2
    readonly property int rowLeftInset: 8
    readonly property int rowRightInset: 14
    readonly property int scrollbarWidth: 4
    readonly property int scrollbarRightMargin: 4
    readonly property int rowRadius: 10
    readonly property int sectionSpacing: 12
    readonly property int sectionHeaderBottom: 6
    readonly property int sectionLineHeight: 14
    readonly property int calcCardHeight: 108
    readonly property int menuRowHeight: 36
    readonly property int menuIconSize: 20
    readonly property int emojiGridInset: 16
    readonly property int emojiSpacing: 8
    readonly property int emojiCellRadius: 12

    property bool optionsOpen: false
    property bool emojiMenuOpen: false
    property bool emojiJumping: false
    property var settingsViewRef: null
    property string optionsQuery: ""
    property string emojiMenuQuery: ""
    property int optionsSelected: 0
    property int emojiMenuSelected: 0
    property string hudMessage: ""
    property bool scrollThumbActive: false
    property bool emojiScrollActive: false
    property bool scrollReady: false
    property real lastScrollY: 0

    readonly property bool subScreen: backend.bookmarkMode || backend.fileMode
                                      || backend.clipboardMode || backend.emojiMode
                                      || backend.googleMode
    readonly property bool anyMenuOpen: optionsOpen || emojiMenuOpen || backend.actionsOpen

    readonly property var appMenuItems: {
        const items = [
            { id: "settings", section: "Launcher", title: "Settings", detail: "Theme, appearance, search sources, shortcuts", iconName: "gear", shortcut: "Ctrl+," }
        ]
        if (backend.fileSearchEnabled)
            items.push({ id: "mode:file", section: "Search", title: "Search files", detail: "Find files and folders by name", iconName: "search", shortcut: backend.filePrefix })
        if (backend.emojiEnabled)
            items.push({ id: "mode:emoji", section: "Search", title: "Emoji & symbols", detail: "Browse and search emoji", iconName: "face", shortcut: backend.emojiPrefix })
        if (backend.clipboardEnabled)
            items.push({ id: "mode:clipboard", section: "Search", title: "Clipboard history", detail: "Filter recent clipboard entries", iconName: "clipboard", shortcut: backend.clipboardPrefix })
        if (backend.bookmarksEnabled)
            items.push({ id: "mode:bookmarks", section: "Search", title: "Search bookmarks", detail: "Search imported browser bookmarks", iconName: "bookmark", shortcut: backend.bookmarkPrefix })
        if (backend.googleSearchEnabled)
            items.push({ id: "mode:google", section: "Search", title: "Search Google", detail: "Search the web with suggestions", iconName: "search", shortcut: backend.googleSearchPrefix })
        return items
    }

    function optionMatches(q, row) {
        if (!q)
            return true
        const hay = (String(row.title || "") + " " + String(row.detail || "") + " " + String(row.shortcut || "")).toLowerCase()
        const parts = q.split(/\s+/)
        for (let i = 0; i < parts.length; ++i) {
            if (parts[i].length > 0 && hay.indexOf(parts[i]) < 0)
                return false
        }
        return true
    }

    readonly property var optionsRows: {
        const q = optionsQuery.trim().toLowerCase()
        const rows = []
        const menuItems = root.appMenuItems || []
        let currentSection = ""
        for (let i = 0; i < menuItems.length; ++i) {
            const item = menuItems[i]
            if (!root.optionMatches(q, item))
                continue
            const section = String(item.section || "Launcher")
            if (section !== currentSection) {
                rows.push({ type: "header", selectable: false, title: section, count: "" })
                currentSection = section
            }
            rows.push({ type: "menu", selectable: true, id: String(item.id || ""),
                        title: String(item.title || ""), detail: String(item.detail || ""),
                        shortcut: String(item.shortcut || ""), iconName: String(item.iconName || "gear") })
        }
        return rows
    }

    readonly property int optionsContentHeight: {
        const rows = root.optionsRows
        let h = 0
        for (let i = 0; i < rows.length; ++i) {
            const t = rows[i].type
            h += t === "header" ? 26 : 42
        }
        if (rows.length > 1)
            h += rows.length - 1
        return h
    }
    readonly property int optionsMaxHeight: Math.max(120, Math.min(392, root.height - root.footerReservedHeight - 16))
    readonly property int optionsPopoverHeight: Math.min(root.optionsMaxHeight, Math.max(96, 39 + 16 + root.optionsContentHeight))

    readonly property var emojiMenuItems: {
        const out = []
        if (backend.frequentEmojis.length > 0)
            out.push({ id: "Frequent", title: "Frequently used", glyph: root.emojiCategoryGlyph("Frequent") })
        const cats = backend.emojiCategories
        for (let i = 0; i < cats.length; ++i) {
            const c = cats[i]
            out.push({ id: c.id, title: c.title, glyph: root.emojiCategoryGlyph(c.id) })
        }
        return out
    }

    readonly property var filteredEmojiMenuItems: {
        const q = emojiMenuQuery.trim().toLowerCase()
        if (q.length === 0)
            return emojiMenuItems
        const out = []
        for (let i = 0; i < emojiMenuItems.length; ++i) {
            if (String(emojiMenuItems[i].title).toLowerCase().indexOf(q) >= 0)
                out.push(emojiMenuItems[i])
        }
        return out
    }

    readonly property var emojiSectionGroups: {
        if (!root.emojiGridMode)
            return []
        const secs = backend.emojiSections
        const res = backend.results
        const groups = []
        for (let s = 0; s < secs.length; ++s) {
            const sec = secs[s]
            const start = sec.startIndex
            const count = sec.count
            if (count <= 0)
                continue
            const end = Math.min(res.length, start + count)
            const items = []
            for (let i = start; i < end; ++i) {
                const entry = res[i]
                items.push({
                    index: i,
                    icon: entry.icon,
                    primaryTitle: entry.primaryTitle
                })
            }
            if (items.length > 0) {
                groups.push({
                    id: sec.id,
                    title: sec.title,
                    count: items.length,
                    isFirst: groups.length === 0,
                    items: items
                })
            }
        }
        return groups
    }

    readonly property int emojiMenuRowHeight: 29
    readonly property int emojiMenuDivider: filteredEmojiMenuItems.length > 1
            && filteredEmojiMenuItems[0].id === "Frequent" ? 8 : 0
    readonly property int emojiMenuListBody: {
        const n = Math.min(7, Math.max(1, filteredEmojiMenuItems.length))
        return n * emojiMenuRowHeight + n - 1 + emojiMenuDivider
    }
    readonly property int emojiMenuHeight: 8 + 30 + 8 + emojiMenuListBody + 8

    readonly property bool actionsFrosted: theme.surfaceMode !== "solid"
    readonly property color actionSheetFill: actionsFrosted
                                             ? Qt.alpha(theme.uiPopoverBackground,
                                                        theme.light ? 0.28 : 0.24)
                                             : Qt.alpha(theme.uiPopoverBackground, 1)
    readonly property color actionPanelFill: actionsFrosted
                                             ? Qt.alpha(theme.uiPanelFill,
                                                        theme.light ? 0.54 : 0.50)
                                             : theme.uiPanelFill
    readonly property int actionRowHeight: 46
    readonly property int actionRowGap: 2
    readonly property int actionPaddingY: 8
    readonly property int actionHintBarHeight: 32
    readonly property int actionMenuListBody: {
        const actions = backend.currentActions || []
        const n = actions.length
        if (n === 0)
            return 46
        let h = 0
        for (let i = 0; i < n; ++i) {
            const showSec = actions[i].showSection === true
            if (showSec)
                h += (i === 0 ? 20 : 28)
            h += actionRowHeight + (i > 0 ? actionRowGap : 0)
        }
        return h
    }
    readonly property int actionMenuHeaderHeight: 0
    readonly property int actionMenuHeight: {
        const maxAvail = Math.max(120, root.height - root.headerExtent - 54)
        return Math.min(maxAvail, actionMenuListBody + actionPaddingY * 2 + 1 + actionHintBarHeight)
    }

    // ── Helper functions ───────────────────────────────────────────────────

    function capitalize(text) {
        if (!text)
            return ""
        return text.charAt(0).toUpperCase() + text.slice(1)
    }

    function sentenceCase(label) {
        if (!label)
            return ""
        return capitalize(String(label).toLowerCase())
    }

    function sectionTitle(label) {
        const s = sentenceCase(label)
        const idx = s.indexOf(" \u00B7 ")
        return idx >= 0 ? s.slice(0, idx) : s
    }

    function sectionCount(label) {
        const raw = String(label || "")
        const idx = raw.indexOf(" \u00B7 ")
        return idx >= 0 ? raw.slice(idx + 3) : ""
    }

    function rowSectionTitle(modelData, isCalc) {
        if (isCalc)
            return "Calculator"
        if (modelData && modelData.showGroup === true)
            return sectionTitle(modelData.groupLabel)
        return "Results"
    }

    function rowSectionCount(modelData, isCalc) {
        if (isCalc || !modelData || modelData.showGroup !== true)
            return ""
        return sectionCount(modelData.groupLabel)
    }

    function shortcutKeys(shortcut) {
        if (!shortcut)
            return []
        const s = String(shortcut).trim()
        if (s === "Enter" || s === "Return")
            return ["\u21B5"]
        if (s === "Esc" || s === "Escape")
            return ["esc"]
        if (s === "Up/Down")
            return ["\u2191", "\u2193"]
        if (s === "Ctrl+K")
            return ["Ctrl", "K"]
        const parts = s.split("+").filter(function(p) { return p.length > 0 })
        return parts.length > 0 ? parts : [s]
    }

    function rowSecondaryText(modelData) {
        if (!modelData)
            return ""
        if (modelData.titleTag.length > 0)
            return modelData.titleTag
        if (!backend.showIcons && modelData.detailWithoutIcons)
            return modelData.detailWithoutIcons
        return modelData.detail || ""
    }

    function rowAccessibleDetail(modelData) {
        if (!modelData)
            return ""
        return modelData.accessibleDetail || modelData.detail || ""
    }

    function emojiCategoryGlyph(id) {
        switch (id) {
        case "Frequent": return "🕘"
        case "Smileys": return "😊"
        case "Gestures": return "👋"
        case "Nature": return "🌿"
        case "Food": return "☕"
        case "Travel": return "✈️"
        case "Tech": return "💻"
        case "Hearts": return "❤️"
        default: return "🔣"
        }
    }

    function modePrefix() {
        if (backend.emojiMode)
            return String(backend.emojiPrefix) + " "
        if (backend.clipboardMode)
            return String(backend.clipboardPrefix) + " "
        if (backend.fileMode)
            return String(backend.filePrefix) + " "
        if (backend.bookmarkMode)
            return String(backend.bookmarkPrefix) + " "
        if (backend.googleMode)
            return String(backend.googleSearchPrefix) + " "
        return ""
    }

    function fieldText() {
        const p = modePrefix()
        if (p.length > 0 && backend.query.toLowerCase().startsWith(p.toLowerCase()))
            return backend.query.slice(p.length)
        return backend.query
    }

    function applyFieldText(text) {
        const p = modePrefix()
        if (p.length > 0)
            backend.query = p + text
        else
            backend.query = text
    }

    function wordDeleteRange(text, cursorPos, selStart, selEnd) {
        const lo = Math.min(selStart, selEnd)
        const hi = Math.max(selStart, selEnd)
        if (lo !== hi)
            return { start: lo, end: hi }
        let i = cursorPos
        while (i > 0 && /\s/.test(text.charAt(i - 1)))
            --i
        while (i > 0 && !/\s/.test(text.charAt(i - 1)))
            --i
        return { start: i, end: cursorPos }
    }

    function pasteIntoSearch() {
        const clean = backend.normalizedClipboardText()
        if (clean.length === 0)
            return
        const start = Math.min(searchInput.selectionStart, searchInput.selectionEnd)
        const end = Math.max(searchInput.selectionStart, searchInput.selectionEnd)
        const next = searchInput.text.slice(0, start) + clean + searchInput.text.slice(end)
        root.applyFieldText(next)
        searchInput.cursorPosition = start + clean.length
    }

    function deleteWordInSearch() {
        const range = root.wordDeleteRange(searchInput.text, searchInput.cursorPosition,
                                           searchInput.selectionStart, searchInput.selectionEnd)
        const next = searchInput.text.slice(0, range.start) + searchInput.text.slice(range.end)
        root.applyFieldText(next)
        searchInput.cursorPosition = range.start
    }

    function deleteWordInActionQuery() {
        const range = root.wordDeleteRange(actionInput.text, actionInput.cursorPosition,
                                           actionInput.selectionStart, actionInput.selectionEnd)
        const next = actionInput.text.slice(0, range.start) + actionInput.text.slice(range.end)
        backend.actionQuery = next
        actionInput.cursorPosition = range.start
    }

    function deleteWordInOptionsQuery() {
        const range = root.wordDeleteRange(optionsInput.text, optionsInput.cursorPosition,
                                           optionsInput.selectionStart, optionsInput.selectionEnd)
        const next = optionsInput.text.slice(0, range.start) + optionsInput.text.slice(range.end)
        root.optionsQuery = next
        root.optionsSelected = 0
        Qt.callLater(function() {
            root.ensureOptionSelection()
            optionsInput.cursorPosition = range.start
        })
        optionsInput.cursorPosition = range.start
    }

    function calcExpressionText() {
        return backend.query.trim().replace(/^=/, "").trim().replace(/\s+(?:to|in)\s+.*$/i, "")
    }

    function calcUnitLabel(unit) {
        const key = String(unit).toLowerCase()
        const names = {
            km: "Kilometers", m: "Meters", cm: "Centimeters", mm: "Millimeters",
            mi: "Miles", mile: "Miles", miles: "Miles", in: "Inches", inch: "Inches", inches: "Inches",
            ft: "Feet", foot: "Feet", feet: "Feet", yd: "Yards", yard: "Yards", yards: "Yards",
            kg: "Kilograms", g: "Grams", gram: "Grams", grams: "Grams", mg: "Milligrams",
            oz: "Ounces", lb: "Pounds", lbs: "Pounds",
            kb: "Kilobytes", mb: "Megabytes", gb: "Gigabytes", tb: "Terabytes",
            kib: "Kibibytes", mib: "Mebibytes", gib: "Gibibytes", tib: "Tebibytes",
            ms: "Milliseconds", s: "Seconds", sec: "Seconds", min: "Minutes", mins: "Minutes",
            h: "Hours", hr: "Hours", hrs: "Hours", d: "Days", day: "Days", days: "Days",
            c: "Celsius", celsius: "Celsius", f: "Fahrenheit", fahrenheit: "Fahrenheit",
            k: "Kelvin", kelvin: "Kelvin"
        }
        return names[key] || capitalize(key)
    }

    function kindLabelFor(modelData) {
        if (!modelData)
            return ""
        if (modelData.kind === "CLIP")
            return ""
        if (backend.fileMode && modelData.kind === "FILE")
            return ""
        if (backend.bookmarkMode && modelData.kind === "BOOKMARK")
            return ""
        if (backend.googleMode && modelData.kind === "GOOGLE")
            return ""
        if (modelData.kind === "APP")
            return "Application"
        if (modelData.kind === "LAUNCHER")
            return "System Setting"
        if (modelData.kind === "OMARCHY")
            return modelData.id === "omarchy:theme" ? "System Setting" : "System Action"
        if (modelData.kind === "GOOGLE")
            return "Search"
        return modelData.kindLabel || ""
    }

    function calcSourceBadge() {
        const q = backend.query.trim().replace(/^=/, "").trim()
        const m = q.match(/^[-+]?[\d.,_]+(?:[eE][-+]?\d+)?\s*°?([A-Za-z]+)\s+(?:to|in)\s+°?[A-Za-z]+$/)
        if (m)
            return calcUnitLabel(m[1])
        return "Expression"
    }

    function calcTargetBadge(detail) {
        const q = backend.query.trim().replace(/^=/, "").trim()
        const m = q.match(/^[-+]?[\d.,_]+(?:[eE][-+]?\d+)?\s*°?[A-Za-z]+\s+(?:to|in)\s+°?([A-Za-z]+)$/)
        if (m)
            return calcUnitLabel(m[1])
        const clean = String(detail || "").split(" \u00B7 ")[0]
        return clean.length > 0 ? root.sectionTitle(clean) : "Result"
    }

    function searchPlaceholder() {
        if (backend.emojiMode)
            return "Search emoji and symbols\u2026"
        if (backend.clipboardMode)
            return "Type to filter entries\u2026"
        if (backend.fileMode)
            return "Search files and folders\u2026"
        if (backend.bookmarkMode)
            return "Search bookmarks\u2026"
        if (backend.googleMode)
            return "Search Google\u2026"
        return "Search for apps and commands\u2026"
    }

    function emptyDetailText() {
        if (backend.googleMode)
            return "Suggestions load as you type; Enter opens Google"
        if (backend.bookmarkMode)
            return "Open Settings (Ctrl+,) to choose browsers or rescan"
        if (backend.fileMode)
            return "Open Settings (Ctrl+,) to configure indexed folders"
        if (backend.clipboardMode && backend.clipboardLoading)
            return "Reading Omarchy's local clipboard history"
        if (backend.clipboardMode)
            return "Clipboard history reads Omarchy's local history on demand"
        if (backend.windowsAvailable)
            return "Try a shorter keyword or press Esc to clear"
        return "Installed applications and system controls remain available"
    }

    function focusSearch() {
        if (backend.settingsOpen || backend.onboardingOpen)
            return
        searchInput.forceActiveFocus()
        searchInput.cursorPosition = searchInput.text.length
    }

    function focusOptionsSearch() {
        if (!optionsOpen)
            return
        optionsInput.forceActiveFocus()
        optionsInput.cursorPosition = optionsInput.text.length
    }

    function focusActionSearch() {
        if (!backend.actionsOpen)
            return
        actionInput.forceActiveFocus()
        actionInput.cursorPosition = actionInput.text.length
    }

    function focusEmojiMenu() {
        if (!emojiMenuOpen)
            return
        emojiMenuInput.forceActiveFocus()
        emojiMenuInput.cursorPosition = emojiMenuInput.text.length
    }

    function focusSettings() {
        if (!backend.settingsOpen || backend.onboardingOpen)
            return
        const view = settingsLoader.item as Item
        if (view)
            view.forceActiveFocus()
        else
            Qt.callLater(root.focusSettings)
    }

    function focusOnboarding() {
        if (!backend.onboardingOpen)
            return
        const view = onboardingLoader.item as Item
        if (view)
            view.forceActiveFocus()
        else
            Qt.callLater(root.focusOnboarding)
    }

    function closeMenus() {
        if (backend.actionsOpen)
            backend.closeActions()
        optionsOpen = false
        emojiMenuOpen = false
    }

    function dismissMenus() {
        closeMenus()
        Qt.callLater(root.focusSearch)
    }

    function leaveSubScreen() {
        backend.clearActiveQuery()
        Qt.callLater(root.focusSearch)
    }

    function optionRowSelectable(index) {
        const rows = root.optionsRows
        return index >= 0 && index < rows.length && rows[index].selectable === true
    }

    function ensureOptionSelection() {
        const rows = root.optionsRows
        if (rows.length === 0) {
            root.optionsSelected = 0
            return
        }
        if (root.optionRowSelectable(root.optionsSelected))
            return
        for (let i = 0; i < rows.length; ++i) {
            if (rows[i].selectable === true) {
                root.optionsSelected = i
                return
            }
        }
        root.optionsSelected = 0
    }

    function moveOptionSelection(delta) {
        const rows = root.optionsRows
        const n = rows.length
        if (n === 0)
            return
        let idx = root.optionsSelected
        if (idx < 0 || idx >= n)
            idx = delta > 0 ? -1 : 0
        for (let step = 0; step < n; ++step) {
            idx = ((idx + delta) % n + n) % n
            if (rows[idx].selectable === true) {
                root.optionsSelected = idx
                return
            }
        }
    }

    function activateOptionRow(index) {
        const rows = root.optionsRows
        if (index < 0 || index >= rows.length)
            return
        const row = rows[index]
        if (!row || row.selectable !== true)
            return
        if (row.type === "menu")
            root.runAppMenuItem(row.id)
    }

    function toggleOptions() {
        if (optionsOpen) {
            optionsOpen = false
            optionsQuery = ""
            Qt.callLater(root.focusSearch)
            return
        }
        closeMenus()
        optionsQuery = ""
        optionsSelected = 0
        optionsOpen = true
        Qt.callLater(function() {
            root.ensureOptionSelection()
            root.focusOptionsSearch()
        })
    }

    function toggleEmojiMenu() {
        if (!root.emojiGridMode)
            return
        if (emojiMenuOpen) {
            emojiMenuOpen = false
            Qt.callLater(root.focusSearch)
            return
        }
        emojiMenuQuery = ""
        emojiMenuSelected = 0
        emojiMenuOpen = true
        Qt.callLater(root.focusEmojiMenu)
    }

    function runAppMenuItem(id) {
        optionsOpen = false
        optionsQuery = ""
        if (id === "settings") {
            backend.openSettings()
        } else if (id === "refresh") {
            backend.rescanFiles()
            backend.rescanBookmarks()
            hudMessage = "Refreshing index\u2026"
            hudTimer.restart()
            Qt.callLater(root.focusSearch)
        } else if (id === "reset") {
            backend.resetUsageHistory()
            Qt.callLater(root.focusSearch)
        } else if (id === "mode:file") {
            backend.enterFileMode()
            Qt.callLater(root.focusSearch)
        } else if (id === "mode:emoji") {
            backend.enterEmojiMode()
            Qt.callLater(root.focusSearch)
        } else if (id === "mode:clipboard") {
            backend.enterClipboardMode()
            Qt.callLater(root.focusSearch)
        } else if (id === "mode:bookmarks") {
            backend.enterBookmarkMode()
            Qt.callLater(root.focusSearch)
        } else if (id === "mode:google") {
            backend.enterGoogleMode()
            Qt.callLater(root.focusSearch)
        }
    }

    function emojiHeaderRowIndex(sectionId) {
        const secs = backend.emojiSections
        for (let i = 0; i < secs.length; ++i) {
            if (secs[i].id === sectionId)
                return i
        }
        return -1
    }

    function emojiSectionY(sectionId) {
        const idx = root.emojiHeaderRowIndex(sectionId)
        if (idx < 0 || idx >= emojiSectionsRepeater.count)
            return -1
        const item = emojiSectionsRepeater.itemAt(idx)
        return item ? item.y : -1
    }

    function emojiSelectionItem() {
        return emojiGrid.selectedCellItem
    }

    function jumpEmojiGridToCategory(sectionId) {
        if (!root.emojiGridMode)
            return
        root.emojiJumping = true
        emojiGrid.clearHover()
        Qt.callLater(function() {
            if (!root.emojiGridMode) {
                root.emojiJumping = false
                return
            }
            const y = root.emojiSectionY(sectionId)
            if (y >= 0) {
                const maxY = Math.max(0, emojiGrid.contentHeight - emojiGrid.height)
                emojiGrid.contentY = Math.min(maxY, Math.max(0, y))
            }
            emojiGrid.clearHover()
            Qt.callLater(function() {
                emojiGrid.clearHover()
                root.emojiJumping = false
            })
        })
    }

    function syncEmojiSelectionVisible() {
        if (!root.emojiGridMode || root.emojiJumping)
            return
        Qt.callLater(function() {
            if (!root.emojiGridMode || root.emojiJumping)
                return
            const cell = emojiGrid.selectedCellItem
            if (!cell)
                return
            const top = cell.mapToItem(emojiSectionsColumn, 0, 0).y
            const bottom = top + cell.height
            const viewTop = emojiGrid.contentY
            const viewBottom = viewTop + emojiGrid.height
            if (backend.selectedIndex < backend.emojiGridColumns) {
                emojiGrid.contentY = 0
            } else if (top < viewTop) {
                emojiGrid.contentY = Math.max(0, top)
            } else if (bottom > viewBottom) {
                const maxY = Math.max(0, emojiGrid.contentHeight - emojiGrid.height)
                emojiGrid.contentY = Math.min(maxY, bottom - emojiGrid.height)
            }
        })
    }

    function syncEmojiCategoryFromScroll() {
        if (!root.emojiGridMode || root.emojiJumping || root.emojiMenuOpen)
            return
        const n = emojiSectionsRepeater.count
        if (n === 0)
            return
        const probeY = Math.max(0, emojiGrid.contentY) + 12
        let foundId = ""
        for (let i = 0; i < n; ++i) {
            const item = emojiSectionsRepeater.itemAt(i)
            if (!item)
                continue
            if (item.y <= probeY)
                foundId = item.sectionId
            else
                break
        }
        if (foundId.length === 0) {
            const first = emojiSectionsRepeater.itemAt(0)
            if (first)
                foundId = first.sectionId
        }
        if (foundId.length > 0 && foundId !== backend.emojiCategory)
            backend.emojiCategory = foundId
    }

    function moveEmojiMenuSelection(delta) {
        const n = root.filteredEmojiMenuItems.length
        if (n > 0)
            root.emojiMenuSelected = ((root.emojiMenuSelected + delta) % n + n) % n
    }

    function selectEmojiMenuIndex(index) {
        const items = filteredEmojiMenuItems
        if (index < 0 || index >= items.length)
            return
        backend.selectEmojiCategory(items[index].id)
        emojiMenuOpen = false
        emojiMenuQuery = ""
        Qt.callLater(root.focusSearch)
    }

    function handleEscape() {
        if (backend.settingsOpen) {
            const settingsItem = root.settingsViewRef
            if (settingsItem && typeof settingsItem.handleEscape === "function"
                && settingsItem.handleEscape())
                return
            backend.pressEscape()
            return
        }
        if (optionsOpen) {
            if (optionsQuery.length > 0) {
                optionsQuery = ""
                optionsSelected = 0
                Qt.callLater(function() {
                    root.ensureOptionSelection()
                    root.focusOptionsSearch()
                })
            } else {
                optionsOpen = false
                Qt.callLater(root.focusSearch)
            }
            return
        }
        if (emojiMenuOpen) {
            if (emojiMenuQuery.length > 0) {
                emojiMenuQuery = ""
            } else {
                emojiMenuOpen = false
                Qt.callLater(root.focusSearch)
            }
            return
        }
        if (backend.actionsOpen) {
            if (backend.actionQuery.length > 0) {
                backend.actionQuery = ""
            } else {
                backend.closeActions()
                Qt.callLater(root.focusSearch)
            }
            return
        }
        if (backend.query.length > 0) {
            const prefix = root.modePrefix()
            if (prefix.length > 0 && backend.query.length > prefix.length) {
                backend.query = prefix
            } else {
                backend.clearActiveQuery()
            }
            Qt.callLater(root.focusSearch)
            return
        }
        backend.pressEscape()
    }

    // ── Shared components ─────────────────────────────────────────────────

    component KeyCap: Rectangle {
        id: keyCap
        property string label: ""
        property bool filled: false
        readonly property bool narrowGlyph: label === "," || label === "."

        implicitWidth: Math.max(narrowGlyph ? 15 : 18, capText.implicitWidth + 8)
        implicitHeight: 18
        radius: 6
        color: filled ? theme.uiControlSurface : "transparent"
        border.width: filled ? 0 : 1
        border.color: theme.uiControlBorder

        Text {
            id: capText
            anchors.centerIn: parent
            anchors.verticalCenterOffset: keyCap.label === "\u21B5" ? 1
                                       : (keyCap.narrowGlyph ? -2 : 0)
            text: keyCap.label
            textFormat: Text.PlainText
            color: keyCap.filled ? theme.uiTextPrimary : theme.uiTextSecondary
            font.family: theme.uiFontFamily
            font.pixelSize: keyCap.filled ? 11 : 10
            font.weight: keyCap.filled ? Font.Medium : Font.Normal
        }
    }

    component ShortcutCaps: Row {
        id: shortcutRow
        property string shortcut: ""
        property bool filled: false

        spacing: 2
        Repeater {
            model: root.shortcutKeys(shortcutRow.shortcut)
            delegate: KeyCap {
                required property string modelData
                label: modelData
                filled: shortcutRow.filled
            }
        }
    }

    component SmoothPanel: Shape {
        id: smoothRoot
        property real radius: 26
        property color fillColor: "transparent"
        property color strokeColor: "transparent"
        property real strokeWidth: 0

        ShapePath {
            fillColor: smoothRoot.fillColor
            strokeColor: smoothRoot.strokeColor
            strokeWidth: smoothRoot.strokeWidth
            PathSvg {
                path: Icons.smoothRectPath(smoothRoot.width, smoothRoot.height,
                                            smoothRoot.radius,
                                            smoothRoot.strokeWidth > 0 ? smoothRoot.strokeWidth / 2 : 0)
            }
        }
    }

    component MenuSurface: Rectangle {
        radius: 16
        color: theme.uiPopoverBackground
        border.color: theme.uiPopoverBorder
        border.width: 1
    }

    // ── Shortcuts & focus wiring ──────────────────────────────────────────

    Shortcut {
        sequence: "Ctrl+K"
        enabled: !backend.settingsOpen && !backend.onboardingOpen
        onActivated: {
            backend.markKeyEventStart()
            if (backend.actionsOpen) {
                backend.closeActions()
                root.focusSearch()
            } else {
                root.optionsOpen = false
                root.emojiMenuOpen = false
                backend.openActions()
                Qt.callLater(root.focusActionSearch)
            }
        }
    }

    Shortcut {
        sequence: "Ctrl+,"
        enabled: !backend.onboardingOpen
        onActivated: backend.toggleSettings()
    }

    Shortcut {
        sequence: "Escape"
        enabled: !backend.onboardingOpen
        onActivated: root.handleEscape()
    }

    Shortcut {
        sequence: "Ctrl+U"
        enabled: !backend.settingsOpen && !backend.onboardingOpen
        onActivated: {
            backend.markKeyEventStart()
            if (root.optionsOpen) {
                root.optionsQuery = ""
                root.optionsSelected = 0
                Qt.callLater(function() {
                    root.ensureOptionSelection()
                    root.focusOptionsSearch()
                })
            } else {
                backend.clearActiveQuery()
                if (backend.actionsOpen)
                    Qt.callLater(root.focusActionSearch)
                else
                    root.focusSearch()
            }
        }
    }

    Shortcut {
        sequence: "Ctrl+Shift+P"
        enabled: !backend.settingsOpen && !backend.onboardingOpen && !root.optionsOpen
                 && !root.emojiMenuOpen && !backend.actionsOpen
        onActivated: {
            backend.markKeyEventStart()
            backend.toggleFilePreview()
        }
    }

    Timer {
        id: hudTimer
        interval: 2400
        onTriggered: root.hudMessage = ""
    }

    Timer {
        id: scrollThumbTimer
        interval: 800
        onTriggered: root.scrollThumbActive = false
    }

    Timer {
        id: emojiScrollThumbTimer
        interval: 800
        onTriggered: root.emojiScrollActive = false
    }

    Timer {
        id: scrollReadyTimer
        interval: 120
        running: true
        onTriggered: {
            root.lastScrollY = resultList.contentY
            root.scrollReady = true
            root.scrollThumbActive = false
        }
    }

    Connections {
        target: backend
        function onSettingsOpenChanged() {
            if (backend.settingsOpen) {
                root.closeMenus()
                if (!backend.onboardingOpen)
                    Qt.callLater(root.focusSettings)
            } else if (!backend.onboardingOpen) {
                Qt.callLater(root.focusSearch)
            }
        }
        function onOnboardingOpenChanged() {
            if (backend.onboardingOpen) {
                root.closeMenus()
                root.optionsOpen = false
                root.emojiMenuOpen = false
                Qt.callLater(root.focusOnboarding)
            } else if (backend.settingsOpen) {
                Qt.callLater(root.focusSettings)
            } else {
                Qt.callLater(root.focusSearch)
            }
        }
        function onActionsOpenChanged() {
            if (backend.actionsOpen) {
                root.optionsOpen = false
                root.emojiMenuOpen = false
                Qt.callLater(root.focusActionSearch)
            } else if (!backend.settingsOpen) {
                Qt.callLater(root.focusSearch)
            }
        }
        function onQueryChanged() {
            if (!root.emojiGridMode)
                root.emojiMenuOpen = false
        }
        function onStatusChanged() {
            if (backend.statusBanner.length === 0 && backend.lastStatus.length > 0) {
                root.hudMessage = backend.lastStatus
                hudTimer.restart()
            } else if (backend.statusBanner.length === 0 && backend.lastStatus.length === 0) {
                root.hudMessage = ""
            }
        }
        function onPanelVisibleChanged() {
            if (backend.panelVisible)
                return
            // Hiding the palette should not preserve transient in-window menus
            // or HUD/scroll state for the next open.
            root.optionsOpen = false
            root.emojiMenuOpen = false
            root.optionsQuery = ""
            root.emojiMenuQuery = ""
            root.optionsSelected = 0
            root.emojiMenuSelected = 0
            root.hudMessage = ""
            root.scrollThumbActive = false
            root.emojiScrollActive = false
        }
    }

    onOptionsRowsChanged: {
        if (!root.optionsOpen)
            return
        if (!root.optionRowSelectable(root.optionsSelected))
            root.ensureOptionSelection()
    }

    // ── Root surface ──────────────────────────────────────────────────────

    SmoothPanel {
        id: card
        anchors.fill: parent
        visible: !backend.onboardingOpen && !backend.settingsOpen
        radius: root.panelRadius
        fillColor: backend.actionsOpen ? root.actionPanelFill : theme.uiPanelFill
        strokeColor: theme.uiPanelStroke
        strokeWidth: 1
    }

    // ── Results layer ─────────────────────────────────────────────────────

    // Clips the results layer strictly below the Actions drop sheet while open
    // so frosted glass reveals pure compositor blur with zero text bleed.
    Item {
        id: resultsClip
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.topMargin: backend.actionsOpen && !backend.settingsOpen && !backend.onboardingOpen
                           ? Math.min(root.height, root.headerExtent + root.actionMenuHeight)
                           : 0
        anchors.bottom: parent.bottom
        clip: true
        visible: !backend.settingsOpen && !backend.onboardingOpen
        z: 0

        Item {
            id: resultsLayer
            x: 0
            y: -resultsClip.anchors.topMargin
            width: parent.width
            height: root.height

        // Main list (launcher, files, bookmarks, clipboard, Google).
        ListView {
            id: resultList
            objectName: "resultList"
            Accessible.name: "Results"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.rightMargin: root.previewPaneVisible ? root.previewPaneWidth : 0
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: root.headerExtent
            anchors.bottomMargin: root.footerReservedHeight + 4
            layer.enabled: visible && (!atYBeginning || !atYEnd)
            layer.sourceRect: resultListFade.sourceRect
            layer.effect: resultListFade.effect
            ResultFade { id: resultListFade; view: resultList }
            clip: true
            interactive: !root.anyMenuOpen
            model: !root.emojiGridMode ? backend.results : []
            currentIndex: backend.selectedIndex
            boundsBehavior: Flickable.StopAtBounds
            highlightMoveDuration: 0
            highlightResizeDuration: 0
            visible: !root.emojiGridMode && backend.resultCount > 0
            spacing: 0

            WheelScroll { flickable: resultList }

            // Track physical pointer movement in viewport coordinates. Scrolling
            // underneath a stationary pointer must not paint a new hover.
            property bool showRowHover: false
            property point lastPointerPosition: Qt.point(-1, -1)

            HoverHandler {
                parent: resultList
                blocking: false
                enabled: !root.anyMenuOpen
                onPointChanged: {
                    if (hovered && (point.scenePosition.x !== resultList.lastPointerPosition.x
                                    || point.scenePosition.y !== resultList.lastPointerPosition.y)) {
                        resultList.lastPointerPosition = point.scenePosition
                        resultList.showRowHover = true
                    }
                }
                onHoveredChanged: {
                    if (!hovered)
                        resultList.showRowHover = false
                }
            }

            onContentYChanged: {
                showRowHover = false
                if (root.scrollReady && Math.abs(resultList.contentY - root.lastScrollY) > 0.25) {
                    root.lastScrollY = resultList.contentY
                    root.scrollThumbActive = true
                    scrollThumbTimer.restart()
                }
            }
            onMovementStarted: {
                if (root.scrollReady) {
                    root.scrollThumbActive = true
                    scrollThumbTimer.restart()
                }
            }
            onCurrentIndexChanged: {
                showRowHover = false
                if (!visible || currentIndex < 0 || currentIndex >= count)
                    return
                if (currentIndex === 0)
                    positionViewAtBeginning()
                else if (currentIndex === count - 1)
                    positionViewAtEnd()
                else
                    positionViewAtIndex(currentIndex, ListView.Contain)
            }

            header: Item {
                width: resultList.width
                height: root.listTopInset
            }
            footer: Item {
                width: resultList.width
                height: 8
            }

            delegate: Item {
                id: rowWrap
                required property int index
                required property var modelData
                readonly property bool isSelected: index === backend.selectedIndex
                readonly property bool isCalc: modelData.kind === "CALC"
                readonly property bool hasGroup: backend.showSectionHeaders
                                                 && (modelData.showGroup === true
                                                     || (isCalc && index === 0)
                                                     || (index === 0 && backend.query.trim().length > 0
                                                         && !backend.bookmarkMode && !backend.fileMode
                                                         && !backend.clipboardMode && !root.emojiGridMode
                                                         && !backend.googleMode))
                readonly property bool isFirstGroup: hasGroup && index === 0
                readonly property int headerBlockHeight: hasGroup
                                                         ? ((isFirstGroup ? 4 : root.sectionSpacing - root.rowGap)
                                                            + root.sectionLineHeight + root.sectionHeaderBottom)
                                                         : 0
                readonly property int rowContentHeight: isCalc ? root.calcCardHeight : root.rowHeight
                width: resultList.width
                height: headerBlockHeight + rowContentHeight + root.rowGap

                // Section header (shared grammar across all lists).
                Item {
                    visible: rowWrap.hasGroup
                    x: 16
                    y: rowWrap.isFirstGroup ? 4 : root.sectionSpacing - root.rowGap
                    width: rowWrap.width - 32
                    height: root.sectionLineHeight

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6

                        Text {
                            height: root.sectionLineHeight
                            verticalAlignment: Text.AlignVCenter
                            text: root.rowSectionTitle(rowWrap.modelData, rowWrap.isCalc)
                            textFormat: Text.PlainText
                            color: theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                        Text {
                            visible: root.rowSectionCount(rowWrap.modelData, rowWrap.isCalc).length > 0
                            height: root.sectionLineHeight
                            verticalAlignment: Text.AlignVCenter
                            text: root.rowSectionCount(rowWrap.modelData, rowWrap.isCalc)
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 11
                            font.weight: Font.Medium
                        }
                    }
                }

                // Calculator lead card.
                Rectangle {
                    objectName: "resultCalcCard"
                    visible: rowWrap.isCalc
                    x: root.rowLeftInset
                    y: rowWrap.headerBlockHeight
                    width: rowWrap.width - root.rowLeftInset - root.rowRightInset
                    height: root.calcCardHeight
                    radius: root.rowRadius
                    color: theme.uiCardFill

                    Accessible.role: Accessible.ListItem
                    Accessible.name: rowWrap.modelData.primaryTitle
                    Accessible.description: rowWrap.modelData.detail
                    Accessible.selectable: true
                    Accessible.selected: rowWrap.isSelected
                    Accessible.onPressAction: backend.activateIndex(rowWrap.index)

                    Rectangle {
                        anchors.fill: parent
                        radius: root.rowRadius
                        color: rowWrap.isSelected ? theme.uiRowSelected
                                                   : (resultList.showRowHover && calcHover.hovered ? theme.uiRowHover : "transparent")
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        anchors.topMargin: 28
                        anchors.bottomMargin: 28
                        spacing: 0

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.leftMargin: 8
                            Layout.rightMargin: 8
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: root.calcExpressionText()
                                textFormat: Text.PlainText
                                color: theme.uiTextPrimary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 22
                                font.weight: Font.Medium
                                font.letterSpacing: -0.25
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                implicitWidth: exprBadge.implicitWidth + 12
                                implicitHeight: 17
                                radius: 6
                                color: theme.uiControlSurface

                                Text {
                                    id: exprBadge
                                    anchors.centerIn: parent
                                    text: root.calcSourceBadge()
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Normal
                                }
                            }
                        }

                        IconView {
                            name: "arrow-right"
                            color: theme.uiTextTertiary
                            size: 15
                            strokeWidth: 1.7
                            Layout.alignment: Qt.AlignVCenter
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            Layout.leftMargin: 8
                            Layout.rightMargin: 8
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                text: rowWrap.modelData.title
                                textFormat: Text.PlainText
                                color: theme.uiTextPrimary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 22
                                font.weight: Font.DemiBold
                                font.letterSpacing: -0.25
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                            }

                            Rectangle {
                                Layout.alignment: Qt.AlignHCenter
                                implicitWidth: resultBadge.implicitWidth + 12
                                implicitHeight: 17
                                radius: 6
                                color: theme.uiControlSurface

                                Text {
                                    id: resultBadge
                                    anchors.centerIn: parent
                                    text: root.calcTargetBadge(rowWrap.modelData.detail)
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 10
                                    font.weight: Font.Normal
                                }
                            }
                        }
                    }

                    HoverHandler {
                        id: calcHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        onTapped: backend.activateIndex(rowWrap.index)
                    }
                }

                // Standard result row.
                Rectangle {
                    id: rowSurface
                    objectName: "resultRowSurface"
                    visible: !rowWrap.isCalc
                    x: root.rowLeftInset
                    y: rowWrap.headerBlockHeight
                    width: rowWrap.width - root.rowLeftInset - root.rowRightInset
                    height: root.rowHeight
                    radius: root.rowRadius
                    color: rowWrap.isSelected
                           ? theme.uiRowSelected
                           : (resultList.showRowHover && rowHover.hovered ? theme.uiRowHover : "transparent")

                    Accessible.role: Accessible.ListItem
                    Accessible.name: rowWrap.modelData.primaryTitle
                    Accessible.description: root.rowAccessibleDetail(rowWrap.modelData)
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

                    DragHandler {
                        target: null
                        enabled: rowWrap.modelData.kind === "FILE"
                                 && rowWrap.modelData.id.startsWith("file:")
                                 && !root.anyMenuOpen
                        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                        acceptedButtons: Qt.LeftButton
                        property string pressedId
                        property double generation
                        onGrabChanged: function(transition, point) {
                            if (transition === PointerDevice.GrabPassive) {
                                pressedId = rowWrap.modelData.id
                                generation = backend.queryGeneration
                            }
                        }
                        onActiveChanged: {
                            if (active)
                                backend.requestFileDrag(rowWrap.index, pressedId, generation)
                            else
                                backend.cancelPendingFileDrag()
                        }
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 8
                        spacing: 12

                        Item {
                            visible: backend.showIcons
                            Layout.rightMargin: 2
                            Layout.preferredWidth: root.rowIconSize
                            Layout.preferredHeight: root.rowIconSize
                            Layout.alignment: Qt.AlignVCenter

                            IconTile {
                                anchors.fill: parent
                                visible: !(rowIconImg.visible)
                                dimensional: true
                                glyph: rowWrap.modelData.icon
                                iconName: rowWrap.modelData.iconName || ""
                                diameter: root.rowIconSize
                            }

                            Image {
                                id: rowIconImg
                                anchors.fill: parent
                                visible: rowWrap.modelData.iconUrl.length > 0 && status === Image.Ready
                                source: rowWrap.modelData.iconUrl
                                sourceSize: Qt.size(52, 52)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                cache: true
                            }
                        }

                        Text {
                            objectName: "resultTitle"
                            Layout.maximumWidth: rowSurface.width * 0.52
                            text: rowWrap.modelData.primaryTitle
                            textFormat: Text.PlainText
                            color: theme.uiTextPrimary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.Normal
                            elide: Text.ElideRight
                        }

                        Text {
                            id: rowSecondaryLine
                            objectName: "resultDetail"
                            readonly property string subText: root.rowSecondaryText(rowWrap.modelData)
                            visible: subText.length > 0
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: subText
                            textFormat: Text.PlainText
                            color: theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }

                        Item {
                            visible: rowSecondaryLine.subText.length === 0
                            Layout.fillWidth: true
                        }

                        Text {
                            objectName: "resultKindLabel"
                            visible: text.length > 0
                            Layout.alignment: Qt.AlignVCenter
                            text: root.kindLabelFor(rowWrap.modelData)
                            textFormat: Text.PlainText
                            color: theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                            elide: Text.ElideRight
                        }
                    }
                }
            }
        }

        // Thin overlay scrollbar, visible only while the list overflows.
        // It sits in a right gutter with a clear gap from the row pills and
        // stays clamped inside the list viewport above the footer strip.
        ScrollThumb {
            id: resultScrollThumb
            objectName: "resultScrollThumb"
            flickable: resultList
            topOffset: resultList.y
            trackInset: 6
            anchors.right: resultList.right
            anchors.rightMargin: root.scrollbarRightMargin
            width: root.scrollbarWidth
            color: theme.uiTextPrimary
            interactive: !root.anyMenuOpen
            visible: !root.emojiGridMode && hasOverflow
            opacity: (root.scrollThumbActive || resultScrollThumb.dragging) ? 0.42 : 0.0
        }

        // Grouped emoji grid: clean inline category headers above 8-column sections.
        // Using a Flickable + Column keeps contentHeight/originY exact so section jumps,
        // scrollbar clamping, atYEnd and edge fades are deterministic across all categories.
        Flickable {
            id: emojiGrid
            objectName: "emojiGrid"
            Accessible.name: "Emoji grid"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: root.headerExtent + 4
            anchors.bottomMargin: root.footerReservedHeight + 8
            anchors.leftMargin: root.emojiGridInset
            anchors.rightMargin: 8
            contentWidth: width
            contentHeight: emojiSectionsColumn.implicitHeight
            layer.enabled: visible && (!atYBeginning || !atYEnd)
            layer.sourceRect: emojiGridFade.sourceRect
            layer.effect: emojiGridFade.effect
            ResultFade { id: emojiGridFade; view: emojiGrid }
            clip: true
            interactive: !root.anyMenuOpen
            visible: root.emojiGridMode && backend.resultCount > 0
            boundsBehavior: Flickable.StopAtBounds
            readonly property real cellWidth: width / backend.emojiGridColumns
            property Item selectedCellItem: null

            WheelScroll { flickable: emojiGrid }

            onContentYChanged: {
                emojiTooltipTimer.stop()
                emojiGrid.tooltipVisible = false
                if (root.scrollReady) {
                    root.emojiScrollActive = true
                    emojiScrollThumbTimer.restart()
                    root.syncEmojiCategoryFromScroll()
                }
            }
            onMovementStarted: {
                emojiGrid.clearHover()
                if (root.scrollReady) {
                    root.emojiScrollActive = true
                    emojiScrollThumbTimer.restart()
                }
            }

            property int hoveredIndex: -1
            property string hoveredGlyph: ""
            property string hoveredLabel: ""
            property Item hoveredCellItem: null
            property bool tooltipVisible: false
            property real tooltipCenterX: 0
            property real tooltipTileTop: 0
            property real tooltipTileBottom: 0

            Timer {
                id: emojiTooltipTimer
                objectName: "emojiTooltipTimer"
                interval: 500
                repeat: false
                onTriggered: {
                    if (!root.emojiGridMode || root.anyMenuOpen || root.emojiJumping
                            || backend.settingsOpen || backend.onboardingOpen
                            || !emojiGrid.hoveredCellItem || emojiGrid.hoveredLabel.length === 0) {
                        return
                    }
                    const tileW = emojiGrid.hoveredCellItem.width - root.emojiSpacing
                    const tileH = emojiGrid.hoveredCellItem.height - root.emojiSpacing
                    const topLeft = emojiGrid.hoveredCellItem.mapToItem(emojiTooltipLayer, 0, 0)
                    emojiGrid.tooltipCenterX = topLeft.x + tileW / 2
                    emojiGrid.tooltipTileTop = topLeft.y
                    emojiGrid.tooltipTileBottom = topLeft.y + tileH
                    emojiGrid.tooltipVisible = true
                }
            }

            function clearHover() {
                emojiTooltipTimer.stop()
                tooltipVisible = false
                hoveredCellItem = null
                hoveredIndex = -1
                hoveredGlyph = ""
                hoveredLabel = ""
            }

            Connections {
                target: root
                function onAnyMenuOpenChanged() {
                    if (root.anyMenuOpen)
                        emojiGrid.clearHover()
                }
                function onEmojiGridModeChanged() {
                    if (!root.emojiGridMode)
                        emojiGrid.clearHover()
                }
            }

            Connections {
                target: backend
                function onResultsChanged() {
                    emojiGrid.clearHover()
                }
                function onSelectionChanged() {
                    emojiTooltipTimer.stop()
                    emojiGrid.tooltipVisible = false
                    root.syncEmojiSelectionVisible()
                }
                function onEmojiCategoryJumpRequested(category) {
                    emojiGrid.clearHover()
                    root.jumpEmojiGridToCategory(category)
                }
            }

            Column {
                id: emojiSectionsColumn
                width: emojiGrid.width
                spacing: 0

                Repeater {
                    id: emojiSectionsRepeater
                    model: root.emojiGridMode ? root.emojiSectionGroups : []

                    delegate: Column {
                        id: emojiSectionBlock
                        required property var modelData
                        readonly property string sectionId: modelData.id
                        width: emojiSectionsColumn.width
                        spacing: 0

                        // Clean inline category header (Variant A).
                        Item {
                            width: parent.width
                            height: emojiSectionBlock.modelData.isFirst ? 20 : 32

                            Row {
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.bottomMargin: 6
                                spacing: 6

                                Text {
                                    objectName: "emojiSectionTitle"
                                    height: root.sectionLineHeight
                                    verticalAlignment: Text.AlignVCenter
                                    text: emojiSectionBlock.modelData.title
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }
                                Text {
                                    height: root.sectionLineHeight
                                    verticalAlignment: Text.AlignVCenter
                                    text: String(emojiSectionBlock.modelData.count)
                                    textFormat: Text.PlainText
                                    color: theme.uiTextTertiary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.Medium
                                }
                            }
                        }

                        // 8-column grid of square emoji tiles.
                        Grid {
                            width: parent.width
                            columns: backend.emojiGridColumns
                            spacing: 0

                            Repeater {
                                model: emojiSectionBlock.modelData.items

                                delegate: Item {
                                    id: emojiCell
                                    required property var modelData
                                    readonly property int resultIndex: modelData.index
                                    readonly property bool isSelected: resultIndex === backend.selectedIndex
                                    width: emojiGrid.cellWidth
                                    height: emojiGrid.cellWidth

                                    onIsSelectedChanged: {
                                        if (isSelected)
                                            emojiGrid.selectedCellItem = emojiCell
                                        else if (emojiGrid.selectedCellItem === emojiCell)
                                            emojiGrid.selectedCellItem = null
                                    }
                                    Component.onCompleted: {
                                        if (isSelected)
                                            emojiGrid.selectedCellItem = emojiCell
                                    }
                                    Component.onDestruction: {
                                        if (emojiGrid.selectedCellItem === emojiCell)
                                            emojiGrid.selectedCellItem = null
                                    }

                                    Accessible.role: Accessible.ListItem
                                    Accessible.name: emojiCell.modelData.primaryTitle
                                    Accessible.selectable: true
                                    Accessible.selected: emojiCell.isSelected
                                    Accessible.onPressAction: backend.activateIndex(emojiCell.resultIndex)

                                    Rectangle {
                                        x: 0
                                        y: 0
                                        width: parent.width - root.emojiSpacing
                                        height: parent.height - root.emojiSpacing
                                        radius: root.emojiCellRadius
                                        color: emojiCell.isSelected
                                               ? theme.uiRowSelected
                                               : (emHover.hovered ? theme.uiRowHover : theme.uiEmojiCell)
                                        border.width: emojiCell.isSelected || emHover.hovered ? 2 : 0
                                        border.color: emojiCell.isSelected
                                                      ? theme.uiEmojiSelectionBorder
                                                      : theme.uiEmojiHoverBorder

                                        Rectangle {
                                            visible: emojiCell.isSelected || emHover.hovered
                                            anchors.fill: parent
                                            anchors.margins: 2
                                            radius: Math.max(0, root.emojiCellRadius - 2)
                                            color: "transparent"
                                            border.width: 1
                                            border.color: theme.uiEmojiInnerBorder
                                        }
                                    }

                                    HoverHandler {
                                        id: emHover
                                        cursorShape: Qt.PointingHandCursor
                                        onHoveredChanged: {
                                            if (hovered && !root.emojiJumping && !root.anyMenuOpen) {
                                                emojiGrid.hoveredIndex = emojiCell.resultIndex
                                                emojiGrid.hoveredGlyph = emojiCell.modelData.icon
                                                emojiGrid.hoveredLabel = emojiCell.modelData.primaryTitle
                                                emojiGrid.hoveredCellItem = emojiCell
                                                emojiGrid.tooltipVisible = false
                                                emojiTooltipTimer.restart()
                                            } else if (emojiGrid.hoveredIndex === emojiCell.resultIndex) {
                                                emojiGrid.clearHover()
                                            }
                                        }
                                    }
                                    TapHandler {
                                        onTapped: {
                                            emojiGrid.clearHover()
                                            backend.activateIndex(emojiCell.resultIndex)
                                        }
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        anchors.horizontalCenterOffset: -root.emojiSpacing / 2
                                        anchors.verticalCenterOffset: -root.emojiSpacing / 2
                                        text: emojiCell.modelData.icon
                                        textFormat: Text.PlainText
                                        font.family: "Noto Color Emoji"
                                        font.pixelSize: Math.min(52, Math.max(30, Math.round((emojiGrid.cellWidth - root.emojiSpacing) * 0.48)))
                                        horizontalAlignment: Text.AlignHCenter
                                        verticalAlignment: Text.AlignVCenter
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Thin overlay scrollbar for the emoji grid.
        ScrollThumb {
            id: emojiScrollThumb
            objectName: "emojiScrollThumb"
            flickable: emojiGrid
            topOffset: emojiGrid.y
            trackInset: 6
            anchors.right: parent.right
            anchors.rightMargin: root.scrollbarRightMargin
            width: root.scrollbarWidth
            color: theme.uiTextPrimary
            interactive: !root.anyMenuOpen
            visible: root.emojiGridMode && hasOverflow
            opacity: (root.emojiScrollActive || emojiScrollThumb.dragging) ? 0.42 : 0.0
        }

        // Calm empty state.
        Column {
            anchors.horizontalCenter: resultList.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: (root.headerExtent - root.footerReservedHeight) / 2
            width: Math.min(360, Math.max(160, resultList.width - 64))
            spacing: 8
            visible: backend.resultCount === 0 && !root.optionsOpen

            IconView {
                anchors.horizontalCenter: parent.horizontalCenter
                name: backend.windowsAvailable ? "search" : "warning"
                color: theme.uiTextTertiary
                size: 26
                strokeWidth: 1.7
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: backend.emptyMessage
                textFormat: Text.PlainText
                color: theme.uiTextSecondary
                font.family: theme.uiFontFamily
                font.pixelSize: 13
                elide: Text.ElideMiddle
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: root.emptyDetailText()
                textFormat: Text.PlainText
                color: theme.uiTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                wrapMode: Text.Wrap
            }
        }
        }
    }

    // ── Preview pane (lazy, dedicated file or clipboard search only) ──────

    Loader {
        id: previewLoader
        anchors.top: parent.top
        anchors.topMargin: root.headerExtent
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.footerReservedHeight
        anchors.right: parent.right
        width: root.previewPaneWidth
        visible: root.previewPaneVisible && !backend.onboardingOpen && !backend.actionsOpen
        active: root.previewPaneVisible
        source: "qrc:/PreviewPane.qml"
        z: 5
    }

    // Invisible-at-rest vertical drag handle for resizing the preview pane width.
    Item {
        id: previewResizeHandle
        objectName: "previewResizeHandle"
        visible: root.previewPaneVisible && !backend.onboardingOpen
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.topMargin: root.headerExtent
        anchors.bottomMargin: root.footerReservedHeight
        anchors.right: parent.right
        anchors.rightMargin: root.previewPaneWidth - width / 2
        width: 14
        z: 12

        property real dragStartWidth: 0
        property real dragStartPointerX: 0

        Accessible.name: "Resize preview pane"
        Accessible.description: "Drag left or right to resize the preview pane"

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: 15
            anchors.bottomMargin: 15
            width: 2
            radius: 1
            color: theme.uiSeparator
            visible: resizeMouse.containsMouse || resizeMouse.pressed
        }

        MouseArea {
            id: resizeMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.SizeHorCursor
            preventStealing: true

            onPressed: function(mouse) {
                previewResizeHandle.dragStartWidth = root.previewPaneWidth
                previewResizeHandle.dragStartPointerX =
                        previewResizeHandle.mapToItem(null, mouse.x, mouse.y).x
            }
            onPositionChanged: function(mouse) {
                if (!pressed)
                    return
                const pointerX = previewResizeHandle.mapToItem(null, mouse.x, mouse.y).x
                const delta = pointerX - previewResizeHandle.dragStartPointerX
                const next = Math.round(previewResizeHandle.dragStartWidth - delta)
                root.previewPaneWidth = Math.max(root.previewPaneMinWidth,
                                                 Math.min(root.previewPaneMaxWidth, next))
            }
        }
    }

    // ── Header overlay ────────────────────────────────────────────────────

    Item {
        id: header
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.headerExtent
        visible: !backend.settingsOpen && !backend.onboardingOpen && !backend.actionsOpen
        z: 20

        RowLayout {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.topMargin: root.headerPadding
            spacing: 0

            Item {
                Layout.preferredWidth: 22
                Layout.preferredHeight: root.headerHeight

                IconView {
                    anchors.centerIn: parent
                    name: root.subScreen ? "chevron-left" : "search"
                    color: root.subScreen && headerIconHover.hovered
                           ? theme.uiTextPrimary
                           : theme.uiTextSecondary
                    size: 18
                    strokeWidth: 1.6
                }

                Accessible.role: Accessible.Button
                Accessible.name: "Back to search"
                Accessible.focusable: root.subScreen
                Accessible.onPressAction: root.leaveSubScreen()

                HoverHandler {
                    id: headerIconHover
                    enabled: root.subScreen
                    cursorShape: root.subScreen ? Qt.PointingHandCursor : Qt.ArrowCursor
                }
                TapHandler {
                    enabled: root.subScreen
                    gesturePolicy: TapHandler.WithinBounds
                    onTapped: root.leaveSubScreen()
                }
            }

            Item { Layout.preferredWidth: 14; Layout.preferredHeight: 1 }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    visible: searchInput.text.length === 0
                    text: root.searchPlaceholder()
                    textFormat: Text.PlainText
                    color: theme.uiTextTertiary
                    font: searchInput.font
                    elide: Text.ElideRight
                }

                TextInput {
                    id: searchInput
                    objectName: "searchInput"
                    Accessible.name: "Search"
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width
                    color: theme.uiTextPrimary
                    selectionColor: theme.uiControlHover
                    selectedTextColor: theme.uiTextPrimary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 21
                    font.weight: Font.Normal
                    font.letterSpacing: -0.35
                    clip: true
                    focus: true
                    enabled: !root.optionsOpen && !backend.actionsOpen
                    opacity: root.optionsOpen || backend.actionsOpen ? 0.55 : 1.0
                    text: root.fieldText()

                    onTextEdited: {
                        if (root.optionsOpen || backend.actionsOpen)
                            return
                        backend.markKeyEventStart()
                        root.applyFieldText(text)
                    }

                    Keys.onUpPressed: {
                        backend.markKeyEventStart()
                        if (root.emojiGridMode)
                            backend.moveEmojiRow(-1)
                        else
                            backend.moveSelection(-1)
                    }
                    Keys.onDownPressed: function(event) {
                        if (root.emojiGridMode && (event.modifiers & Qt.AltModifier)
                                && !root.optionsOpen && !backend.actionsOpen) {
                            root.toggleEmojiMenu()
                            event.accepted = true
                            return
                        }
                        backend.markKeyEventStart()
                        if (root.emojiGridMode)
                            backend.moveEmojiRow(1)
                        else
                            backend.moveSelection(1)
                    }
                    Keys.onLeftPressed: function(event) {
                        const noSelection = searchInput.selectionStart === searchInput.selectionEnd
                        if (root.emojiGridMode && !root.optionsOpen && !backend.actionsOpen
                                && noSelection && searchInput.cursorPosition === 0) {
                            backend.markKeyEventStart()
                            backend.moveSelection(-1)
                            event.accepted = true
                        } else {
                            event.accepted = false
                        }
                    }
                    Keys.onRightPressed: function(event) {
                        const noSelection = searchInput.selectionStart === searchInput.selectionEnd
                        if (root.emojiGridMode && !root.optionsOpen && !backend.actionsOpen
                                && noSelection && searchInput.cursorPosition === searchInput.text.length) {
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
                    Keys.onReturnPressed: function(event) {
                        if (!event.isAutoRepeat)
                            backend.activate()
                    }
                    Keys.onEnterPressed: function(event) {
                        if (!event.isAutoRepeat)
                            backend.activate()
                    }
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_Backspace && !(event.modifiers & Qt.ControlModifier)
                                && searchInput.text.length === 0 && root.modePrefix().length > 0) {
                            backend.markKeyEventStart()
                            backend.clearActiveQuery()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Backspace && (event.modifiers & Qt.ControlModifier)) {
                            backend.markKeyEventStart()
                            root.deleteWordInSearch()
                            event.accepted = true
                        } else if (event.key === Qt.Key_V && (event.modifiers & Qt.ControlModifier)) {
                            backend.markKeyEventStart()
                            root.pasteIntoSearch()
                            event.accepted = true
                        } else if (event.key === Qt.Key_N && (event.modifiers & Qt.ControlModifier)) {
                            backend.markKeyEventStart()
                            backend.moveSelection(1)
                            event.accepted = true
                        } else if (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier)) {
                            backend.markKeyEventStart()
                            backend.moveSelection(-1)
                            event.accepted = true
                        }
                    }
                }
            }

            // Preview on/off control in dedicated file and clipboard search.
            Item {
                id: previewToggleBar
                objectName: "previewToggleBar"
                visible: root.filePreviewMode || root.clipboardPreviewMode
                Layout.preferredWidth: visible ? previewToggleButton.implicitWidth : 0
                Layout.preferredHeight: root.headerHeight

                Rectangle {
                    id: previewToggleButton
                    objectName: "previewToggleButton"
                    anchors.verticalCenter: parent.verticalCenter
                    height: 28
                    implicitWidth: previewToggleRow.implicitWidth + 16
                    radius: 8
                    color: previewToggleHover.hovered ? theme.uiRowHover : "transparent"

                    Accessible.role: Accessible.Button
                    Accessible.name: backend.filePreviewEnabled ? "Hide previews" : "Show previews"
                    Accessible.description: "Toggle the preview pane (Ctrl+Shift+P)"
                    Accessible.onPressAction: backend.toggleFilePreview()

                    HoverHandler {
                        id: previewToggleHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        gesturePolicy: TapHandler.WithinBounds
                        onTapped: {
                            backend.toggleFilePreview()
                            Qt.callLater(root.focusSearch)
                        }
                    }

                    Row {
                        id: previewToggleRow
                        anchors.centerIn: parent
                        spacing: 6

                        IconView {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "preview"
                            color: backend.filePreviewEnabled
                                   ? theme.uiTextPrimary
                                   : theme.uiTextSecondary
                            size: 14
                            strokeWidth: 1.8
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Preview"
                            textFormat: Text.PlainText
                            color: backend.filePreviewEnabled
                                   ? theme.uiTextPrimary
                                   : theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                    }
                }
            }

            // Emoji category dropdown (the header accessory Tinycast uses for filters).
            Item {
                id: emojiCategoryBar
                objectName: "emojiCategoryBar"
                visible: root.emojiGridMode
                Layout.preferredWidth: visible ? emojiCategoryButton.implicitWidth : 0
                Layout.preferredHeight: root.headerHeight

                Rectangle {
                    id: emojiCategoryButton
                    objectName: "emojiCategoryButton"
                    anchors.verticalCenter: parent.verticalCenter
                    height: 30
                    implicitWidth: emojiCategoryRow.implicitWidth + 20
                    radius: 9
                    color: emojiCategoryHover.hovered || root.emojiMenuOpen
                           ? theme.uiControlHover
                           : theme.uiControlSurface
                    border.width: activeFocus ? 1 : 0
                    border.color: theme.uiAccent
                    activeFocusOnTab: true

                    Accessible.role: Accessible.Button
                    Accessible.name: "Choose emoji category"
                    Accessible.focusable: true
                    Accessible.onPressAction: root.toggleEmojiMenu()

                    HoverHandler {
                        id: emojiCategoryHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        gesturePolicy: TapHandler.WithinBounds
                        onTapped: root.toggleEmojiMenu()
                    }
                    Keys.onSpacePressed: root.toggleEmojiMenu()
                    Keys.onReturnPressed: root.toggleEmojiMenu()
                    Keys.onEnterPressed: root.toggleEmojiMenu()

                    Row {
                        id: emojiCategoryRow
                        anchors.centerIn: parent
                        spacing: 7

                        Text {
                            objectName: "emojiCategoryGlyph"
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.emojiCategoryGlyph(backend.emojiCategory)
                            font.family: "Noto Color Emoji"
                            font.pixelSize: 15
                            Accessible.ignored: true
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: backend.emojiCategoryTitle
                            textFormat: Text.PlainText
                            color: theme.uiTextPrimary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            font.weight: Font.Medium
                            font.letterSpacing: -0.15
                        }
                        IconView {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "chevron-down"
                            color: theme.uiTextSecondary
                            size: 10
                            strokeWidth: 2.0
                        }
                    }
                }
            }

        }
    }

    // ── Footer strip ─────────────────────────────────────────────────────

    Item {
        id: footerStrip
        objectName: "footerStrip"
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: root.footerStripHeight
        visible: backend.showFooterStrip && !backend.settingsOpen && !backend.onboardingOpen
                 && !backend.actionsOpen
        z: 20

        // Match the panel's superellipse bottom corners instead of overlaying a
        // circular Rectangle radius, which left a dark crescent inside the rim.
        Shape {
            id: footerSurface
            objectName: "footerSurface"
            anchors.fill: parent

            ShapePath {
                fillColor: theme.uiFooterFill
                strokeColor: "transparent"
                strokeWidth: 0
                PathSvg {
                    path: Icons.smoothBottomPath(footerSurface.width, footerSurface.height,
                                                 root.panelRadius, 0)
                }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: 1
            color: theme.uiSeparator
        }

        // Emoji hover/selection label, left-aligned in the footer strip.
        Text {
            objectName: "emojiPreviewLabel"
            anchors.left: parent.left
            anchors.leftMargin: root.emojiGridInset
            anchors.right: footerSettingsButton.left
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            visible: root.emojiGridMode && text.length > 0
            text: root.emojiGridMode
                  ? (emojiGrid.hoveredIndex >= 0 && emojiGrid.hoveredLabel.length > 0
                     ? emojiGrid.hoveredLabel
                     : (backend.resultCount > 0 ? backend.selectedEntryTitle : ""))
                  : ""
            textFormat: Text.PlainText
            color: theme.uiTextSecondary
            font.family: theme.uiFontFamily
            font.pixelSize: 12
            font.weight: Font.Medium
            elide: Text.ElideRight
            maximumLineCount: 1
        }

        // Settings shortcut hint (filled keycaps + label), styled after T3's
        // footer shortcut hints and clickable as well as keyboard-accessible.
        Rectangle {
            id: footerSettingsButton
            objectName: "footerSettingsButton"
            anchors.right: optionsButton.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            height: 28
            implicitWidth: footerSettingsRow.implicitWidth + 22
            radius: 8
            color: footerSettingsHover.hovered ? theme.uiRowHover : "transparent"

            Accessible.role: Accessible.Button
            Accessible.name: "Settings"
            Accessible.description: "Ctrl+,"
            Accessible.onPressAction: backend.toggleSettings()

            HoverHandler {
                id: footerSettingsHover
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: backend.toggleSettings()
            }

            Row {
                id: footerSettingsRow
                anchors.centerIn: parent
                spacing: 8

                KeyCap {
                    anchors.verticalCenter: parent.verticalCenter
                    filled: true
                    label: "Ctrl + ,"
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Settings"
                    textFormat: Text.PlainText
                    color: footerSettingsHover.hovered
                           ? theme.uiTextPrimary
                           : theme.uiTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
            }
        }

        Rectangle {
            id: optionsButton
            objectName: "optionsButton"
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            height: 28
            implicitWidth: optionsButtonRow.implicitWidth + 22
            radius: 8
            color: optionsButtonHover.hovered || root.optionsOpen
                   ? theme.uiRowHover
                   : "transparent"
            border.width: activeFocus ? 1 : 0
            border.color: theme.uiAccent
            activeFocusOnTab: true

            Accessible.role: Accessible.Button
            Accessible.name: "Options"
            Accessible.focusable: true
            Accessible.onPressAction: root.toggleOptions()

            HoverHandler {
                id: optionsButtonHover
                cursorShape: Qt.PointingHandCursor
            }
            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: root.toggleOptions()
            }
            Keys.onSpacePressed: root.toggleOptions()
            Keys.onReturnPressed: root.toggleOptions()
            Keys.onEnterPressed: root.toggleOptions()

            Row {
                id: optionsButtonRow
                anchors.centerIn: parent
                spacing: 6

                IconView {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "sliders"
                    color: optionsButtonHover.hovered || root.optionsOpen
                           ? theme.uiTextPrimary
                           : theme.uiTextSecondary
                    size: 14
                    strokeWidth: 1.8
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Options"
                    textFormat: Text.PlainText
                    color: optionsButtonHover.hovered || root.optionsOpen
                           ? theme.uiTextPrimary
                           : theme.uiTextSecondary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }
            }
        }
    }

    // ── Click-away catcher for in-window menus ────────────────────────────

    Rectangle {
        id: clickAway
        anchors.fill: parent
        color: "transparent"
        visible: root.anyMenuOpen && !backend.settingsOpen && !backend.onboardingOpen
        z: 40

        TapHandler {
            gesturePolicy: TapHandler.WithinBounds
            onTapped: root.dismissMenus()
        }
    }

    // ── Actions drop sheet (Ctrl+K, T1 mode-swap header + slim rows) ─────

    Item {
        id: actionMenuLayer
        anchors.fill: parent
        visible: backend.actionsOpen && !backend.onboardingOpen
        z: 50

        // Tinted dim scrim below the drop sheet (no extra darkening behind the
        // frosted sheet itself); follows the panel's bottom superellipse when
        // the footer strip is hidden.
        Item {
            id: actionScrim
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: Math.min(root.height, root.headerExtent + root.actionMenuHeight)
            anchors.bottom: parent.bottom

            Shape {
                anchors.fill: parent

                ShapePath {
                    fillColor: theme.light ? Qt.rgba(0, 0, 0, 0.10) : Qt.rgba(0, 0, 0, 0.28)
                    strokeColor: "transparent"
                    strokeWidth: 0
                    PathSvg {
                        path: Icons.smoothBottomPath(
                                  actionScrim.width, actionScrim.height,
                                  root.panelRadius, 1)
                    }
                }
            }

            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: root.dismissMenus()
            }
        }

        // Mode-swap header replacing the search bar cleanly while Actions is open.
        Item {
            id: actionHeader
            objectName: "actionMenuHeader"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            height: root.headerExtent

            Shape {
                anchors.fill: parent

                ShapePath {
                    fillColor: root.actionSheetFill
                    strokeColor: "transparent"
                    strokeWidth: 0
                    PathSvg {
                        path: Icons.smoothTopPath(actionHeader.width, actionHeader.height,
                                                  root.panelRadius, 1)
                    }
                }
            }

            // Swallow clicks in the header strip so they never fall through to
            // the main search bar or close the sheet accidentally.
            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: root.focusActionSearch()
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 1
                anchors.rightMargin: 1
                anchors.bottom: parent.bottom
                height: 1
                color: theme.uiSeparator
            }

            RowLayout {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                anchors.topMargin: root.headerPadding - 4
                anchors.bottomMargin: 4
                spacing: 10

                // Back button to exit Actions back to results.
                Rectangle {
                    id: actionBackButton
                    objectName: "actionBackButton"
                    Layout.preferredWidth: 26
                    Layout.preferredHeight: 26
                    Layout.alignment: Qt.AlignVCenter
                    radius: 7
                    color: actionBackHover.hovered ? theme.uiControlHover : theme.uiControlSurface
                    border.width: 1
                    border.color: theme.uiControlBorder

                    Accessible.role: Accessible.Button
                    Accessible.name: "Back to results"
                    Accessible.onPressAction: {
                        backend.closeActions()
                        Qt.callLater(root.focusSearch)
                    }

                    IconView {
                        anchors.centerIn: parent
                        name: "chevron-left"
                        color: actionBackHover.hovered ? theme.uiTextPrimary : theme.uiTextSecondary
                        size: 14
                        strokeWidth: 2.0
                    }

                    HoverHandler {
                        id: actionBackHover
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        gesturePolicy: TapHandler.WithinBounds
                        onTapped: {
                            backend.closeActions()
                            Qt.callLater(root.focusSearch)
                        }
                    }
                }

                // Selected item context chip ([icon] Chromium).
                Rectangle {
                    id: actionContextChip
                    objectName: "actionContextChip"
                    visible: backend.selectedEntryTitle.length > 0
                    Layout.preferredWidth: Math.min(210, actionChipRow.implicitWidth + 16)
                    Layout.preferredHeight: 28
                    Layout.alignment: Qt.AlignVCenter
                    radius: 9
                    color: theme.uiControlSurface
                    border.width: 1
                    border.color: theme.uiControlBorder

                    Row {
                        id: actionChipRow
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 6
                        spacing: 6

                        Item {
                            visible: backend.showIcons
                            width: 18
                            height: 18
                            anchors.verticalCenter: parent.verticalCenter

                            IconTile {
                                anchors.fill: parent
                                visible: !actionChipImg.visible
                                dimensional: true
                                glyph: backend.selectedEntryIcon
                                iconName: backend.selectedEntryIconName || ""
                                diameter: 18
                            }

                            Image {
                                id: actionChipImg
                                anchors.fill: parent
                                visible: backend.selectedEntryIconUrl.length > 0
                                         && status === Image.Ready
                                source: backend.selectedEntryIconUrl
                                sourceSize: Qt.size(36, 36)
                                fillMode: Image.PreserveAspectFit
                                smooth: true
                                cache: true
                            }
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, 168)
                            text: backend.selectedEntryTitle
                            textFormat: Text.PlainText
                            color: theme.uiTextPrimary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 12
                            font.weight: Font.Medium
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                    }
                }

                // Action filter input matching the launcher's top search bar.
                Item {
                    id: actionSearchField
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        visible: actionInput.text.length === 0
                        text: "Search actions\u2026"
                        textFormat: Text.PlainText
                        color: theme.uiTextTertiary
                        font: actionInput.font
                        elide: Text.ElideRight
                    }

                    TextInput {
                        id: actionInput
                        objectName: "actionSearchInput"
                        Accessible.name: "Search actions"
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width
                        color: theme.uiTextPrimary
                        selectionColor: theme.uiControlHover
                        selectedTextColor: theme.uiTextPrimary
                        font.family: theme.uiFontFamily
                        font.pixelSize: 18
                        font.weight: Font.Normal
                        font.letterSpacing: -0.25
                        clip: true
                        text: backend.actionQuery

                        onTextEdited: {
                            backend.markKeyEventStart()
                            backend.actionQuery = text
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
                        Keys.onBacktabPressed: {
                            backend.markKeyEventStart()
                            backend.moveSelection(-1)
                        }
                        Keys.onReturnPressed: function(event) {
                            if (!event.isAutoRepeat)
                                backend.activate()
                        }
                        Keys.onEnterPressed: function(event) {
                            if (!event.isAutoRepeat)
                                backend.activate()
                        }
                        Keys.onPressed: function(event) {
                            if (event.key === Qt.Key_Backspace
                                    && (event.modifiers & Qt.ControlModifier)) {
                                backend.markKeyEventStart()
                                root.deleteWordInActionQuery()
                                event.accepted = true
                            } else if (event.key === Qt.Key_N
                                       && (event.modifiers & Qt.ControlModifier)) {
                                backend.markKeyEventStart()
                                backend.moveSelection(1)
                                event.accepted = true
                            } else if (event.key === Qt.Key_P
                                       && (event.modifiers & Qt.ControlModifier)) {
                                backend.markKeyEventStart()
                                backend.moveSelection(-1)
                                event.accepted = true
                            } else if ((event.modifiers & Qt.AltModifier)
                                       && !(event.modifiers & (Qt.ControlModifier | Qt.MetaModifier))
                                       && event.key >= Qt.Key_A && event.key <= Qt.Key_Z) {
                                const letter = String.fromCharCode(event.key)
                                if (backend.triggerActionShortcut(letter))
                                    event.accepted = true
                            }
                        }
                    }
                }

                // Right-aligned Esc keycap (clickable unwind).
                Item {
                    Layout.preferredWidth: actionEscCap.implicitWidth
                    Layout.preferredHeight: 22
                    Layout.alignment: Qt.AlignVCenter

                    KeyCap {
                        id: actionEscCap
                        anchors.centerIn: parent
                        label: "Esc"
                    }

                    HoverHandler {
                        cursorShape: Qt.PointingHandCursor
                    }
                    TapHandler {
                        gesturePolicy: TapHandler.WithinBounds
                        onTapped: root.handleEscape()
                    }
                }
            }
        }

        // Attached opaque drop sheet directly beneath the mode-swap header.
        Item {
            id: actionPopover
            objectName: "actionMenuPopover"
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: 1
            anchors.rightMargin: 1
            anchors.top: parent.top
            anchors.topMargin: root.headerExtent
            height: root.actionMenuHeight

            // Frosted backing (compositor blur shows cleanly through because the
            // results layer is clipped below this sheet); fully opaque in Solid mode.
            Shape {
                anchors.fill: parent

                ShapePath {
                    fillColor: root.actionSheetFill
                    strokeColor: "transparent"
                    strokeWidth: 0
                    PathSvg {
                        path: Icons.smoothBottomPath(actionPopover.width, actionPopover.height,
                                                     18, 0)
                    }
                }

                ShapePath {
                    fillColor: "transparent"
                    strokeColor: theme.uiPopoverBorder
                    strokeWidth: 1
                    PathSvg {
                        path: Icons.smoothBottomStrokePath(actionPopover.width,
                                                           actionPopover.height, 18, 0.5)
                    }
                }
            }

            // Keep clicks inside the sheet body from dismissing via the scrim.
            TapHandler {
                gesturePolicy: TapHandler.WithinBounds
                onTapped: root.focusActionSearch()
            }

            ListView {
                id: actionList
                objectName: "actionList"
                Accessible.name: "Actions"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.topMargin: root.actionPaddingY
                anchors.bottom: actionHintSeparator.top
                anchors.leftMargin: 8
                anchors.rightMargin: actionScrollThumb.visible ? 12 : 8
                anchors.bottomMargin: root.actionPaddingY
                clip: true
                spacing: root.actionRowGap
                model: backend.currentActions
                currentIndex: backend.actionSelectedIndex
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: 0
                visible: backend.actionCount > 0

                WheelScroll { flickable: actionList }
                onCurrentIndexChanged: {
                    if (visible && currentIndex >= 0 && currentIndex < count)
                        positionViewAtIndex(currentIndex, ListView.Contain)
                }

                delegate: Item {
                    id: actWrap
                    required property int index
                    required property var modelData
                    readonly property bool hasSection: modelData.showSection === true
                    readonly property int sectionHeight: hasSection ? (index === 0 ? 20 : 28) : 0
                    readonly property bool isSelected: index === backend.actionSelectedIndex

                    width: actionList.width
                    height: sectionHeight + root.actionRowHeight

                    // Section header (Primary / Manage).
                    Text {
                        visible: actWrap.hasSection
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        anchors.top: parent.top
                        anchors.topMargin: actWrap.index === 0 ? 2 : 10
                        text: String(actWrap.modelData.section || "")
                        textFormat: Text.PlainText
                        color: theme.uiTextSecondary
                        font.family: theme.uiFontFamily
                        font.pixelSize: 11
                        font.weight: Font.Medium
                        elide: Text.ElideRight
                    }

                    // Spacious two-line action row matching the T1 mockup.
                    Rectangle {
                        id: actRow
                        objectName: "actionRow"
                        readonly property int index: actWrap.index
                        readonly property bool isSelected: actWrap.isSelected
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: root.actionRowHeight
                        radius: 10
                        color: actRow.isSelected ? theme.uiMenuHover
                                                 : (actHover.hovered ? theme.uiRowHover : "transparent")
                        border.width: actRow.isSelected ? 1 : 0
                        border.color: actRow.isSelected ? theme.uiControlBorder : "transparent"

                        Accessible.role: Accessible.ListItem
                        Accessible.name: actWrap.modelData.title
                        Accessible.description: actWrap.modelData.detail
                        Accessible.selectable: true
                        Accessible.selected: actRow.isSelected
                        Accessible.onPressAction: backend.activateIndex(actWrap.index)

                        HoverHandler {
                            id: actHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            gesturePolicy: TapHandler.WithinBounds
                            onTapped: backend.activateIndex(actWrap.index)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 12

                            Item {
                                Layout.preferredWidth: 18
                                Layout.preferredHeight: 18
                                Layout.alignment: Qt.AlignVCenter

                                IconView {
                                    anchors.centerIn: parent
                                    name: actWrap.modelData.iconName || "gear"
                                    color: actRow.isSelected ? theme.uiTextPrimary : theme.uiMenuSymbol
                                    size: 16
                                    strokeWidth: 1.75
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.alignment: Qt.AlignVCenter
                                spacing: 1

                                Text {
                                    Layout.fillWidth: true
                                    text: actWrap.modelData.title
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: actRow.isSelected ? Font.Medium : Font.Normal
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }

                                Text {
                                    visible: String(actWrap.modelData.detail || "").length > 0
                                    Layout.fillWidth: true
                                    text: actWrap.modelData.detail || ""
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    maximumLineCount: 1
                                }
                            }

                            ShortcutCaps {
                                Layout.alignment: Qt.AlignVCenter
                                filled: true
                                shortcut: actWrap.modelData.shortcut
                            }
                        }
                    }
                }
            }

            // Soft scroll fades when actions overflow the sheet height.
            Rectangle {
                anchors.left: actionList.left
                anchors.right: actionList.right
                anchors.top: actionList.top
                height: 16
                visible: actionList.visible && !actionList.atYBeginning
                gradient: Gradient {
                    GradientStop { position: 0.0; color: root.actionSheetFill }
                    GradientStop { position: 1.0; color: Qt.alpha(root.actionSheetFill, 0) }
                }
            }

            Rectangle {
                anchors.left: actionList.left
                anchors.right: actionList.right
                anchors.bottom: actionList.bottom
                height: 18
                visible: actionList.visible && !actionList.atYEnd
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Qt.alpha(root.actionSheetFill, 0) }
                    GradientStop { position: 1.0; color: root.actionSheetFill }
                }
            }

            ScrollThumb {
                id: actionScrollThumb
                objectName: "actionScrollThumb"
                flickable: actionList
                topOffset: root.actionPaddingY
                trackInset: 2
                minimumLength: 24
                anchors.right: parent.right
                anchors.rightMargin: 4
                width: root.scrollbarWidth
                color: Qt.alpha(theme.uiTextPrimary, 0.42)
                opacity: actionList.contentHeight > actionList.height + 2 ? 1.0 : 0.0
            }

            Text {
                visible: backend.actionCount === 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: actionList.verticalCenter
                text: "No matching actions"
                textFormat: Text.PlainText
                color: theme.uiTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 13
            }

            Rectangle {
                id: actionHintSeparator
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: actionHintBar.top
                height: 1
                color: theme.uiSeparator
            }

            // Compact keyboard hint strip at the bottom of the drop sheet.
            Item {
                id: actionHintBar
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: root.actionHintBarHeight

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    spacing: 8

                    Row {
                        spacing: 4
                        Layout.alignment: Qt.AlignVCenter

                        KeyCap { label: "\u2191"; anchors.verticalCenter: parent.verticalCenter }
                        KeyCap { label: "\u2193"; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            leftPadding: 2
                            rightPadding: 6
                            text: "Move"
                            textFormat: Text.PlainText
                            color: theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 10
                        }

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 1
                            height: 11
                            color: theme.uiSeparator
                        }

                        Item { width: 4; height: 1 }

                        KeyCap { label: "Alt"; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "+"
                            textFormat: Text.PlainText
                            color: theme.uiTextTertiary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 10
                        }
                        KeyCap { label: "Key"; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            leftPadding: 2
                            text: "Quick run"
                            textFormat: Text.PlainText
                            color: theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 10
                        }
                    }

                    Item { Layout.fillWidth: true }

                    Row {
                        spacing: 5
                        Layout.alignment: Qt.AlignVCenter

                        KeyCap { label: "\u21B5"; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Run"
                            textFormat: Text.PlainText
                            color: theme.uiTextSecondary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 10
                        }
                    }
                }
            }
        }
    }

    // ── Unified Options popover (footer strip / Ctrl+K) ──────────────────

    Item {
        id: optionsLayer
        anchors.fill: parent
        visible: root.optionsOpen && !backend.onboardingOpen
        z: 50

        MenuSurface {
            id: optionsPopover
            objectName: "optionsPopover"
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.bottom: parent.bottom
            anchors.bottomMargin: root.footerReservedHeight + 8
            width: 356
            height: root.optionsPopoverHeight

            Item {
                id: optionsSearchField
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                height: 38

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 18
                    visible: optionsInput.text.length === 0
                    text: "Search options and actions\u2026"
                    textFormat: Text.PlainText
                    color: theme.uiTextTertiary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                }

                TextInput {
                    id: optionsInput
                    objectName: "optionsSearchInput"
                    Accessible.name: "Search options and actions"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 18
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.uiTextPrimary
                    selectionColor: theme.uiControlHover
                    selectedTextColor: theme.uiTextPrimary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                    clip: true
                    text: root.optionsQuery

                    onTextEdited: {
                        root.optionsQuery = text
                        root.optionsSelected = 0
                        Qt.callLater(root.ensureOptionSelection)
                    }
                    Keys.onUpPressed: root.moveOptionSelection(-1)
                    Keys.onDownPressed: root.moveOptionSelection(1)
                    Keys.onTabPressed: root.moveOptionSelection(1)
                    Keys.onBacktabPressed: root.moveOptionSelection(-1)
                    Keys.onReturnPressed: function(event) {
                        if (!event.isAutoRepeat)
                            root.activateOptionRow(root.optionsSelected)
                    }
                    Keys.onEnterPressed: function(event) {
                        if (!event.isAutoRepeat)
                            root.activateOptionRow(root.optionsSelected)
                    }
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_Backspace && (event.modifiers & Qt.ControlModifier)) {
                            root.deleteWordInOptionsQuery()
                            event.accepted = true
                        } else if (event.key === Qt.Key_N && (event.modifiers & Qt.ControlModifier)) {
                            root.moveOptionSelection(1)
                            event.accepted = true
                        } else if (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier)) {
                            root.moveOptionSelection(-1)
                            event.accepted = true
                        }
                    }
                }
            }

            Rectangle {
                id: optionsSearchSeparator
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: optionsSearchField.bottom
                height: 1
                color: theme.uiSeparator
            }

            ListView {
                id: optionsList
                objectName: "optionsList"
                Accessible.name: "Options"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: optionsSearchSeparator.bottom
                anchors.bottom: parent.bottom
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.topMargin: 0
                anchors.bottomMargin: 8
                clip: true
                spacing: 1
                model: root.optionsRows
                currentIndex: root.optionsSelected
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: 0
                visible: root.optionsRows.length > 0

                WheelScroll { flickable: optionsList }
                onCurrentIndexChanged: {
                    if (visible && currentIndex >= 0 && currentIndex < count)
                        positionViewAtIndex(currentIndex, ListView.Contain)
                }

                header: Item {
                    width: optionsList.width
                    height: 18
                }
                footer: Item {
                    width: optionsList.width
                    height: 18
                }

                delegate: Item {
                    id: optionRow
                    objectName: "optionRow"
                    required property int index
                    required property var modelData
                    readonly property bool isSelectable: modelData.selectable === true
                    readonly property bool isSelected: index === root.optionsSelected

                    width: optionsList.width
                    height: modelData.type === "header" ? 26 : (modelData.type === "info" ? 28 : 42)

                    // Section header
                    Item {
                        visible: optionRow.modelData.type === "header"
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10

                        RowLayout {
                            anchors.fill: parent
                            spacing: 6

                            Text {
                                Layout.alignment: Qt.AlignVCenter
                                text: optionRow.modelData.title
                                textFormat: Text.PlainText
                                color: theme.uiTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 11
                                font.weight: Font.Medium
                            }
                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.alignment: Qt.AlignVCenter
                                visible: String(optionRow.modelData.count || "").length > 0
                                text: optionRow.modelData.count || ""
                                textFormat: Text.PlainText
                                color: theme.uiTextTertiary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 11
                                font.weight: Font.Medium
                                elide: Text.ElideRight
                            }
                        }
                    }

                    // Keyboard shortcut reference row
                    Item {
                        visible: optionRow.modelData.type === "info"
                        anchors.fill: parent

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8

                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                text: optionRow.modelData.title
                                textFormat: Text.PlainText
                                color: theme.uiTextSecondary
                                font.family: theme.uiFontFamily
                                font.pixelSize: 12
                                elide: Text.ElideRight
                            }
                            ShortcutCaps {
                                Layout.alignment: Qt.AlignVCenter
                                shortcut: optionRow.modelData.shortcut || ""
                            }
                        }
                    }

                    // Clickable action/menu row
                    Rectangle {
                        visible: optionRow.isSelectable
                        anchors.fill: parent
                        radius: 10
                        color: optionRow.isSelected
                               ? theme.uiMenuHover
                               : (optionHover.hovered ? theme.uiRowHover : "transparent")

                        Accessible.role: Accessible.ListItem
                        Accessible.name: optionRow.modelData.title
                        Accessible.description: optionRow.modelData.detail || ""
                        Accessible.selectable: true
                        Accessible.selected: optionRow.isSelected
                        Accessible.onPressAction: root.activateOptionRow(optionRow.index)

                        HoverHandler {
                            id: optionHover
                            cursorShape: optionRow.isSelectable ? Qt.PointingHandCursor : Qt.ArrowCursor
                        }
                        TapHandler {
                            gesturePolicy: TapHandler.WithinBounds
                            enabled: optionRow.isSelectable
                            onTapped: root.activateOptionRow(optionRow.index)
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            spacing: 9

                            Item {
                                Layout.preferredWidth: root.menuIconSize
                                Layout.preferredHeight: root.menuIconSize

                                IconView {
                                    anchors.centerIn: parent
                                    name: optionRow.modelData.iconName || "gear"
                                    color: theme.uiMenuSymbol
                                    size: 16
                                    strokeWidth: 1.7
                                }
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                spacing: 0

                                Text {
                                    Layout.fillWidth: true
                                    text: optionRow.modelData.title
                                    textFormat: Text.PlainText
                                    color: theme.uiTextPrimary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.Normal
                                    elide: Text.ElideRight
                                }
                                Text {
                                    Layout.fillWidth: true
                                    visible: String(optionRow.modelData.detail || "").length > 0
                                    text: optionRow.modelData.detail || ""
                                    textFormat: Text.PlainText
                                    color: theme.uiTextSecondary
                                    font.family: theme.uiFontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }
                            }

                            ShortcutCaps {
                                Layout.alignment: Qt.AlignVCenter
                                visible: String(optionRow.modelData.shortcut || "").length > 0
                                shortcut: optionRow.modelData.shortcut || ""
                            }
                        }
                    }
                }
            }

            Rectangle {
                visible: root.optionsRows.length > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: optionsSearchSeparator.bottom
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                height: 18
                gradient: Gradient {
                    GradientStop { position: 0.0; color: theme.uiPopoverBackground }
                    GradientStop { position: 1.0; color: "transparent" }
                }
            }

            Rectangle {
                visible: root.optionsRows.length > 0
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.bottomMargin: 8
                height: 18
                gradient: Gradient {
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 1.0; color: theme.uiPopoverBackground }
                }
            }

            Text {
                visible: root.optionsRows.length === 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: optionsSearchSeparator.bottom
                anchors.topMargin: 24
                text: "No matching options"
                textFormat: Text.PlainText
                color: theme.uiTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 13
            }
        }
    }

    // ── Emoji hover tooltip (Variant A · Minimal Pill) ─────────────────

    Item {
        id: emojiTooltipLayer
        anchors.fill: parent
        z: 45
        visible: true

        Item {
            id: emojiHoverTooltip
            objectName: "emojiHoverTooltip"
            readonly property real pad: 8
            readonly property real arrowH: 5.5
            readonly property real pillRadius: 8
            readonly property color color: Qt.alpha(theme.uiPopoverBackground, 1)
            readonly property bool showBelow: (emojiGrid.tooltipTileTop - height - arrowH - 5) < root.headerExtent
            visible: emojiGrid.tooltipVisible && root.emojiGridMode
                     && !root.anyMenuOpen && !backend.settingsOpen && !backend.onboardingOpen
                     && emojiGrid.hoveredLabel.length > 0
            width: Math.max(44, Math.ceil(emojiTooltipText.implicitWidth) + 20)
            height: Math.max(26, Math.ceil(emojiTooltipText.implicitHeight) + 10)
            x: Math.max(8, Math.min(parent.width - width - 8, Math.round(emojiGrid.tooltipCenterX - width / 2)))
            y: showBelow
               ? Math.round(emojiGrid.tooltipTileBottom + 5 + arrowH)
               : Math.round(emojiGrid.tooltipTileTop - height - arrowH - 5)
            readonly property real arrowX: emojiGrid.tooltipCenterX - x
            readonly property real dpr: Window.window ? Window.window.devicePixelRatio : 1

            Image {
                x: -emojiHoverTooltip.pad
                y: (emojiHoverTooltip.showBelow ? -emojiHoverTooltip.arrowH : 0) - emojiHoverTooltip.pad
                width: emojiHoverTooltip.width + emojiHoverTooltip.pad * 2
                height: emojiHoverTooltip.height + emojiHoverTooltip.arrowH + emojiHoverTooltip.pad * 2
                source: emojiHoverTooltip.visible
                        ? Icons.tooltipSource(emojiHoverTooltip.color,
                                              theme.uiPopoverBorder,
                                              emojiHoverTooltip.width,
                                              emojiHoverTooltip.height,
                                              emojiHoverTooltip.pillRadius,
                                              emojiHoverTooltip.arrowX,
                                              emojiHoverTooltip.showBelow ? "up" : "down",
                                              emojiHoverTooltip.pad)
                        : ""
                sourceSize: Qt.size(Math.max(1, Math.round(width * emojiHoverTooltip.dpr)),
                                    Math.max(1, Math.round(height * emojiHoverTooltip.dpr)))
                fillMode: Image.Stretch
                smooth: true
                cache: false
                asynchronous: false
            }

            Text {
                id: emojiTooltipText
                objectName: "emojiHoverTooltipText"
                anchors.centerIn: parent
                text: emojiGrid.hoveredLabel
                textFormat: Text.PlainText
                color: theme.uiTextPrimary
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
                font.letterSpacing: -0.1
                Accessible.ignored: true
            }
        }
    }

    // ── Emoji category popover ────────────────────────────────────────────

    Item {
        id: emojiMenuLayer
        anchors.fill: parent
        visible: root.emojiMenuOpen && !backend.onboardingOpen
        z: 50

        MenuSurface {
            id: emojiMenuPopover
            objectName: "emojiMenuPopover"
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.rightMargin: 16
            anchors.topMargin: root.headerExtent
            width: 220
            height: root.emojiMenuHeight

            color: Qt.alpha(theme.uiPopoverBackground, 1)

            Rectangle {
                id: emojiSearchField
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: 8
                height: 30
                radius: 8
                color: theme.uiPanelFill
                border.color: theme.uiCardStroke

                IconView {
                    anchors.left: parent.left
                    anchors.leftMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    name: "search"
                    color: theme.uiTextSecondary
                    size: 15
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.left: parent.left
                    anchors.leftMargin: 30
                    visible: emojiMenuInput.text.length === 0
                    text: "Search categories\u2026"
                    textFormat: Text.PlainText
                    color: theme.uiTextTertiary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                }

                TextInput {
                    id: emojiMenuInput
                    objectName: "emojiMenuSearchInput"
                    Accessible.name: "Search emoji categories"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 30
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    color: theme.uiTextPrimary
                    selectionColor: theme.uiControlHover
                    selectedTextColor: theme.uiTextPrimary
                    font.family: theme.uiFontFamily
                    font.pixelSize: 13
                    clip: true
                    text: root.emojiMenuQuery

                    onTextEdited: {
                        root.emojiMenuQuery = text
                        root.emojiMenuSelected = 0
                    }

                    Keys.onUpPressed: root.moveEmojiMenuSelection(-1)
                    Keys.onDownPressed: root.moveEmojiMenuSelection(1)
                    Keys.onTabPressed: root.moveEmojiMenuSelection(1)
                    Keys.onBacktabPressed: root.moveEmojiMenuSelection(-1)
                    Keys.onReturnPressed: function(event) {
                        if (!event.isAutoRepeat)
                            root.selectEmojiMenuIndex(root.emojiMenuSelected)
                    }
                    Keys.onEnterPressed: function(event) {
                        if (!event.isAutoRepeat)
                            root.selectEmojiMenuIndex(root.emojiMenuSelected)
                    }
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_N && (event.modifiers & Qt.ControlModifier)) {
                            root.moveEmojiMenuSelection(1)
                            event.accepted = true
                        } else if (event.key === Qt.Key_P && (event.modifiers & Qt.ControlModifier)) {
                            root.moveEmojiMenuSelection(-1)
                            event.accepted = true
                        }
                    }
                }
            }

            ListView {
                id: emojiMenuList
                objectName: "emojiMenuList"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: emojiSearchField.bottom
                anchors.bottom: parent.bottom
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                anchors.topMargin: 8
                anchors.bottomMargin: 8
                clip: true
                spacing: 1
                model: root.filteredEmojiMenuItems
                currentIndex: root.emojiMenuSelected
                boundsBehavior: Flickable.StopAtBounds
                highlightMoveDuration: 0
                visible: root.filteredEmojiMenuItems.length > 0

                WheelScroll { flickable: emojiMenuList }
                onCurrentIndexChanged: {
                    if (visible && currentIndex >= 0 && currentIndex < count)
                        positionViewAtIndex(currentIndex, ListView.Contain)
                }

                delegate: Item {
                    id: emojiCatRow
                    objectName: "emojiCategoryRow"
                    required property int index
                    required property var modelData
                    readonly property bool isSelected: index === root.emojiMenuSelected
                    readonly property bool isCurrent: backend.emojiCategory === modelData.id

                    width: emojiMenuList.width
                    readonly property int gap: index === 0 ? root.emojiMenuDivider : 0
                    height: root.emojiMenuRowHeight + gap

                    Rectangle {
                        width: parent.width
                        height: root.emojiMenuRowHeight
                        radius: 7
                        color: emojiCatRow.isSelected ? theme.uiMenuHover
                              : (catRowHover.hovered ? theme.uiRowHover : "transparent")

                        HoverHandler {
                            id: catRowHover
                            cursorShape: Qt.PointingHandCursor
                        }
                        TapHandler {
                            gesturePolicy: TapHandler.WithinBounds
                            onTapped: root.selectEmojiMenuIndex(emojiCatRow.index)
                        }
                    }
                    Rectangle {
                        visible: emojiCatRow.gap > 0
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 3
                        x: 8
                        width: parent.width - 16
                        height: 1
                        color: theme.uiSeparator
                    }

                    Accessible.role: Accessible.ListItem
                    Accessible.name: emojiCatRow.modelData.title
                    Accessible.selectable: true
                    Accessible.selected: emojiCatRow.isCurrent
                    Accessible.onPressAction: root.selectEmojiMenuIndex(emojiCatRow.index)

                    RowLayout {
                        width: parent.width - 16
                        x: 8
                        height: root.emojiMenuRowHeight
                        spacing: 8

                        Text {
                            Layout.preferredWidth: 16
                            horizontalAlignment: Text.AlignHCenter
                            text: emojiCatRow.modelData.glyph
                            font.family: "Noto Color Emoji"
                            font.pixelSize: 15
                            Accessible.ignored: true
                        }
                        Text {
                            Layout.fillWidth: true
                            Layout.minimumWidth: 0
                            text: emojiCatRow.modelData.title
                            textFormat: Text.PlainText
                            color: theme.uiTextPrimary
                            font.family: theme.uiFontFamily
                            font.pixelSize: 13
                            elide: Text.ElideRight
                        }
                        IconView {
                            visible: emojiCatRow.isCurrent
                            Layout.alignment: Qt.AlignVCenter
                            name: "check"
                            color: theme.uiTextSecondary
                            size: 14
                            strokeWidth: 1.8
                        }
                    }
                }
            }

            Text {
                visible: root.filteredEmojiMenuItems.length === 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: emojiMenuList.verticalCenter
                text: "No Results"
                textFormat: Text.PlainText
                color: theme.uiTextTertiary
                font.family: theme.uiFontFamily
                font.pixelSize: 13
            }
        }
    }

    // ── Transient message pill / warning HUD ──────────────────────────────

    Rectangle {
        id: statusPill
        objectName: "statusPill"
        readonly property string message: backend.statusBanner.length > 0
                                         ? backend.statusBanner
                                         : root.hudMessage
        readonly property bool isWarning: backend.statusBanner.length > 0
        visible: message.length > 0 && !backend.settingsOpen && !backend.onboardingOpen
                 && !root.optionsOpen && !backend.actionsOpen
        z: 30
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: root.footerReservedHeight + 8
        height: 34
        width: Math.min(420, pillRow.implicitWidth + 28)
        radius: 17
        color: theme.uiPopoverBackground
        border.color: isWarning ? theme.uiWarningBorder : theme.uiPopoverBorder
        border.width: 1

        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 8

            IconView {
                anchors.verticalCenter: parent.verticalCenter
                name: statusPill.isWarning ? "warning" : "check"
                color: statusPill.isWarning ? theme.uiWarning : theme.uiAccent
                size: 15
                strokeWidth: 1.8
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(360, implicitWidth)
                text: statusPill.message
                textFormat: Text.PlainText
                color: theme.uiTextPrimary
                font.family: theme.uiFontFamily
                font.pixelSize: 12
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
        }
    }

    // ── Lazy-loaded Settings view ─────────────────────────────────────────

    Loader {
        id: settingsLoader
        anchors.fill: parent
        active: backend.settingsOpen
        visible: backend.settingsOpen && !backend.onboardingOpen
        source: "qrc:/SettingsView.qml"
        z: 100
        onLoaded: root.settingsViewRef = item
        onActiveChanged: if (!active) root.settingsViewRef = null
    }

    // ── Lazy-loaded Welcome Guide / onboarding ────────────────────────────

    Loader {
        id: onboardingLoader
        anchors.fill: parent
        active: backend.onboardingOpen
        visible: backend.onboardingOpen
        source: "qrc:/onboarding/OnboardingView.qml"
        z: 200
        onLoaded: {
            const view = onboardingLoader.item as Item
            if (view)
                view.forceActiveFocus()
        }
    }
}

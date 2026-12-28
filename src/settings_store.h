#pragma once

#include <QString>
#include <QStringList>

struct LauncherSettings {
    // Bookmarks (opt-out disabledBrowsers so newly discovered browsers work automatically)
    bool bookmarksEnabled = true;
    QString bookmarkPrefix = QStringLiteral("br");
    bool includeBookmarksInGlobalSearch = false;
    bool openBookmarksInSourceBrowser = false;
    QStringList disabledBrowsers;
    QStringList customBookmarkPaths;

    // Calculator
    bool calculatorEnabled = true;

    // File search
    bool fileSearchEnabled = true;
    bool filePreviewEnabled = true;
    QString filePrefix = QStringLiteral("f");
    bool includeFilesInGlobalSearch = true;
    QStringList fileSearchRoots; // effective when fileSearchRootsConfigured is true; empty means no roots
    bool fileSearchRootsConfigured = false; // false => auto defaults (Documents, Downloads, Desktop, Work, Projects)

    // Clipboard history (opt-in, reads Omarchy's existing clipboard-history.json on demand)
    bool clipboardEnabled = false;
    QString clipboardPrefix = QStringLiteral("cb");

    // Emoji picker (grid layout with labels)
    bool emojiEnabled = true;
    QString emojiPrefix = QStringLiteral("em");

    // Google search & suggestions (opt-in network source, disabled by default)
    bool googleSearchEnabled = false;
    QString googleSearchPrefix = QStringLiteral("gg");
    bool googleSuggestionsEnabled = true;

    // Adaptive ranking (opaque IDs + frecency in $XDG_STATE_HOME/tinyspot/usage.json)
    bool adaptiveRankingEnabled = true;

    // Appearance & Theme
    QString themeId = QStringLiteral("tinyspot"); // "tinyspot", "system", "dark", "light", "reui", "reui-dark", "t3-dark", or "omarchy:<slug>"
    QString appearanceMode = QStringLiteral("dark");     // "dark", "light", or "system" (TinySpot + adaptive themes)
    QString surfaceMode = QStringLiteral("frosted");     // "frosted" or "solid"
    int cornerRadiusOverride = -1;              // -1 follows Hyprland decoration:rounding, else 0..16
    bool compactRows = false;
    bool showIcons = true;
    bool showSectionHeaders = true;
    bool showFooterStrip = true;

    // Onboarding (missing in existing settings files is treated as completed)
    bool hasCompletedOnboarding = false;

    // General & Behavior
    bool showApps = true;
    bool showWindows = true;
    bool showSystemControls = true;
    int maxVisibleResults = 12; // 5..50
    bool closeOnBlur = false;
    bool clearQueryOnOpen = true;
    bool restoreFocusOnCancel = true;

    enum class PrefixSource {
        Bookmarks,
        Files,
        Clipboard,
        Emoji,
        Google,
    };

    static LauncherSettings defaults() { return LauncherSettings{}; }
    static QString normalizeBookmarkPrefix(const QString &raw);
    static QString normalizePrefix(const QString &raw, const QString &fallback);
    static QString defaultPrefix(PrefixSource source);
    static QString prefixLabel(PrefixSource source);
    static QString normalizePrefixFor(PrefixSource source, const QString &raw);
    static QString prefixValue(const LauncherSettings &settings, PrefixSource source);
    static void setPrefixValue(LauncherSettings &settings, PrefixSource source, const QString &prefix);
    static bool findPrefixOwner(const LauncherSettings &settings,
                                const QString &prefix,
                                PrefixSource ignore,
                                PrefixSource *ownerOut = nullptr);
    static void resolvePrefixCollisions(LauncherSettings &settings);
    static bool isSafeBrowserId(const QString &id);
    static QStringList legacyKnownBrowserIds();
};

class SettingsStore {
public:
    explicit SettingsStore(const QString &configPath = {});

    static QString defaultConfigPath();

    QString configPath() const { return m_configPath; }
    const LauncherSettings &settings() const { return m_settings; }
    LauncherSettings &settings() { return m_settings; }

    bool load(QString *errorOut = nullptr);
    bool save(QString *errorOut = nullptr) const;
    void reset();

    void setSettings(const LauncherSettings &settings);

private:
    QString m_configPath;
    LauncherSettings m_settings;
};

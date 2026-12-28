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
    QString filePrefix = QStringLiteral("f");
    bool includeFilesInGlobalSearch = true;
    QStringList fileSearchRoots; // empty => auto defaults (Documents, Downloads, Desktop, Work, Projects)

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

    // Adaptive ranking (opaque IDs + frecency in $XDG_STATE_HOME/omarchy-launcher/usage.json)
    bool adaptiveRankingEnabled = true;

    // Appearance & Theme
    QString themeId = QStringLiteral("system"); // "system", "dark", "light", "reui", "reui-dark", "t3-dark", or "omarchy:<slug>"
    int cornerRadiusOverride = -1;              // -1 follows Hyprland decoration:rounding, else 0..16
    bool compactRows = false;
    bool showIcons = true;
    bool showSectionHeaders = true;
    bool showFooterHints = true;

    // General & Behavior
    bool showApps = true;
    bool showWindows = true;
    bool showSystemControls = true;
    int maxVisibleResults = 12; // 5..50
    bool closeOnBlur = false;
    bool clearQueryOnOpen = true;
    bool restoreFocusOnCancel = true;

    static LauncherSettings defaults() { return LauncherSettings{}; }
    static QString normalizeBookmarkPrefix(const QString &raw);
    static QString normalizePrefix(const QString &raw, const QString &fallback);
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

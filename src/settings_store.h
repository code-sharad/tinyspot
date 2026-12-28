#pragma once

#include <QString>
#include <QStringList>

struct LauncherSettings {
    // Bookmarks
    bool bookmarksEnabled = true;
    QString bookmarkPrefix = QStringLiteral("br");
    bool includeBookmarksInGlobalSearch = false;
    bool openBookmarksInSourceBrowser = false;
    QStringList enabledBrowsers = {
        QStringLiteral("brave"),
        QStringLiteral("brave-origin"),
        QStringLiteral("chrome"),
        QStringLiteral("chromium"),
        QStringLiteral("firefox"),
        QStringLiteral("zen"),
    };

    // Appearance & Theme
    QString themeId = QStringLiteral("system"); // "system", "dark", "light", or "omarchy:<slug>"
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
    static QStringList allowedBrowserIds();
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

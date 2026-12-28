#pragma once

#include "bookmarks.h"
#include "clipboard_history.h"
#include "desktop_integration.h"
#include "file_index.h"
#include "models.h"
#include "settings_store.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QVector>
#include <atomic>
#include <cstdint>
#include <memory>

class FilePreviewService;
class GoogleSearchClient;
class HyprlandAdapter;
class OmarchyControls;
class QQuickImageProvider;
class UsageStore;
class WorktreeStore;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString actionQuery READ actionQuery WRITE setActionQuery NOTIFY actionQueryChanged)
    Q_PROPERTY(bool actionsOpen READ actionsOpen NOTIFY actionsOpenChanged)
    Q_PROPERTY(bool settingsOpen READ settingsOpen NOTIFY settingsOpenChanged)
    Q_PROPERTY(bool onboardingOpen READ onboardingOpen NOTIFY onboardingOpenChanged)
    Q_PROPERTY(bool hasCompletedOnboarding READ hasCompletedOnboarding NOTIFY settingsChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY reducedMotionChanged)
    Q_PROPERTY(DesktopIntegration *desktopIntegration READ desktopIntegration CONSTANT)
    Q_PROPERTY(bool bookmarkMode READ bookmarkMode NOTIFY resultsChanged)
    Q_PROPERTY(bool fileMode READ fileMode NOTIFY resultsChanged)
    Q_PROPERTY(bool clipboardMode READ clipboardMode NOTIFY resultsChanged)
    Q_PROPERTY(bool emojiMode READ emojiMode NOTIFY resultsChanged)
    Q_PROPERTY(bool googleMode READ googleMode NOTIFY resultsChanged)
    Q_PROPERTY(int emojiGridColumns READ emojiGridColumns CONSTANT)
    Q_PROPERTY(QVariantList emojiCategories READ emojiCategories CONSTANT)
    Q_PROPERTY(QString emojiCategory READ emojiCategory WRITE setEmojiCategory NOTIFY emojiCategoryChanged)
    Q_PROPERTY(QString emojiCategoryTitle READ emojiCategoryTitle NOTIFY emojiCategoryChanged)
    Q_PROPERTY(QVariantList emojiSections READ emojiSections NOTIFY resultsChanged)
    Q_PROPERTY(bool emojiSearchActive READ emojiSearchActive NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList frequentEmojis READ frequentEmojis NOTIFY usageChanged)
    Q_PROPERTY(bool bookmarksScanning READ bookmarksScanning NOTIFY bookmarksChanged)
    Q_PROPERTY(int bookmarkCount READ bookmarkCount NOTIFY bookmarksChanged)
    Q_PROPERTY(bool filesScanning READ filesScanning NOTIFY filesChanged)
    Q_PROPERTY(int fileCount READ fileCount NOTIFY filesChanged)
    Q_PROPERTY(int usageItemCount READ usageItemCount NOTIFY usageChanged)
    Q_PROPERTY(QStringList effectiveFileRoots READ effectiveFileRoots NOTIFY filesChanged)
    Q_PROPERTY(QStringList fileSearchRoots READ fileSearchRoots NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList bookmarkSources READ bookmarkSources NOTIFY bookmarksChanged)
    Q_PROPERTY(QStringList customBookmarkPaths READ customBookmarkPaths NOTIFY settingsChanged)
    Q_PROPERTY(QString prefixError READ prefixError NOTIFY prefixErrorChanged)
    Q_PROPERTY(QString settingsSaveError READ settingsSaveError NOTIFY settingsSaveErrorChanged)
    Q_PROPERTY(QString settingsConfigPath READ settingsConfigPath CONSTANT)

    Q_PROPERTY(bool calculatorEnabled READ calculatorEnabled WRITE setCalculatorEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool fileSearchEnabled READ fileSearchEnabled WRITE setFileSearchEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool filePreviewEnabled READ filePreviewEnabled WRITE setFilePreviewEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString filePrefix READ filePrefix WRITE setFilePrefix NOTIFY settingsChanged)
    Q_PROPERTY(bool includeFilesInGlobalSearch READ includeFilesInGlobalSearch WRITE setIncludeFilesInGlobalSearch NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap preview READ preview NOTIFY previewChanged)
    Q_PROPERTY(bool clipboardEnabled READ clipboardEnabled WRITE setClipboardEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString clipboardPrefix READ clipboardPrefix WRITE setClipboardPrefix NOTIFY settingsChanged)
    Q_PROPERTY(bool clipboardLoading READ clipboardLoading NOTIFY clipboardLoadingChanged)
    Q_PROPERTY(bool emojiEnabled READ emojiEnabled WRITE setEmojiEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString emojiPrefix READ emojiPrefix WRITE setEmojiPrefix NOTIFY settingsChanged)
    Q_PROPERTY(bool googleSearchEnabled READ googleSearchEnabled WRITE setGoogleSearchEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString googleSearchPrefix READ googleSearchPrefix WRITE setGoogleSearchPrefix NOTIFY settingsChanged)
    Q_PROPERTY(bool googleSuggestionsEnabled READ googleSuggestionsEnabled WRITE setGoogleSuggestionsEnabled NOTIFY settingsChanged)
    Q_PROPERTY(bool adaptiveRankingEnabled READ adaptiveRankingEnabled WRITE setAdaptiveRankingEnabled NOTIFY settingsChanged)

    Q_PROPERTY(bool bookmarksEnabled READ bookmarksEnabled WRITE setBookmarksEnabled NOTIFY settingsChanged)
    Q_PROPERTY(QString bookmarkPrefix READ bookmarkPrefix WRITE setBookmarkPrefix NOTIFY settingsChanged)
    Q_PROPERTY(bool includeBookmarksInGlobalSearch READ includeBookmarksInGlobalSearch WRITE setIncludeBookmarksInGlobalSearch NOTIFY settingsChanged)
    Q_PROPERTY(bool openBookmarksInSourceBrowser READ openBookmarksInSourceBrowser WRITE setOpenBookmarksInSourceBrowser NOTIFY settingsChanged)
    Q_PROPERTY(QString themeId READ themeId WRITE setThemeId NOTIFY settingsChanged)
    Q_PROPERTY(QString appearanceMode READ appearanceMode WRITE setAppearanceMode NOTIFY settingsChanged)
    Q_PROPERTY(QString surfaceMode READ surfaceMode WRITE setSurfaceMode NOTIFY settingsChanged)
    Q_PROPERTY(int cornerRadiusOverride READ cornerRadiusOverride WRITE setCornerRadiusOverride NOTIFY settingsChanged)
    Q_PROPERTY(bool compactRows READ compactRows WRITE setCompactRows NOTIFY settingsChanged)
    Q_PROPERTY(bool showIcons READ showIcons WRITE setShowIcons NOTIFY settingsChanged)
    Q_PROPERTY(bool showSectionHeaders READ showSectionHeaders WRITE setShowSectionHeaders NOTIFY settingsChanged)
    Q_PROPERTY(bool showFooterStrip READ showFooterStrip WRITE setShowFooterStrip NOTIFY settingsChanged)
    Q_PROPERTY(bool showApps READ showApps WRITE setShowApps NOTIFY settingsChanged)
    Q_PROPERTY(bool showWindows READ showWindows WRITE setShowWindows NOTIFY settingsChanged)
    Q_PROPERTY(bool showSystemControls READ showSystemControls WRITE setShowSystemControls NOTIFY settingsChanged)
    Q_PROPERTY(int maxVisibleResults READ maxVisibleResults WRITE setMaxVisibleResults NOTIFY settingsChanged)
    Q_PROPERTY(bool closeOnBlur READ closeOnBlur WRITE setCloseOnBlur NOTIFY settingsChanged)
    Q_PROPERTY(bool clearQueryOnOpen READ clearQueryOnOpen WRITE setClearQueryOnOpen NOTIFY settingsChanged)
    Q_PROPERTY(bool restoreFocusOnCancel READ restoreFocusOnCancel WRITE setRestoreFocusOnCancel NOTIFY settingsChanged)

    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectionChanged)
    Q_PROPERTY(int actionSelectedIndex READ actionSelectedIndex WRITE setActionSelectedIndex NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList currentActions READ currentActions NOTIFY actionsChanged)
    Q_PROPERTY(QString selectedEntryId READ selectedEntryId NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryTitle READ selectedEntryTitle NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryKind READ selectedEntryKind NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryVerb READ selectedEntryVerb NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryIcon READ selectedEntryIcon NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryIconName READ selectedEntryIconName NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryIconUrl READ selectedEntryIconUrl NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryWorkspace READ selectedEntryWorkspace NOTIFY selectionChanged)
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY statusChanged)
    Q_PROPERTY(QString lastOutcome READ lastOutcome NOTIFY statusChanged)
    Q_PROPERTY(QString statusBanner READ statusBanner NOTIFY statusChanged)
    Q_PROPERTY(QString emptyMessage READ emptyMessage NOTIFY resultsChanged)
    Q_PROPERTY(bool nightLightOn READ nightLightOn NOTIFY resultsChanged)
    Q_PROPERTY(bool liveMode READ liveMode CONSTANT)
    Q_PROPERTY(bool windowsAvailable READ windowsAvailable NOTIFY resultsChanged)
    Q_PROPERTY(quint64 queryGeneration READ queryGeneration NOTIFY queryChanged)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)
    Q_PROPERTY(bool layerShell READ layerShell WRITE setLayerShell NOTIFY statusChanged)
    Q_PROPERTY(bool panelVisible READ panelVisible WRITE setPanelVisible NOTIFY panelVisibleChanged)
    Q_PROPERTY(QString statsLine READ statsLine NOTIFY statusChanged)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY resultsChanged)
    Q_PROPERTY(int actionCount READ actionCount NOTIFY actionsChanged)

public:
    enum class Mode {
        Sample,
        Live,
    };

    explicit Backend(const QString &backendName = QStringLiteral("software"), QObject *parent = nullptr);
    Backend(const QString &backendName, Mode mode, QObject *parent = nullptr);
    ~Backend() override;

    QString query() const { return m_query; }
    void setQuery(const QString &q);
    // Rejects stale updates whose generation is older than the current query generation.
    bool applyQueryIfCurrent(const QString &q, quint64 generation);
    quint64 queryGeneration() const { return m_queryGen; }

    QString actionQuery() const { return m_actionQuery; }
    void setActionQuery(const QString &q);

    bool actionsOpen() const { return m_actionsOpen; }
    bool settingsOpen() const { return m_settingsOpen; }
    bool onboardingOpen() const { return m_onboardingOpen; }
    bool hasCompletedOnboarding() const { return m_settings && m_settings->settings().hasCompletedOnboarding; }
    bool reducedMotion() const { return m_reducedMotion; }
    void setReducedMotion(bool on);
    DesktopIntegration *desktopIntegration() const { return m_desktop; }
    bool bookmarkMode() const { return m_bookmarkMode; }
    bool fileMode() const { return m_fileMode; }
    bool clipboardMode() const { return m_clipboardMode; }
    bool emojiMode() const { return m_emojiMode; }
    bool googleMode() const { return m_googleMode; }
    int emojiGridColumns() const { return 8; }
    QVariantList emojiCategories() const;
    QString emojiCategory() const { return m_emojiCategory; }
    QString emojiCategoryTitle() const;
    QVariantList emojiSections() const { return m_emojiSections; }
    bool emojiSearchActive() const { return m_emojiSearchActive; }
    void setEmojiCategory(const QString &category);
    Q_INVOKABLE int emojiCategoryStartIndex(const QString &category) const;
    Q_INVOKABLE void moveEmojiRow(int rowDelta);
    QVariantList frequentEmojis() const;
    bool bookmarksScanning() const { return m_bookmarksScanning; }
    int bookmarkCount() const { return static_cast<int>(m_bookmarks.size()); }
    bool filesScanning() const { return m_filesScanning; }
    int fileCount() const { return m_fileIndex.count(); }
    int usageItemCount() const;
    QStringList effectiveFileRoots() const;
    QStringList fileSearchRoots() const { return m_settings->settings().fileSearchRoots; }
    QVariantList bookmarkSources() const { return m_bookmarkSourcesVariant; }
    QStringList customBookmarkPaths() const { return m_settings->settings().customBookmarkPaths; }
    QString prefixError() const { return m_prefixError; }
    QString settingsSaveError() const { return m_settingsSaveError; }
    QString settingsConfigPath() const;

    bool calculatorEnabled() const { return m_settings->settings().calculatorEnabled; }
    void setCalculatorEnabled(bool on);
    bool fileSearchEnabled() const { return m_settings->settings().fileSearchEnabled; }
    void setFileSearchEnabled(bool on);
    bool filePreviewEnabled() const { return m_settings && m_settings->settings().filePreviewEnabled; }
    void setFilePreviewEnabled(bool on);
    QVariantMap preview() const;
    QQuickImageProvider *createFilePreviewImageProvider();
    QString filePrefix() const { return m_settings->settings().filePrefix; }
    void setFilePrefix(const QString &prefix);
    bool includeFilesInGlobalSearch() const { return m_settings->settings().includeFilesInGlobalSearch; }
    void setIncludeFilesInGlobalSearch(bool on);
    bool clipboardEnabled() const { return m_settings->settings().clipboardEnabled; }
    bool clipboardLoading() const { return m_clipboardLoading; }
    void setClipboardEnabled(bool on);
    QString clipboardPrefix() const { return m_settings->settings().clipboardPrefix; }
    void setClipboardPrefix(const QString &prefix);
    bool emojiEnabled() const { return m_settings->settings().emojiEnabled; }
    void setEmojiEnabled(bool on);
    QString emojiPrefix() const { return m_settings->settings().emojiPrefix; }
    void setEmojiPrefix(const QString &prefix);
    bool googleSearchEnabled() const { return m_settings->settings().googleSearchEnabled; }
    void setGoogleSearchEnabled(bool on);
    QString googleSearchPrefix() const { return m_settings->settings().googleSearchPrefix; }
    void setGoogleSearchPrefix(const QString &prefix);
    bool googleSuggestionsEnabled() const { return m_settings->settings().googleSuggestionsEnabled; }
    void setGoogleSuggestionsEnabled(bool on);
    bool adaptiveRankingEnabled() const { return m_settings->settings().adaptiveRankingEnabled; }
    void setAdaptiveRankingEnabled(bool on);

    bool bookmarksEnabled() const { return m_settings->settings().bookmarksEnabled; }
    void setBookmarksEnabled(bool on);
    QString bookmarkPrefix() const { return m_settings->settings().bookmarkPrefix; }
    void setBookmarkPrefix(const QString &prefix);
    bool includeBookmarksInGlobalSearch() const { return m_settings->settings().includeBookmarksInGlobalSearch; }
    void setIncludeBookmarksInGlobalSearch(bool on);
    bool openBookmarksInSourceBrowser() const { return m_settings->settings().openBookmarksInSourceBrowser; }
    void setOpenBookmarksInSourceBrowser(bool on);
    QString themeId() const { return m_settings->settings().themeId; }
    void setThemeId(const QString &id);
    QString appearanceMode() const { return m_settings->settings().appearanceMode; }
    void setAppearanceMode(const QString &mode);
    QString surfaceMode() const { return m_settings->settings().surfaceMode; }
    void setSurfaceMode(const QString &mode);
    int cornerRadiusOverride() const { return m_settings->settings().cornerRadiusOverride; }
    void setCornerRadiusOverride(int r);
    bool compactRows() const { return m_settings->settings().compactRows; }
    void setCompactRows(bool on);
    bool showIcons() const { return m_settings->settings().showIcons; }
    void setShowIcons(bool on);
    bool showSectionHeaders() const { return m_settings->settings().showSectionHeaders; }
    void setShowSectionHeaders(bool on);
    bool showFooterStrip() const { return m_settings->settings().showFooterStrip; }
    void setShowFooterStrip(bool on);
    bool showApps() const { return m_settings->settings().showApps; }
    void setShowApps(bool on);
    bool showWindows() const { return m_settings->settings().showWindows; }
    void setShowWindows(bool on);
    bool showSystemControls() const { return m_settings->settings().showSystemControls; }
    void setShowSystemControls(bool on);
    int maxVisibleResults() const { return m_settings->settings().maxVisibleResults; }
    void setMaxVisibleResults(int n);
    bool closeOnBlur() const { return m_settings->settings().closeOnBlur; }
    void setCloseOnBlur(bool on);
    bool clearQueryOnOpen() const { return m_settings->settings().clearQueryOnOpen; }
    void setClearQueryOnOpen(bool on);
    bool restoreFocusOnCancel() const { return m_settings->settings().restoreFocusOnCancel; }
    void setRestoreFocusOnCancel(bool on);

    int selectedIndex() const { return m_selected; }
    void setSelectedIndex(int idx);
    int actionSelectedIndex() const { return m_actionSelected; }
    void setActionSelectedIndex(int idx);

    QVariantList results() const { return m_resultsVariant; }
    QVariantList currentActions() const { return m_actionsVariant; }
    int resultCount() const { return m_filtered.size(); }
    int actionCount() const { return m_filteredActions.size(); }

    QString selectedEntryId() const;
    QString selectedEntryTitle() const;
    QString selectedEntryKind() const;
    QString selectedEntryVerb() const;
    QString selectedEntryIcon() const;
    QString selectedEntryIconName() const;
    QString selectedEntryIconUrl() const;
    QString selectedEntryWorkspace() const;
    QString lastStatus() const { return m_lastStatus; }
    QString lastOutcome() const { return m_lastOutcome; }
    QString statusBanner() const { return m_statusBanner; }
    QString emptyMessage() const;
    bool nightLightOn() const { return m_nightLightOn; }
    bool liveMode() const { return m_mode == Mode::Live; }
    bool windowsAvailable() const;
    QString backendName() const { return m_backendName; }
    bool layerShell() const { return m_layerShell; }
    void setLayerShell(bool on);
    bool panelVisible() const { return m_panelVisible; }
    void setPanelVisible(bool on);

    HyprlandAdapter *hyprland() const { return m_hyprland; }
    WorktreeStore *worktreeStore() const { return m_worktrees; }
    OmarchyControls *omarchyControls() const { return m_controls; }
    UsageStore *usageStore() const { return m_usage; }

    void setDesktopApps(const QVector<DesktopApp> &apps);
    void reloadDesktopApps();
    void refreshLiveState();
    void rebuildEntries(bool preserveSelection = true);
    void setLaunchDisabledForTest(bool disabled) { m_launchDisabledForTest = disabled; }
    void setWorktreeConfigPathForTest(const QString &path);
    void setSettingsConfigPathForTest(const QString &path);
    void setDesktopConfigDirForTest(const QString &dir);
    void setUsageStatePathForTest(const QString &path);
    void setClipboardHistoryPathForTest(const QString &path);
    void setFileIndexSnapshotForTest(const FileIndexSnapshot &snap);
    void setBookmarkSearchRootsForTest(const QHash<QString, QStringList> &roots);
    void setGoogleSuggestEndpointForTest(const QUrl &url, int debounceMs = 0);
    void setSyncBookmarksForTest(bool sync) { m_syncBookmarksForTest = sync; }
    void setOpenUrlDisabledForTest(bool disabled) { m_openUrlDisabledForTest = disabled; }
    void setFilePreviewDebounceMsForTest(int ms);
    void setFilePreviewWorkerDelayMsForTest(int ms);
    int filePreviewCacheImageBytesForTest() const;
    int filePreviewCacheTextCharsForTest() const;
    int filePreviewCacheEntriesForTest() const;
    int filePreviewWorkerRunsForTest() const;
    void rescanBookmarksSync();
    void rescanFilesSync();
    void clearSensitiveCaches();
    QString lastOpenedUrl() const { return m_lastOpenedUrl; }
    QString lastOpenedBrowserId() const { return m_lastOpenedBrowserId; }
    QStringList googleSuggestionsForTest() const { return m_googleSuggestions; }
    int launchedAppCount() const { return m_launchedAppCount; }
    QString lastLaunchedAppId() const { return m_lastLaunchedAppId; }

    bool registerWorktree(const QString &path, const QString &name = {}, QString *errorOut = nullptr);
    bool linkWorktreeWindow(const QString &path,
                            const QString &role,
                            const QString &windowAddress,
                            QString *errorOut = nullptr);
    bool unlinkWorktreeWindow(const QString &path, const QString &role);

    QString statsLine() const;
    int openCount() const { return m_openCount; }
    int hideCount() const { return m_hideCount; }
    int keyCount() const { return m_keyCount; }
    static quint64 percentileUs(const QVector<quint64> &samples, int pct);

    Q_INVOKABLE void moveSelection(int delta);
    Q_INVOKABLE void openActions();
    Q_INVOKABLE void closeActions();
    Q_INVOKABLE void toggleActions();
    Q_INVOKABLE void openSettings();
    Q_INVOKABLE void closeSettings();
    Q_INVOKABLE void toggleSettings();
    Q_INVOKABLE void openOnboarding();
    Q_INVOKABLE void finishOnboarding();
    Q_INVOKABLE void dismissOnboarding();
    Q_INVOKABLE void noteShortcutActivated();
    Q_INVOKABLE void setBrowserEnabled(const QString &browserId, bool enabled);
    Q_INVOKABLE QString customBookmarkPathError(const QString &path) const;
    Q_INVOKABLE bool addCustomBookmarkPath(const QString &path);
    Q_INVOKABLE void removeCustomBookmarkPath(const QString &path);
    Q_INVOKABLE QString fileSearchRootError(const QString &path) const;
    Q_INVOKABLE bool addFileSearchRoot(const QString &path);
    Q_INVOKABLE void removeFileSearchRoot(const QString &path);
    Q_INVOKABLE void rescanFiles();
    Q_INVOKABLE void rescanBookmarks();
    Q_INVOKABLE void resetUsageHistory();
    Q_INVOKABLE void resetSettings();
    Q_INVOKABLE void resetAppearance();
    Q_INVOKABLE void enterBookmarkMode();
    Q_INVOKABLE void enterFileMode();
    Q_INVOKABLE void toggleFilePreview();
    Q_INVOKABLE void setFilePreviewPaneAvailable(bool available);
    Q_INVOKABLE void enterClipboardMode();
    Q_INVOKABLE void enterEmojiMode();
    Q_INVOKABLE void enterGoogleMode();
    Q_INVOKABLE void selectEmojiCategory(const QString &category);
    Q_INVOKABLE void clearActiveQuery();
    Q_INVOKABLE void backspaceWord();
    Q_INVOKABLE void appendNormalizedText(const QString &text);
    Q_INVOKABLE void pasteClipboard();
    Q_INVOKABLE QString normalizedClipboardText() const;
    Q_INVOKABLE void activate();
    Q_INVOKABLE void cancelPendingFileDrag() { ++m_fileDragToken; }
    Q_INVOKABLE void requestFileDrag(int index, const QString &id, quint64 generation);
    Q_INVOKABLE void activateIndex(int idx);
    Q_INVOKABLE bool triggerActionShortcut(const QString &key);
    Q_INVOKABLE void pressEscape();
    Q_INVOKABLE void resetForOpen();
    Q_INVOKABLE void markKeyEventStart();
    Q_INVOKABLE void recordOpenLatencyUs(quint64 us);
    Q_INVOKABLE void recordHide();
    Q_INVOKABLE void recordFrameRendered();

signals:
    void queryChanged();
    void actionQueryChanged();
    void actionsOpenChanged();
    void settingsOpenChanged();
    void onboardingOpenChanged();
    void onboardingShortcutTriggered();
    void reducedMotionChanged();
    void settingsChanged();
    void prefixErrorChanged();
    void settingsSaveErrorChanged();
    void clipboardLoadingChanged();
    void bookmarksChanged();
    void filesChanged();
    void usageChanged();
    void themeSettingChanged(const QString &themeId);
    void appearanceSettingChanged(const QString &mode);
    void surfaceSettingChanged(const QString &mode);
    void cornerRadiusSettingChanged(int r);
    void closeOnBlurChanged(bool enabled);
    void selectionChanged();
    void emojiCategoryChanged();
    void emojiCategoryJumpRequested(const QString &category);
    void resultsChanged();
    void actionsChanged();
    void previewChanged();
    void statusChanged();
    void panelVisibleChanged();
    void fileDragRequested(const QUrl &url);
    void dismissRequested();
    void executed(const QString &outcome);

private:
    QVector<Entry> sampleEntries() const;
    static int scoreText(const QString &title, const QString &subtitle, const QString &keywords, const QString &queryLower);
    static int scoreFuzzy(const QString &textLower, const QString &tok);
    int scoreEntry(const Entry &e, const QString &queryLower) const;
    static QString popLastWord(const QString &s);
    static QString shortenPath(const QString &path);
    static QString entryIcon(const Entry &e);
    static QString actionIcon(const QString &actionId);
    static QString entryIconName(const Entry &e);
    static QString actionIconName(const QString &actionId);
    static QString kindDisplayLabel(const QString &kind);
    static QString groupDisplayLabel(const QString &kind);
    static void splitDisplayTitle(const Entry &e, QString *primaryOut, QString *tagOut);
    static QString compactDetail(const Entry &e);

    void recomputeFilter(bool preserveSelection = false,
                         const QString &prevIdOverride = {},
                         bool allowGoogleRequest = true);
    void recomputeActions();
    void syncPreviewSelection();
    const Entry *entryAt(int idx) const;
    int totalEntryCount() const;
    void rebuildBookmarkSourcesVariant();
    void rebuildMergedBookmarksFromMemory();
    void applyBookmarkScanResult(const BrowserBookmarkResult &res, quint64 gen);
    void updateBookmarkWatcher(const QStringList &paths);
    QString verifiedExecutableForBrowser(const QString &browserId) const;
    bool extractBookmarkQuery(const QString &rawQuery, QString *subQueryOut) const;
    bool extractPrefixQuery(const QString &rawQuery, const QString &prefix, QString *subQueryOut) const;
    bool applyPrefixSetting(LauncherSettings::PrefixSource source, const QString &prefix);
    void setPrefixError(const QString &error);
    static bool extractPrefixQueryPreserveCase(const QString &rawQuery,
                                               const QString &prefix,
                                               QString *subQueryOut);
    Entry makeBookmarkEntry(const BookmarkEntry &bm) const;
    Entry makeFileEntry(const FileHit &hit) const;
    Entry makeClipboardEntry(const ClipboardItem &item) const;
    void applyFileIndexResult(FileIndexSnapshot snap, quint64 gen);
    void ensureClipboardLoaded();
    void applyClipboardLoadResult(QVector<ClipboardItem> items, const QString &error, quint64 gen);
    void clearClipboardMemory();
    void recordUsageIfEligible(const Entry &entry);
    void setSettingsSaveError(const QString &error);
    bool persistSettings();
    bool saveAndNotifySettings(bool rebuild = false, bool rescan = false);
    void toggleSampleNightLight();
    bool executeAction(const Entry &entry, const ItemAction &action, bool isPrimary);
    bool launchDesktopAppById(const QString &appId, QString *errorOut);
    bool launchDesktopAppActionById(const QString &appId, const QString &actionId, QString *errorOut);
    bool openFolder(const QString &path, QString *errorOut = nullptr);
    void setStatusBanner(const QString &msg);
    void pollLockState();
    void completeOnboarding();

    Mode m_mode = Mode::Sample;
    HyprlandAdapter *m_hyprland = nullptr;
    DesktopIntegration *m_desktop = nullptr;
    WorktreeStore *m_worktrees = nullptr;
    OmarchyControls *m_controls = nullptr;
    SettingsStore *m_settings = nullptr;
    UsageStore *m_usage = nullptr;
    QVector<DesktopApp> m_apps;
    QVector<BrowserBookmarkSource> m_bookmarkSources;
    QVariantList m_bookmarkSourcesVariant;
    QHash<QString, QVector<BookmarkEntry>> m_rawBookmarksByBrowser;
    BookmarkFileCache m_bookmarkCache;
    QVector<BookmarkEntry> m_bookmarks;
    QVector<Entry> m_bookmarkEntries;
    QHash<QString, QStringList> m_bookmarkRootsOverride;
    QFileSystemWatcher *m_bookmarkWatcher = nullptr;
    QTimer *m_bookmarkWatchTimer = nullptr;
    QTimer *m_lockPollTimer = nullptr;
    std::atomic<quint64> m_bookmarkScanGen{0};
    bool m_bookmarksScanning = false;
    bool m_syncBookmarksForTest = false;
    bool m_bookmarkMode = false;

    FileIndexSnapshot m_fileIndex;
    // Shared so background file-index workers can safely observe cancellation even
    // if Backend is destroyed while a large scan is still in flight.
    std::shared_ptr<std::atomic<quint64>> m_fileScanGen =
        std::make_shared<std::atomic<quint64>>(0);
    bool m_filesScanning = false;
    bool m_fileMode = false;

    QString m_clipboardPathOverride;
    QVector<ClipboardItem> m_clipboardItems;
    bool m_clipboardLoaded = false;
    bool m_clipboardLoading = false;
    quint64 m_clipboardLoadGen = 0;
    bool m_clipboardMode = false;
    bool m_emojiMode = false;
    bool m_emojiSearchActive = false;
    QString m_emojiCategory = QStringLiteral("Smileys");
    QVariantList m_emojiSections;

    FilePreviewService *m_preview = nullptr;
    bool m_previewPaneAvailable = true;

    GoogleSearchClient *m_googleClient = nullptr;
    bool m_googleMode = false;
    QString m_googleQuery;
    QString m_googleSuggestionsQuery;
    QStringList m_googleSuggestions;

    QVector<Entry> m_transientEntries;
    QVector<Entry> m_entries;
    QVector<int> m_filtered;
    QVector<int> m_filteredActions;
    QVariantList m_resultsVariant;
    QVariantList m_actionsVariant;

    QString m_query;
    QString m_actionQuery;
    quint64 m_queryGen = 0;
    bool m_userMovedSelection = false;
    bool m_actionsOpen = false;
    bool m_settingsOpen = false;
    bool m_onboardingOpen = false;
    bool m_reducedMotion = false;
    int m_selected = 0;
    int m_actionSelected = 0;
    QString m_lastStatus;
    QString m_prefixError;
    QString m_settingsSaveError;
    QString m_lastOutcome;
    QString m_statusBanner;
    bool m_nightLightOn = false;
    QString m_backendName;
    bool m_layerShell = false;
    quint64 m_fileDragToken = 0;
    bool m_panelVisible = false;

    bool m_launchDisabledForTest = false;
    bool m_openUrlDisabledForTest = false;
    QString m_lastOpenedUrl;
    QString m_lastOpenedBrowserId;
    int m_launchedAppCount = 0;
    QString m_lastLaunchedAppId;

    int m_openCount = 0;
    int m_hideCount = 0;
    int m_keyCount = 0;
    quint64 m_lastOpenUs = 0;
    quint64 m_maxOpenUs = 0;
    quint64 m_lastKeyUs = 0;
    quint64 m_maxKeyUs = 0;
    qint64 m_pendingKeyStartNs = 0;
    QVector<quint64> m_openSamplesUs;
    QVector<quint64> m_keySamplesUs;
};

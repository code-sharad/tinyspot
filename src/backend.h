#pragma once

#include "models.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <cstdint>

class HyprlandAdapter;
class OmarchyControls;
class WorktreeStore;

class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QString actionQuery READ actionQuery WRITE setActionQuery NOTIFY actionQueryChanged)
    Q_PROPERTY(bool actionsOpen READ actionsOpen NOTIFY actionsOpenChanged)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE setSelectedIndex NOTIFY selectionChanged)
    Q_PROPERTY(int actionSelectedIndex READ actionSelectedIndex WRITE setActionSelectedIndex NOTIFY selectionChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QVariantList currentActions READ currentActions NOTIFY actionsChanged)
    Q_PROPERTY(QString selectedEntryId READ selectedEntryId NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryTitle READ selectedEntryTitle NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryKind READ selectedEntryKind NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryVerb READ selectedEntryVerb NOTIFY selectionChanged)
    Q_PROPERTY(QString selectedEntryIcon READ selectedEntryIcon NOTIFY selectionChanged)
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

    void setDesktopApps(const QVector<DesktopApp> &apps);
    void reloadDesktopApps();
    void refreshLiveState();
    void rebuildEntries(bool preserveSelection = true);
    void setLaunchDisabledForTest(bool disabled) { m_launchDisabledForTest = disabled; }
    void setWorktreeConfigPathForTest(const QString &path);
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
    Q_INVOKABLE void clearActiveQuery();
    Q_INVOKABLE void backspaceWord();
    Q_INVOKABLE void appendNormalizedText(const QString &text);
    Q_INVOKABLE void pasteClipboard();
    Q_INVOKABLE void activate();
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
    void selectionChanged();
    void resultsChanged();
    void actionsChanged();
    void statusChanged();
    void panelVisibleChanged();
    void dismissRequested();
    void executed(const QString &outcome);

private:
    static QVector<Entry> sampleEntries();
    static int scoreText(const QString &title, const QString &subtitle, const QString &keywords, const QString &queryLower);
    static int scoreEntry(const Entry &e, const QString &queryLower);
    static QString popLastWord(const QString &s);
    static QString shortenPath(const QString &path);
    static QString entryIcon(const Entry &e);
    static QString actionIcon(const QString &actionId);
    static QString kindDisplayLabel(const QString &kind);
    static QString groupDisplayLabel(const QString &kind);
    static void splitDisplayTitle(const Entry &e, QString *primaryOut, QString *tagOut);
    static QString compactDetail(const Entry &e);

    void recomputeFilter(bool preserveSelection = false, const QString &prevIdOverride = {});
    void recomputeActions();
    void toggleSampleNightLight();
    bool executeAction(const Entry &entry, const ItemAction &action, bool isPrimary);
    bool launchDesktopAppById(const QString &appId, QString *errorOut);
    void openFolder(const QString &path);
    void setStatusBanner(const QString &msg);

    Mode m_mode = Mode::Sample;
    HyprlandAdapter *m_hyprland = nullptr;
    WorktreeStore *m_worktrees = nullptr;
    OmarchyControls *m_controls = nullptr;
    QVector<DesktopApp> m_apps;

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
    int m_selected = 0;
    int m_actionSelected = 0;
    QString m_lastStatus;
    QString m_lastOutcome;
    QString m_statusBanner;
    bool m_nightLightOn = false;
    QString m_backendName;
    bool m_layerShell = false;
    bool m_panelVisible = false;

    bool m_launchDisabledForTest = false;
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

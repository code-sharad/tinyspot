#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVector>
#include <cstdint>

struct ItemAction {
    QString id;
    QString title;
    QString detail;
    QString shortcut;
};

struct Entry {
    QString id;
    QString kind;
    QString badge;
    QString title;
    QString subtitle;
    QString verb;
    QString keywords;
    QVector<ItemAction> actions;
};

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
    Q_PROPERTY(QString lastStatus READ lastStatus NOTIFY statusChanged)
    Q_PROPERTY(QString lastOutcome READ lastOutcome NOTIFY statusChanged)
    Q_PROPERTY(bool nightLightOn READ nightLightOn NOTIFY resultsChanged)
    Q_PROPERTY(QString backendName READ backendName CONSTANT)
    Q_PROPERTY(bool layerShell READ layerShell WRITE setLayerShell NOTIFY statusChanged)
    Q_PROPERTY(bool panelVisible READ panelVisible WRITE setPanelVisible NOTIFY panelVisibleChanged)
    Q_PROPERTY(QString statsLine READ statsLine NOTIFY statusChanged)
    Q_PROPERTY(int resultCount READ resultCount NOTIFY resultsChanged)
    Q_PROPERTY(int actionCount READ actionCount NOTIFY actionsChanged)

public:
    explicit Backend(const QString &backendName = QStringLiteral("software"), QObject *parent = nullptr);

    QString query() const { return m_query; }
    void setQuery(const QString &q);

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
    QString lastStatus() const { return m_lastStatus; }
    QString lastOutcome() const { return m_lastOutcome; }
    bool nightLightOn() const { return m_nightLightOn; }
    QString backendName() const { return m_backendName; }
    bool layerShell() const { return m_layerShell; }
    void setLayerShell(bool on);
    bool panelVisible() const { return m_panelVisible; }
    void setPanelVisible(bool on);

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
    static QString popLastWord(const QString &s);

    void recomputeFilter();
    void recomputeActions();
    void toggleNightLight();

    QVector<Entry> m_entries;
    QVector<int> m_filtered;
    QVector<int> m_filteredActions;
    QVariantList m_resultsVariant;
    QVariantList m_actionsVariant;

    QString m_query;
    QString m_actionQuery;
    bool m_actionsOpen = false;
    int m_selected = 0;
    int m_actionSelected = 0;
    QString m_lastStatus;
    QString m_lastOutcome;
    bool m_nightLightOn = false;
    QString m_backendName;
    bool m_layerShell = false;
    bool m_panelVisible = false;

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

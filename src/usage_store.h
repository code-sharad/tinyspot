#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>

struct UsageRecord {
    int count = 0;
    qint64 lastUsedSec = 0;
    QHash<QString, int> queryHits; // normalized short query -> hit count (max 4 per item)
};

class UsageStore : public QObject {
    Q_OBJECT

public:
    static constexpr int kMaxItems = 256;
    static constexpr int kMaxQueriesPerItem = 4;
    static constexpr qint64 kMaxFileBytes = 128 * 1024;
    static constexpr double kHalfLifeDays = 14.0;

    explicit UsageStore(const QString &statePath = {}, QObject *parent = nullptr);
    ~UsageStore() override;

    static QString defaultStatePath();

    QString statePath() const { return m_statePath; }
    int itemCount() const { return static_cast<int>(m_records.size()); }

    bool load(QString *errorOut = nullptr);
    bool saveNow(QString *errorOut = nullptr) const;
    void reset();

    // Records an activation of an opaque entry ID. Never pass clipboard contents or raw secrets.
    void recordActivation(const QString &opaqueId,
                          const QString &queryLower = {},
                          qint64 nowSec = 0);

    // Returns a bounded adaptive ranking boost (0..220) combining frecency decay
    // and exact/prefix query affinity.
    int scoreBoost(const QString &opaqueId,
                   const QString &queryLower = {},
                   qint64 nowSec = 0) const;

    // Optional toggle to stop persisting in tests without disk writes.
    void setAutoSaveEnabled(bool on) { m_autoSave = on; }

private:
    static bool isSafeOpaqueId(const QString &id);
    static QString normalizeQueryKey(const QString &queryLower);
    void pruneIfNeeded(qint64 nowSec);
    void scheduleSave();

    QString m_statePath;
    QHash<QString, UsageRecord> m_records;
    QTimer m_saveTimer;
    bool m_dirty = false;
    bool m_autoSave = true;
};

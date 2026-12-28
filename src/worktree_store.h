#pragma once

#include "models.h"

#include <QString>
#include <QStringList>
#include <QVector>

class WorktreeStore {
public:
    explicit WorktreeStore(const QString &configPath = {});

    static QString defaultConfigPath();
    static QString canonicalizePath(const QString &path);
    static QString detectGitBranch(const QString &worktreePath);

    QString configPath() const { return m_configPath; }
    const QVector<WorktreeEntry> &entries() const { return m_entries; }
    int indexOfPath(const QString &path) const;

    bool load(QString *errorOut = nullptr);
    bool save(QString *errorOut = nullptr) const;

    bool upsertWorktree(const QString &path,
                        const QString &name = {},
                        const QString &repoName = {},
                        QString *errorOut = nullptr);
    bool removeWorktree(const QString &path);

    // role must be "editor" or "terminal". Links are session-only (never saved to disk).
    bool linkWindow(const QString &path,
                    const QString &role,
                    const QString &windowAddress,
                    QString *errorOut = nullptr);
    bool unlinkWindow(const QString &path, const QString &role);

    // Clears any editor/terminal window links absent from liveWindows.
    // Returns human-readable descriptions of pruned stale associations.
    QStringList pruneStaleLinks(const QVector<HyprlandWindow> &liveWindows);
    void refreshBranches();
    void restoreEntries(const QVector<WorktreeEntry> &entries);
    void setEntriesForTest(const QVector<WorktreeEntry> &entries);

private:
    QString m_configPath;
    QVector<WorktreeEntry> m_entries;
};

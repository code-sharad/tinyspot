#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>

struct FileHit {
    QString fullPath;
    QString name;
    QString dirDisplay; // shortened parent dir (e.g. "~/Documents/Finance")
    bool isDir = false;
    int score = 0;
};

struct FileArenaEntry {
    quint32 pathOffset = 0;
    quint16 pathLen = 0;
    quint16 nameOffset = 0; // offset from pathOffset
    quint8 rootIndex = 0;
    quint8 isDir = 0;
    quint16 depth = 0;
};

class FileIndexSnapshot {
public:
    QStringList roots;
    QByteArray pathArena;        // UTF-8 relative paths (from root) separated with '\0'
    QByteArray lowerNameArena;   // lowercased basenames aligned via nameOffset/nameLen
    QVector<FileArenaEntry> entries;
    bool truncated = false;

    int count() const { return static_cast<int>(entries.size()); }
    QString fullPathAt(int idx) const;
    QString nameAt(int idx) const;
    QString parentDirAt(int idx) const;
};

class FileIndex {
public:
    static constexpr int kDefaultMaxEntries = 100000;
    static constexpr int kMaxDepth = 16;

    static QStringList defaultRoots();
    static QStringList defaultExcludedNames();
    static bool isExcludedName(const QString &name);

    // Pure synchronous builder suitable for QThreadPool workers.
    // Never follows symlinks outside selected roots.
    static FileIndexSnapshot build(const QStringList &roots,
                                   int maxEntries = kDefaultMaxEntries,
                                   const std::atomic<quint64> *cancelGen = nullptr,
                                   quint64 expectedGen = 0);

    // Fast allocation-light search over the compact UTF-8 arena.
    static QVector<FileHit> search(const FileIndexSnapshot &snap,
                                   const QString &query,
                                   int maxResults = 30);
};

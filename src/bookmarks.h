#pragma once

#include "models.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

struct CachedBookmarkFile {
    qint64 mtimeMs = 0;
    qint64 size = 0;
    qint64 walMtimeMs = 0;
    qint64 walSize = 0;
    QVector<BookmarkEntry> entries;
};

using BookmarkFileCache = QHash<QString, CachedBookmarkFile>;

struct BrowserBookmarkResult {
    QVector<BrowserBookmarkSource> sources;   // all discovered/present sources (enabled & disabled)
    QVector<BookmarkEntry> bookmarks;         // deduplicated & frecency-sorted bookmarks from enabled sources
    QHash<QString, QVector<BookmarkEntry>> rawByBrowser; // per-browser parsed entries (for instant toggle!)
    BookmarkFileCache cache;                  // updated file cache
    QStringList watchedFiles;                 // canonical bookmark files + parent dirs for live watching
};

class BookmarksImporter {
public:
    static constexpr int kMaxBookmarksPerFile = 5000;
    static constexpr int kMaxJsonDepth = 32;
    static constexpr qint64 kMaxJsonBytes = 32 * 1024 * 1024;
    static constexpr qint64 kMaxSqliteBytes = 128 * 1024 * 1024;

    static QString browserDisplayName(const QString &browserId);
    static QString browserShortName(const QString &browserId);

    static bool isSafeHttpUrl(const QString &url);
    static QString normalizeCanonicalUrl(const QString &url);
    static QString formatDisplayUrl(const QString &url);
    static QString stableBookmarkId(const QString &canonicalUrl);

    // Pure parsers (also directly testable without touching real browser profiles).
    static bool parseChromiumBookmarksJson(const QByteArray &json,
                                           const QString &browserId,
                                           const QString &browserName,
                                           QVector<BookmarkEntry> *out,
                                           QString *errorOut = nullptr,
                                           int maxEntries = kMaxBookmarksPerFile);

    static bool readGeckoPlacesSqlite(const QString &sqlitePath,
                                      const QString &browserId,
                                      const QString &browserName,
                                      QVector<BookmarkEntry> *out,
                                      QString *errorOut = nullptr,
                                      int maxEntries = kMaxBookmarksPerFile);

    // Cross-browser deduplication & frecency/recency sorting.
    static QVector<BookmarkEntry> mergeAndSort(const QVector<BookmarkEntry> &allEntries,
                                               const QHash<QString, QString> &iconUrlByBrowserId = {});

    // Auto-discovers installed/present Chromium & Gecko browsers across the OS (plus custom paths),
    // cross-references DesktopApps for real icons and launch binaries, and parses only enabled sources
    // while reusing unchanged entries from previousCache.
    // When rootsOverride is non-empty, only those roots are scanned (used by unit tests).
    static BrowserBookmarkResult scan(const QStringList &disabledBrowserIds,
                                      const QStringList &customPaths = {},
                                      const QVector<DesktopApp> &desktopApps = {},
                                      const BookmarkFileCache &previousCache = {},
                                      const QHash<QString, QStringList> &rootsOverride = {});

    // Safely opens a validated http/https URL using xdg-open or a verified browser binary.
    static bool openUrl(const QString &url,
                        const QString &preferredBrowserId = {},
                        const QString &verifiedExecutable = {},
                        QString *errorOut = nullptr);
};

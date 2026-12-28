#pragma once

#include "models.h"

#include <QHash>
#include <QString>
#include <QStringList>
#include <QVector>

struct BrowserBookmarkResult {
    QVector<BrowserBookmarkSource> sources;
    QVector<BookmarkEntry> bookmarks;
};

class BookmarksImporter {
public:
    static constexpr int kMaxBookmarksPerBrowser = 5000;
    static constexpr int kMaxJsonDepth = 32;
    static constexpr qint64 kMaxJsonBytes = 32 * 1024 * 1024;
    static constexpr qint64 kMaxSqliteBytes = 128 * 1024 * 1024;

    // Map of browserId -> candidate base directories containing profiles.
    // Defaults cover standard Linux XDG, dotdir, and Flatpak install paths.
    static QHash<QString, QStringList> defaultSearchRoots();

    static QString browserDisplayName(const QString &browserId);
    static QString browserShortName(const QString &browserId);
    static QString browserFamily(const QString &browserId); // "chromium" or "gecko"

    static bool isSafeHttpUrl(const QString &url);
    static QString formatDisplayUrl(const QString &url);
    static QString stableBookmarkId(const QString &browserId, const QString &url, const QString &title);

    // Pure parsers (also directly testable without touching real browser profiles).
    static bool parseChromiumBookmarksJson(const QByteArray &json,
                                           const QString &browserId,
                                           QVector<BookmarkEntry> *out,
                                           QString *errorOut = nullptr,
                                           int maxEntries = kMaxBookmarksPerBrowser);

    static bool readGeckoPlacesSqlite(const QString &sqlitePath,
                                      const QString &browserId,
                                      QVector<BookmarkEntry> *out,
                                      QString *errorOut = nullptr,
                                      int maxEntries = kMaxBookmarksPerBrowser);

    // Discovers all supported browser sources and loads bookmarks for enabled browsers.
    static BrowserBookmarkResult scan(const QStringList &enabledBrowserIds,
                                      const QHash<QString, QStringList> &rootsOverride = {});

    // Safely opens a validated http/https URL using xdg-open or an allowlisted browser binary.
    static bool openUrl(const QString &url,
                        const QString &preferredBrowserId = {},
                        QString *errorOut = nullptr);
};

#include "bookmarks.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <sqlite3.h>

namespace {

struct BrowserMeta {
    const char *id;
    const char *displayName;
    const char *shortName;
    const char *family;
};

constexpr BrowserMeta kSupportedBrowsers[] = {
    {"brave", "Brave Browser", "Brave", "chromium"},
    {"brave-origin", "Brave Origin", "Brave Origin", "chromium"},
    {"chrome", "Google Chrome", "Chrome", "chromium"},
    {"chromium", "Chromium", "Chromium", "chromium"},
    {"firefox", "Firefox", "Firefox", "gecko"},
    {"zen", "Zen Browser", "Zen", "gecko"},
};

const BrowserMeta *findMeta(const QString &browserId) {
    for (const BrowserMeta &m : kSupportedBrowsers) {
        if (browserId == QLatin1String(m.id))
            return &m;
    }
    return nullptr;
}

QString normalizeGeckoRootFolder(const QString &raw) {
    const QString t = raw.trimmed();
    if (t.isEmpty())
        return {};
    if (t.compare(QLatin1String("toolbar"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Toolbar");
    if (t.compare(QLatin1String("menu"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Menu");
    if (t.compare(QLatin1String("unfiled"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Other");
    if (t.compare(QLatin1String("mobile"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Mobile");
    if (t.compare(QLatin1String("tags"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Tags");
    return t;
}

QString cleanFolderPath(const QString &folder) {
    if (folder.isEmpty())
        return {};
    const QStringList parts = folder.split(QStringLiteral(" / "), Qt::SkipEmptyParts);
    QStringList cleaned;
    cleaned.reserve(parts.size());
    for (int i = 0; i < parts.size(); ++i) {
        const QString part = (i == 0) ? normalizeGeckoRootFolder(parts.at(i)) : parts.at(i).trimmed();
        if (!part.isEmpty())
            cleaned.push_back(part);
    }
    return cleaned.join(QStringLiteral(" / "));
}

void collectChromiumNode(const QJsonObject &node,
                         const QString &folderPath,
                         const QString &browserId,
                         const QString &browserName,
                         QVector<BookmarkEntry> *out,
                         QSet<QString> *seenKeys,
                         int depth,
                         int maxEntries) {
    if (depth > BookmarksImporter::kMaxJsonDepth || out->size() >= maxEntries)
        return;

    const QString type = node.value(QStringLiteral("type")).toString();
    if (type == QLatin1String("url")) {
        const QString url = node.value(QStringLiteral("url")).toString().trimmed();
        if (!BookmarksImporter::isSafeHttpUrl(url))
            return;
        QString title = node.value(QStringLiteral("name")).toString().simplified();
        if (title.isEmpty())
            title = BookmarksImporter::formatDisplayUrl(url);

        const QString dedupKey = url + QLatin1Char('\0') + title;
        if (seenKeys->contains(dedupKey))
            return;
        seenKeys->insert(dedupKey);

        BookmarkEntry entry;
        entry.id = BookmarksImporter::stableBookmarkId(browserId, url, title);
        entry.browserId = browserId;
        entry.browserName = browserName;
        entry.title = title;
        entry.url = url;
        entry.displayUrl = BookmarksImporter::formatDisplayUrl(url);
        entry.folder = folderPath;
        out->push_back(std::move(entry));
        return;
    }

    if (type == QLatin1String("folder") || node.contains(QStringLiteral("children"))) {
        const QString name = node.value(QStringLiteral("name")).toString().simplified();
        QString nextFolder = folderPath;
        if (!name.isEmpty()) {
            nextFolder = nextFolder.isEmpty() ? name : (nextFolder + QStringLiteral(" / ") + name);
        }
        const QJsonArray children = node.value(QStringLiteral("children")).toArray();
        for (const QJsonValue &child : children) {
            if (out->size() >= maxEntries)
                break;
            if (child.isObject()) {
                collectChromiumNode(child.toObject(), nextFolder, browserId, browserName,
                                    out, seenKeys, depth + 1, maxEntries);
            }
        }
    }
}

QStringList findChromiumBookmarkFiles(const QStringList &roots) {
    QStringList files;
    QSet<QString> seen;

    for (const QString &root : roots) {
        const QFileInfo rootInfo(root);
        if (!rootInfo.exists() || !rootInfo.isDir())
            continue;

        // Direct Bookmarks file inside root (useful for single-profile or test fixtures).
        const QString direct = QDir(root).filePath(QStringLiteral("Bookmarks"));
        if (QFileInfo::exists(direct) && QFileInfo(direct).isFile()) {
            const QString canon = QFileInfo(direct).canonicalFilePath();
            const QString key = canon.isEmpty() ? direct : canon;
            if (!seen.contains(key)) {
                seen.insert(key);
                files.push_back(direct);
            }
        }

        // Standard profile subdirectories: Default, Profile 1, Profile 2, ...
        const QDir dir(root);
        const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &sub : entries) {
            const QString bm = QDir(sub.absoluteFilePath()).filePath(QStringLiteral("Bookmarks"));
            const QFileInfo bmInfo(bm);
            if (!bmInfo.exists() || !bmInfo.isFile())
                continue;
            const QString canon = bmInfo.canonicalFilePath();
            const QString key = canon.isEmpty() ? bm : canon;
            if (!seen.contains(key)) {
                seen.insert(key);
                files.push_back(bm);
            }
        }
    }
    return files;
}

QStringList findGeckoProfileFiles(const QStringList &roots) {
    QStringList files;
    QSet<QString> seen;

    auto addIfValid = [&](const QString &path) {
        const QFileInfo fi(path);
        if (!fi.exists() || !fi.isFile())
            return;
        const QString canon = fi.canonicalFilePath();
        const QString key = canon.isEmpty() ? fi.absoluteFilePath() : canon;
        if (!seen.contains(key)) {
            seen.insert(key);
            files.push_back(fi.absoluteFilePath());
        }
    };

    for (const QString &root : roots) {
        const QFileInfo rootInfo(root);
        if (!rootInfo.exists() || !rootInfo.isDir())
            continue;

        const QDir dir(root);
        addIfValid(dir.filePath(QStringLiteral("places.sqlite")));

        // Parse profiles.ini when present (handles custom profile locations safely).
        const QString iniPath = dir.filePath(QStringLiteral("profiles.ini"));
        QFile ini(iniPath);
        if (ini.exists() && ini.open(QIODevice::ReadOnly | QIODevice::Text) && ini.size() <= 128 * 1024) {
            bool inProfile = false;
            bool isRelative = true;
            QString relOrAbsPath;

            auto flushProfile = [&]() {
                if (!inProfile || relOrAbsPath.isEmpty())
                    return;
                const QString profileDir = isRelative
                    ? dir.filePath(relOrAbsPath)
                    : relOrAbsPath;
                addIfValid(QDir(profileDir).filePath(QStringLiteral("places.sqlite")));
            };

            const QStringList lines = QString::fromUtf8(ini.readAll()).split(QLatin1Char('\n'));
            for (const QString &rawLine : lines) {
                const QString line = rawLine.trimmed();
                if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
                    flushProfile();
                    inProfile = line.startsWith(QLatin1String("[Profile"));
                    isRelative = true;
                    relOrAbsPath.clear();
                } else if (inProfile) {
                    if (line.startsWith(QLatin1String("IsRelative="))) {
                        isRelative = (line.mid(11).trimmed() != QLatin1String("0"));
                    } else if (line.startsWith(QLatin1String("Path="))) {
                        relOrAbsPath = line.mid(5).trimmed();
                    }
                }
            }
            flushProfile();
        }

        // Also scan direct child profile directories.
        const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QFileInfo &sub : entries) {
            addIfValid(QDir(sub.absoluteFilePath()).filePath(QStringLiteral("places.sqlite")));
        }
    }
    return files;
}

QStringList allowlistedBrowserExecutables(const QString &browserId) {
    if (browserId == QLatin1String("brave"))
        return {QStringLiteral("brave"), QStringLiteral("brave-browser")};
    if (browserId == QLatin1String("brave-origin"))
        return {QStringLiteral("brave-origin")};
    if (browserId == QLatin1String("chrome"))
        return {QStringLiteral("google-chrome-stable"), QStringLiteral("google-chrome")};
    if (browserId == QLatin1String("chromium"))
        return {QStringLiteral("chromium"), QStringLiteral("chromium-browser")};
    if (browserId == QLatin1String("firefox"))
        return {QStringLiteral("firefox")};
    if (browserId == QLatin1String("zen"))
        return {QStringLiteral("zen-browser"), QStringLiteral("zen")};
    return {};
}

bool isBrowserInstalledOnHost(const QString &browserId, const QStringList &roots) {
    for (const QString &candidate : allowlistedBrowserExecutables(browserId)) {
        if (!QStandardPaths::findExecutable(candidate).isEmpty())
            return true;
    }
    for (const QString &root : roots) {
        if (QFileInfo(root).isDir())
            return true;
    }
    return false;
}

} // namespace

QHash<QString, QStringList> BookmarksImporter::defaultSearchRoots() {
    const QString home = QDir::homePath();
    const QString xdgConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString config = xdgConfig.isEmpty() ? (home + QStringLiteral("/.config")) : xdgConfig;

    return {
        {QStringLiteral("brave"), {
            config + QStringLiteral("/BraveSoftware/Brave-Browser"),
            config + QStringLiteral("/BraveSoftware/Brave-Browser-Beta"),
            config + QStringLiteral("/BraveSoftware/Brave-Browser-Nightly"),
            home + QStringLiteral("/.var/app/com.brave.Browser/config/BraveSoftware/Brave-Browser"),
        }},
        {QStringLiteral("brave-origin"), {
            config + QStringLiteral("/BraveSoftware/Brave-Origin"),
            config + QStringLiteral("/BraveSoftware/Brave-Origin-Beta"),
            config + QStringLiteral("/BraveSoftware/Brave-Origin-Nightly"),
        }},
        {QStringLiteral("chrome"), {
            config + QStringLiteral("/google-chrome"),
            config + QStringLiteral("/google-chrome-beta"),
            config + QStringLiteral("/google-chrome-unstable"),
            home + QStringLiteral("/.var/app/com.google.Chrome/config/google-chrome"),
        }},
        {QStringLiteral("chromium"), {
            config + QStringLiteral("/chromium"),
            home + QStringLiteral("/.var/app/org.chromium.Chromium/config/chromium"),
        }},
        {QStringLiteral("firefox"), {
            home + QStringLiteral("/.mozilla/firefox"),
            config + QStringLiteral("/mozilla/firefox"),
            home + QStringLiteral("/.var/app/org.mozilla.firefox/.mozilla/firefox"),
        }},
        {QStringLiteral("zen"), {
            home + QStringLiteral("/.zen"),
            config + QStringLiteral("/zen"),
            home + QStringLiteral("/.var/app/app.zen_browser.zen/.zen"),
        }},
    };
}

QString BookmarksImporter::browserDisplayName(const QString &browserId) {
    if (const auto *m = findMeta(browserId))
        return QString::fromLatin1(m->displayName);
    return browserId;
}

QString BookmarksImporter::browserShortName(const QString &browserId) {
    if (const auto *m = findMeta(browserId))
        return QString::fromLatin1(m->shortName);
    return browserId;
}

QString BookmarksImporter::browserFamily(const QString &browserId) {
    if (const auto *m = findMeta(browserId))
        return QString::fromLatin1(m->family);
    return {};
}

bool BookmarksImporter::isSafeHttpUrl(const QString &url) {
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 4096)
        return false;
    const QUrl parsed(trimmed, QUrl::StrictMode);
    if (!parsed.isValid())
        return false;
    const QString scheme = parsed.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https"))
        return false;
    return !parsed.host().isEmpty();
}

QString BookmarksImporter::formatDisplayUrl(const QString &url) {
    const QUrl parsed(url.trimmed());
    if (!parsed.isValid())
        return url;
    QString host = parsed.host();
    if (host.startsWith(QLatin1String("www.")))
        host = host.mid(4);
    QString path = parsed.path();
    if (path == QLatin1String("/"))
        path.clear();
    QString out = host + path;
    if (out.size() > 96)
        out = out.left(93) + QStringLiteral("...");
    return out;
}

QString BookmarksImporter::stableBookmarkId(const QString &browserId,
                                            const QString &url,
                                            const QString &title) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(browserId.toUtf8());
    hash.addData(QByteArrayView("\0", 1));
    hash.addData(url.toUtf8());
    hash.addData(QByteArrayView("\0", 1));
    hash.addData(title.toUtf8());
    return QStringLiteral("bookmark:%1:%2")
        .arg(browserId, QString::fromLatin1(hash.result().toHex().left(16)));
}

bool BookmarksImporter::parseChromiumBookmarksJson(const QByteArray &json,
                                                   const QString &browserId,
                                                   QVector<BookmarkEntry> *out,
                                                   QString *errorOut,
                                                   int maxEntries) {
    if (!out)
        return false;
    if (json.size() > kMaxJsonBytes) {
        if (errorOut)
            *errorOut = QStringLiteral("Bookmark file exceeds size limit");
        return false;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid bookmark JSON");
        return false;
    }

    const QJsonObject roots = doc.object().value(QStringLiteral("roots")).toObject();
    if (roots.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Missing bookmark roots object");
        return false;
    }

    const QString bName = browserShortName(browserId);
    QSet<QString> seenKeys;
    for (const BookmarkEntry &existing : *out)
        seenKeys.insert(existing.url + QLatin1Char('\0') + existing.title);

    const QStringList rootKeys = {
        QStringLiteral("bookmark_bar"),
        QStringLiteral("other"),
        QStringLiteral("synced"),
    };
    for (const QString &rk : rootKeys) {
        if (out->size() >= maxEntries)
            break;
        const QJsonValue val = roots.value(rk);
        if (val.isObject())
            collectChromiumNode(val.toObject(), QString(), browserId, bName, out, &seenKeys, 0, maxEntries);
    }
    return true;
}

bool BookmarksImporter::readGeckoPlacesSqlite(const QString &sqlitePath,
                                              const QString &browserId,
                                              QVector<BookmarkEntry> *out,
                                              QString *errorOut,
                                              int maxEntries) {
    if (!out)
        return false;

    const QFileInfo fi(sqlitePath);
    if (!fi.exists() || !fi.isFile()) {
        if (errorOut)
            *errorOut = QStringLiteral("places.sqlite not found");
        return false;
    }
    if (fi.size() > kMaxSqliteBytes) {
        if (errorOut)
            *errorOut = QStringLiteral("places.sqlite exceeds size limit");
        return false;
    }

    // Snapshot DB (+ WAL/SHM if present) into a private temp dir so running browsers stay unlocked.
    QTemporaryDir tmpDir;
    if (!tmpDir.isValid()) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to create temporary directory for sqlite snapshot");
        return false;
    }
    QFile::setPermissions(tmpDir.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    const QString copyDb = tmpDir.filePath(QStringLiteral("places.sqlite"));
    if (!QFile::copy(sqlitePath, copyDb)) {
        if (errorOut)
            *errorOut = QStringLiteral("Could not copy places.sqlite");
        return false;
    }
    for (const QString &suffix : {QStringLiteral("-wal"), QStringLiteral("-shm")}) {
        const QString src = sqlitePath + suffix;
        if (QFileInfo::exists(src) && QFileInfo(src).size() <= kMaxSqliteBytes) {
            QFile::copy(src, copyDb + suffix);
        }
    }

    sqlite3 *db = nullptr;
    const QByteArray copyDbUtf8 = copyDb.toUtf8();
    int rc = sqlite3_open_v2(copyDbUtf8.constData(), &db, SQLITE_OPEN_READONLY, nullptr);
    if (rc != SQLITE_OK || !db) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open places.sqlite");
        if (db)
            sqlite3_close(db);
        return false;
    }

    sqlite3_busy_timeout(db, 250);

    static const char kQuery[] =
        "WITH RECURSIVE folder_path(id, path) AS ("
        "  SELECT id, COALESCE(title, '') FROM moz_bookmarks WHERE parent = 0 "
        "  UNION ALL "
        "  SELECT b.id, "
        "         CASE "
        "           WHEN b.title IS NULL OR b.title = '' THEN fp.path "
        "           WHEN fp.path = '' THEN b.title "
        "           ELSE fp.path || ' / ' || b.title "
        "         END "
        "  FROM moz_bookmarks b "
        "  JOIN folder_path fp ON b.parent = fp.id "
        "  WHERE b.type = 2"
        ") "
        "SELECT b.title, p.url, COALESCE(fp.path, '') "
        "FROM moz_bookmarks b "
        "JOIN moz_places p ON b.fk = p.id "
        "LEFT JOIN folder_path fp ON b.parent = fp.id "
        "WHERE b.type = 1 AND p.url IS NOT NULL AND p.url != '' "
        "LIMIT ?1;";

    sqlite3_stmt *stmt = nullptr;
    rc = sqlite3_prepare_v2(db, kQuery, -1, &stmt, nullptr);
    if (rc != SQLITE_OK || !stmt) {
        if (errorOut)
            *errorOut = QStringLiteral("Unexpected Firefox/Zen bookmark schema");
        sqlite3_close(db);
        return false;
    }

    const int remaining = std::max(0, maxEntries - static_cast<int>(out->size()));
    sqlite3_bind_int(stmt, 1, remaining);

    const QString bName = browserShortName(browserId);
    QSet<QString> seenKeys;
    for (const BookmarkEntry &existing : *out)
        seenKeys.insert(existing.url + QLatin1Char('\0') + existing.title);

    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW) {
        const auto *rawTitle = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 0));
        const auto *rawUrl = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 1));
        const auto *rawFolder = reinterpret_cast<const char *>(sqlite3_column_text(stmt, 2));

        const QString url = rawUrl ? QString::fromUtf8(rawUrl).trimmed() : QString();
        if (!isSafeHttpUrl(url))
            continue;

        QString title = rawTitle ? QString::fromUtf8(rawTitle).simplified() : QString();
        if (title.isEmpty())
            title = formatDisplayUrl(url);

        const QString dedupKey = url + QLatin1Char('\0') + title;
        if (seenKeys.contains(dedupKey))
            continue;
        seenKeys.insert(dedupKey);

        BookmarkEntry entry;
        entry.id = stableBookmarkId(browserId, url, title);
        entry.browserId = browserId;
        entry.browserName = bName;
        entry.title = title;
        entry.url = url;
        entry.displayUrl = formatDisplayUrl(url);
        entry.folder = rawFolder ? cleanFolderPath(QString::fromUtf8(rawFolder)) : QString();
        out->push_back(std::move(entry));
    }

    const bool stepFailed = (rc != SQLITE_DONE && rc != SQLITE_ROW);
    sqlite3_finalize(stmt);
    sqlite3_close(db);

    if (stepFailed) {
        if (errorOut)
            *errorOut = QStringLiteral("Error reading places.sqlite");
        return false;
    }
    return true;
}

BrowserBookmarkResult BookmarksImporter::scan(const QStringList &enabledBrowserIds,
                                              const QHash<QString, QStringList> &rootsOverride) {
    BrowserBookmarkResult result;
    const QHash<QString, QStringList> roots = rootsOverride.isEmpty() ? defaultSearchRoots() : rootsOverride;
    const QSet<QString> enabledSet(enabledBrowserIds.begin(), enabledBrowserIds.end());

    for (const BrowserMeta &meta : kSupportedBrowsers) {
        const QString id = QString::fromLatin1(meta.id);
        const bool isChromium = (QLatin1String(meta.family) == QLatin1String("chromium"));
        const QStringList bRoots = roots.value(id);

        BrowserBookmarkSource src;
        src.id = id;
        src.displayName = QString::fromLatin1(meta.displayName);
        src.shortName = QString::fromLatin1(meta.shortName);
        src.enabled = enabledSet.contains(id);
        src.filePaths = isChromium ? findChromiumBookmarkFiles(bRoots) : findGeckoProfileFiles(bRoots);
        src.profileCount = static_cast<int>(src.filePaths.size());
        src.detected = !src.filePaths.isEmpty();
        src.installed = rootsOverride.isEmpty()
            ? isBrowserInstalledOnHost(id, bRoots)
            : src.detected;

        if (src.enabled && src.detected) {
            QVector<BookmarkEntry> browserBookmarks;
            QString firstErr;
            for (const QString &filePath : src.filePaths) {
                if (browserBookmarks.size() >= kMaxBookmarksPerBrowser)
                    break;
                QString err;
                if (isChromium) {
                    QFile f(filePath);
                    if (!f.open(QIODevice::ReadOnly)) {
                        err = QStringLiteral("Cannot read bookmark file");
                    } else if (f.size() > kMaxJsonBytes) {
                        err = QStringLiteral("Bookmark file exceeds size limit");
                    } else {
                        parseChromiumBookmarksJson(f.readAll(), id, &browserBookmarks, &err, kMaxBookmarksPerBrowser);
                    }
                } else {
                    readGeckoPlacesSqlite(filePath, id, &browserBookmarks, &err, kMaxBookmarksPerBrowser);
                }
                if (!err.isEmpty() && firstErr.isEmpty())
                    firstErr = err;
            }
            src.bookmarkCount = static_cast<int>(browserBookmarks.size());
            src.lastError = firstErr;
            result.bookmarks.append(browserBookmarks);
        }

        result.sources.push_back(std::move(src));
    }

    return result;
}

bool BookmarksImporter::openUrl(const QString &url,
                                const QString &preferredBrowserId,
                                QString *errorOut) {
    if (!isSafeHttpUrl(url)) {
        if (errorOut)
            *errorOut = QStringLiteral("Blocked unsupported or invalid URL");
        return false;
    }

    const QString trimmed = url.trimmed();
    if (!preferredBrowserId.isEmpty()) {
        for (const QString &candidate : allowlistedBrowserExecutables(preferredBrowserId)) {
            const QString exe = QStandardPaths::findExecutable(candidate);
            if (!exe.isEmpty()) {
                if (QProcess::startDetached(exe, {trimmed}))
                    return true;
            }
        }
    }

    const QString xdgOpen = QStandardPaths::findExecutable(QStringLiteral("xdg-open"));
    if (xdgOpen.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("xdg-open not found");
        return false;
    }
    if (!QProcess::startDetached(xdgOpen, {trimmed})) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open URL");
        return false;
    }
    return true;
}

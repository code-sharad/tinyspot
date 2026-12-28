#include "bookmarks.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLibrary>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QThread>
#include <QUrl>
#include <algorithm>

namespace {

// Minimal SQLite3 C ABI resolved dynamically so libsqlite3 is never resident unless Gecko DBs are scanned.
constexpr int kSqliteOk = 0;
constexpr int kSqliteRow = 100;
constexpr int kSqliteDone = 101;
constexpr int kSqliteBusy = 5;
constexpr int kSqliteIoErr = 10;
constexpr int kSqliteCorrupt = 11;
constexpr int kSqliteOpenReadOnly = 0x00000001;

struct sqlite3;
struct sqlite3_stmt;

struct SqliteApi {
    QLibrary lib;
    bool loaded = false;

    int (*open_v2)(const char *, sqlite3 **, int, const char *) = nullptr;
    int (*close)(sqlite3 *) = nullptr;
    int (*busy_timeout)(sqlite3 *, int) = nullptr;
    int (*prepare_v2)(sqlite3 *, const char *, int, sqlite3_stmt **, const char **) = nullptr;
    int (*bind_int)(sqlite3_stmt *, int, int) = nullptr;
    int (*step)(sqlite3_stmt *) = nullptr;
    const unsigned char *(*column_text)(sqlite3_stmt *, int) = nullptr;
    int (*column_int)(sqlite3_stmt *, int) = nullptr;
    qint64 (*column_int64)(sqlite3_stmt *, int) = nullptr;
    int (*finalize)(sqlite3_stmt *) = nullptr;

    bool ensureLoaded(QString *errOut) {
        if (loaded)
            return true;
        const QStringList candidates = {
            QStringLiteral("sqlite3"),
            QStringLiteral("libsqlite3.so.0"),
            QStringLiteral("/usr/lib/libsqlite3.so.0"),
        };
        for (const QString &name : candidates) {
            lib.setFileName(name);
            if (lib.load())
                break;
        }
        if (!lib.isLoaded()) {
            if (errOut)
                *errOut = QStringLiteral("libsqlite3 not available on this system");
            return false;
        }

        auto sym = [&]<typename Fn>(const char *name, Fn &out) {
            out = reinterpret_cast<Fn>(lib.resolve(name));
            return out != nullptr;
        };

        const bool ok =
            sym("sqlite3_open_v2", open_v2) &&
            sym("sqlite3_close", close) &&
            sym("sqlite3_busy_timeout", busy_timeout) &&
            sym("sqlite3_prepare_v2", prepare_v2) &&
            sym("sqlite3_bind_int", bind_int) &&
            sym("sqlite3_step", step) &&
            sym("sqlite3_column_text", column_text) &&
            sym("sqlite3_column_int", column_int) &&
            sym("sqlite3_column_int64", column_int64) &&
            sym("sqlite3_finalize", finalize);

        if (!ok) {
            lib.unload();
            if (errOut)
                *errOut = QStringLiteral("Incompatible libsqlite3 version");
            return false;
        }
        loaded = true;
        return true;
    }
};

struct KnownBrowserMeta {
    const char *dirToken; // lowercase substring / exact folder name match
    const char *id;
    const char *displayName;
    const char *shortName;
    const char *family;
    const char *execs[3];
};

constexpr KnownBrowserMeta kKnownBrowsers[] = {
    {"brave-origin", "brave-origin", "Brave Origin", "Brave Origin", "chromium", {"brave-origin", nullptr, nullptr}},
    {"brave-browser", "brave", "Brave Browser", "Brave", "chromium", {"brave", "brave-browser", nullptr}},
    {"google-chrome", "chrome", "Google Chrome", "Chrome", "chromium", {"google-chrome-stable", "google-chrome", nullptr}},
    {"chromium", "chromium", "Chromium", "Chromium", "chromium", {"chromium", "chromium-browser", nullptr}},
    {"vivaldi", "vivaldi", "Vivaldi", "Vivaldi", "chromium", {"vivaldi-stable", "vivaldi", nullptr}},
    {"microsoft-edge", "edge", "Microsoft Edge", "Edge", "chromium", {"microsoft-edge-stable", "microsoft-edge", nullptr}},
    {"opera", "opera", "Opera", "Opera", "chromium", {"opera", nullptr, nullptr}},
    {"thorium", "thorium", "Thorium", "Thorium", "chromium", {"thorium-browser", "thorium", nullptr}},
    {"helium", "helium", "Helium", "Helium", "chromium", {"helium", nullptr, nullptr}},
    {"firefox", "firefox", "Firefox", "Firefox", "gecko", {"firefox", nullptr, nullptr}},
    {"zen", "zen", "Zen Browser", "Zen", "gecko", {"zen-browser", "zen", nullptr}},
    {"librewolf", "librewolf", "LibreWolf", "LibreWolf", "gecko", {"librewolf", nullptr, nullptr}},
    {"floorp", "floorp", "Floorp", "Floorp", "gecko", {"floorp", nullptr, nullptr}},
    {"waterfox", "waterfox", "Waterfox", "Waterfox", "gecko", {"waterfox", nullptr, nullptr}},
    {"mullvad", "mullvad", "Mullvad Browser", "Mullvad", "gecko", {"mullvad-browser", nullptr, nullptr}},
};

const KnownBrowserMeta *findKnownById(const QString &id) {
    for (const KnownBrowserMeta &m : kKnownBrowsers) {
        if (id == QLatin1String(m.id))
            return &m;
    }
    return nullptr;
}

const KnownBrowserMeta *findKnownByDirName(const QString &dirName) {
    const QString lower = dirName.toLower();
    // Exact match first, then prefix match for variants like Brave-Origin-Beta / google-chrome-beta.
    for (const KnownBrowserMeta &m : kKnownBrowsers) {
        if (lower == QLatin1String(m.dirToken))
            return &m;
    }
    for (const KnownBrowserMeta &m : kKnownBrowsers) {
        if (lower.startsWith(QLatin1String(m.dirToken)))
            return &m;
    }
    return nullptr;
}

QString sanitizeIdSlug(const QString &raw) {
    QString out;
    out.reserve(raw.size());
    for (QChar ch : raw.toLower()) {
        if ((ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
            (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))) {
            out.append(ch);
        } else if (!out.isEmpty() && !out.endsWith(QLatin1Char('-'))) {
            out.append(QLatin1Char('-'));
        }
    }
    while (out.endsWith(QLatin1Char('-')))
        out.chop(1);
    return out.left(48);
}

QString titleCaseName(const QString &raw) {
    QString s = raw;
    s.replace(QLatin1Char('-'), QLatin1Char(' '));
    s.replace(QLatin1Char('_'), QLatin1Char(' '));
    s.replace(QLatin1Char('.'), QLatin1Char(' '));
    const QStringList parts = s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QStringList out;
    out.reserve(parts.size());
    for (const QString &p : parts) {
        QString w = p;
        if (!w.isEmpty())
            w[0] = w[0].toUpper();
        out.push_back(w);
    }
    return out.isEmpty() ? raw : out.join(QLatin1Char(' '));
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

// Convert Chromium WebKit timestamp (microseconds since 1601-01-01 UTC) to Unix microseconds.
qint64 webkitUsToUnixUs(const QString &raw) {
    bool ok = false;
    const qint64 val = raw.trimmed().toLongLong(&ok);
    if (!ok || val <= 0)
        return 0;
    constexpr qint64 kEpochDiffUs = 11644473600000000LL;
    return val > kEpochDiffUs ? (val - kEpochDiffUs) : 0;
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

        const QString canon = BookmarksImporter::normalizeCanonicalUrl(url);
        const QString dedupKey = canon + QLatin1Char('\0') + title;
        if (seenKeys->contains(dedupKey))
            return;
        seenKeys->insert(dedupKey);

        const qint64 dateAdded = webkitUsToUnixUs(node.value(QStringLiteral("date_added")).toString());
        const qint64 dateUsed = webkitUsToUnixUs(node.value(QStringLiteral("date_last_used")).toString());

        BookmarkEntry entry;
        entry.id = BookmarksImporter::stableBookmarkId(canon);
        entry.canonicalUrl = canon;
        entry.browserId = browserId;
        entry.browserName = browserName;
        entry.browserIds = {browserId};
        entry.browserNames = {browserName};
        entry.title = title;
        entry.url = url;
        entry.displayUrl = BookmarksImporter::formatDisplayUrl(url);
        entry.folder = folderPath;
        entry.lastActiveUs = std::max(dateAdded, dateUsed);
        out->push_back(std::move(entry));
        return;
    }

    if (type == QLatin1String("folder") || node.contains(QStringLiteral("children"))) {
        const QString name = node.value(QStringLiteral("name")).toString().simplified();
        QString nextFolder = folderPath;
        if (!name.isEmpty())
            nextFolder = nextFolder.isEmpty() ? name : (nextFolder + QStringLiteral(" / ") + name);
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

bool isIgnoredConfigDir(const QString &name) {
    static const QSet<QString> kIgnored = {
        QStringLiteral("cache"), QStringLiteral("code"), QStringLiteral("code - oss"),
        QStringLiteral("cursor"), QStringLiteral("windsurf"), QStringLiteral("discord"),
        QStringLiteral("slack"), QStringLiteral("spotify"), QStringLiteral("obsidian"),
        QStringLiteral("steam"), QStringLiteral("node_modules"), QStringLiteral("go"),
        QStringLiteral("rustup"), QStringLiteral("cargo"), QStringLiteral("fontconfig"),
        QStringLiteral("gtk-3.0"), QStringLiteral("gtk-4.0"), QStringLiteral("qt5ct"),
        QStringLiteral("qt6ct"), QStringLiteral("hypr"), QStringLiteral("omarchy"),
        QStringLiteral("omarchy-launcher"), QStringLiteral("systemd"), QStringLiteral("pulse"),
        QStringLiteral("pipewire"), QStringLiteral("dconf"), QStringLiteral("yay"),
        QStringLiteral("nvim"), QStringLiteral("fish"), QStringLiteral("ghostty"),
        QStringLiteral("kitty"), QStringLiteral("alacritty"), QStringLiteral("foot"),
        QStringLiteral("waybar"), QStringLiteral("walker"), QStringLiteral("electron"),
        QStringLiteral("libreoffice"), QStringLiteral("gimp"), QStringLiteral("blender"),
    };
    return name.startsWith(QLatin1Char('.')) || kIgnored.contains(name.toLower());
}

void addUniqueCanonicalFile(const QString &path, QStringList *list, QSet<QString> *seen) {
    const QFileInfo fi(path);
    if (!fi.exists() || !fi.isFile())
        return;
    const QString canon = fi.canonicalFilePath();
    const QString key = canon.isEmpty() ? fi.absoluteFilePath() : canon;
    if (!seen->contains(key)) {
        seen->insert(key);
        list->push_back(key);
    }
}

QStringList findChromiumFilesInRoot(const QString &root) {
    QStringList files;
    QSet<QString> seen;
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists())
        return files;
    if (rootInfo.isFile()) {
        if (rootInfo.fileName() == QLatin1String("Bookmarks"))
            addUniqueCanonicalFile(rootInfo.absoluteFilePath(), &files, &seen);
        return files;
    }
    if (!rootInfo.isDir())
        return files;

    const QDir dir(root);
    addUniqueCanonicalFile(dir.filePath(QStringLiteral("Bookmarks")), &files, &seen);
    const QFileInfoList subdirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &sub : subdirs) {
        addUniqueCanonicalFile(QDir(sub.absoluteFilePath()).filePath(QStringLiteral("Bookmarks")), &files, &seen);
    }
    return files;
}

QStringList findGeckoFilesInRoot(const QString &root) {
    QStringList files;
    QSet<QString> seen;
    const QFileInfo rootInfo(root);
    if (!rootInfo.exists())
        return files;
    if (rootInfo.isFile()) {
        if (rootInfo.fileName() == QLatin1String("places.sqlite"))
            addUniqueCanonicalFile(rootInfo.absoluteFilePath(), &files, &seen);
        return files;
    }
    if (!rootInfo.isDir())
        return files;

    const QDir dir(root);
    addUniqueCanonicalFile(dir.filePath(QStringLiteral("places.sqlite")), &files, &seen);

    const QString iniPath = dir.filePath(QStringLiteral("profiles.ini"));
    QFile ini(iniPath);
    if (ini.exists() && ini.open(QIODevice::ReadOnly | QIODevice::Text) && ini.size() <= 128 * 1024) {
        bool inProfile = false;
        bool isRelative = true;
        QString relOrAbsPath;
        auto flushProfile = [&]() {
            if (!inProfile || relOrAbsPath.isEmpty())
                return;
            const QString profileDir = isRelative ? dir.filePath(relOrAbsPath) : relOrAbsPath;
            addUniqueCanonicalFile(QDir(profileDir).filePath(QStringLiteral("places.sqlite")), &files, &seen);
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
                if (line.startsWith(QLatin1String("IsRelative=")))
                    isRelative = (line.mid(11).trimmed() != QLatin1String("0"));
                else if (line.startsWith(QLatin1String("Path=")))
                    relOrAbsPath = line.mid(5).trimmed();
            }
        }
        flushProfile();
    }

    const QFileInfoList subdirs = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &sub : subdirs) {
        addUniqueCanonicalFile(QDir(sub.absoluteFilePath()).filePath(QStringLiteral("places.sqlite")), &files, &seen);
    }
    return files;
}

void resolveDesktopAppMetadata(BrowserBookmarkSource *src, const QVector<DesktopApp> &desktopApps) {
    const QString idLower = src->id.toLower();
    const QString nameLower = src->shortName.toLower();

    // First look for an exact or strong match in XDG DesktopApps to grab real icons & desktopId.
    const DesktopApp *best = nullptr;
    int bestScore = 0;
    for (const DesktopApp &app : desktopApps) {
        const QString aId = app.id.toLower();
        const QString aName = app.name.toLower();
        const QString aProg = QFileInfo(app.program).fileName().toLower();
        int score = 0;
        if (aId == idLower || aProg == idLower)
            score = 100;
        else if (aName == src->displayName.toLower() || aName == nameLower)
            score = 90;
        else if (idLower == QLatin1String("brave-origin") && aId.contains(QLatin1String("brave-origin")))
            score = 95;
        else if (idLower == QLatin1String("brave") && (aId == QLatin1String("brave-browser") || aProg == QLatin1String("brave")))
            score = 95;
        else if (idLower == QLatin1String("chrome") && aId.contains(QLatin1String("google-chrome")))
            score = 95;
        else if (idLower == QLatin1String("zen") && (aId == QLatin1String("zen") || aId.contains(QLatin1String("zen-browser"))))
            score = 95;
        else if (aId.contains(idLower) || aProg.contains(idLower))
            score = 60;
        if (score > bestScore) {
            bestScore = score;
            best = &app;
        }
    }

    if (best) {
        src->desktopId = best->id;
        if (!best->iconUrl.isEmpty())
            src->iconUrl = best->iconUrl;
        if (src->executable.isEmpty() && !best->program.isEmpty()) {
            const QString exe = QStandardPaths::findExecutable(best->program);
            if (!exe.isEmpty())
                src->executable = exe;
        }
    }

    if (src->executable.isEmpty()) {
        if (const auto *meta = findKnownById(src->id)) {
            for (const char *exec : meta->execs) {
                if (!exec)
                    break;
                const QString found = QStandardPaths::findExecutable(QString::fromLatin1(exec));
                if (!found.isEmpty()) {
                    src->executable = found;
                    break;
                }
            }
        }
    }
}

BrowserBookmarkSource *ensureSource(QVector<BrowserBookmarkSource> *sources,
                                    QHash<QString, int> *indexById,
                                    const QString &id,
                                    const QString &family,
                                    const QString &displayName,
                                    const QString &shortName,
                                    const QSet<QString> &disabledSet) {
    auto it = indexById->constFind(id);
    if (it != indexById->constEnd())
        return &(*sources)[it.value()];
    BrowserBookmarkSource s;
    s.id = id;
    s.family = family;
    s.displayName = displayName;
    s.shortName = shortName;
    s.enabled = !disabledSet.contains(id);
    const int idx = static_cast<int>(sources->size());
    sources->push_back(std::move(s));
    indexById->insert(id, idx);
    return &(*sources)[idx];
}

void mergeDiscoveredDir(QVector<BrowserBookmarkSource> *sources,
                        QHash<QString, int> *indexById,
                        QSet<QString> *seenFiles,
                        const QString &dirPath,
                        const QString &hintName,
                        const QString &familyHint,
                        const QSet<QString> &disabledSet,
                        bool treatAsCustom = false) {
    const QStringList chromFiles = (familyHint == QLatin1String("gecko")) ? QStringList{} : findChromiumFilesInRoot(dirPath);
    const QStringList geckoFiles = (familyHint == QLatin1String("chromium")) ? QStringList{} : findGeckoFilesInRoot(dirPath);

    if (chromFiles.isEmpty() && geckoFiles.isEmpty())
        return;

    const bool isChromium = !chromFiles.isEmpty();
    const QString family = isChromium ? QStringLiteral("chromium") : QStringLiteral("gecko");
    const QStringList &found = isChromium ? chromFiles : geckoFiles;

    QString id;
    QString displayName;
    QString shortName;
    if (const auto *meta = findKnownByDirName(hintName)) {
        id = QString::fromLatin1(meta->id);
        displayName = QString::fromLatin1(meta->displayName);
        shortName = QString::fromLatin1(meta->shortName);
    } else if (treatAsCustom) {
        const QString slug = sanitizeIdSlug(hintName);
        id = QStringLiteral("custom:%1").arg(slug.isEmpty() ? QStringLiteral("profile") : slug);
        displayName = titleCaseName(hintName);
        shortName = displayName;
    } else {
        const QString slug = sanitizeIdSlug(hintName);
        if (slug.isEmpty())
            return;
        id = QStringLiteral("%1:%2").arg(family, slug);
        displayName = titleCaseName(hintName);
        shortName = displayName;
    }

    auto *src = ensureSource(sources, indexById, id, family, displayName, shortName, disabledSet);
    for (const QString &fp : found) {
        if (!seenFiles->contains(fp)) {
            seenFiles->insert(fp);
            src->filePaths.push_back(fp);
        }
    }
    src->profileCount = static_cast<int>(src->filePaths.size());
    src->detected = !src->filePaths.isEmpty();
    src->installed = true;
}

bool readGeckoOnce(SqliteApi &api,
                   const QString &sqlitePath,
                   const QString &browserId,
                   const QString &browserName,
                   QVector<BookmarkEntry> *out,
                   int *sqliteRcOut,
                   QString *errorOut,
                   int maxEntries) {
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
        if (QFileInfo::exists(src) && QFileInfo(src).size() <= BookmarksImporter::kMaxSqliteBytes)
            QFile::copy(src, copyDb + suffix);
    }

    sqlite3 *db = nullptr;
    const QByteArray copyDbUtf8 = copyDb.toUtf8();
    int rc = api.open_v2(copyDbUtf8.constData(), &db, kSqliteOpenReadOnly, nullptr);
    if (sqliteRcOut)
        *sqliteRcOut = rc;
    if (rc != kSqliteOk || !db) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open places.sqlite");
        if (db)
            api.close(db);
        return false;
    }

    api.busy_timeout(db, 250);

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
        "SELECT b.title, p.url, COALESCE(fp.path, ''), "
        "       COALESCE(p.visit_count, 0), "
        "       COALESCE(p.last_visit_date, b.dateAdded, 0) "
        "FROM moz_bookmarks b "
        "JOIN moz_places p ON b.fk = p.id "
        "LEFT JOIN folder_path fp ON b.parent = fp.id "
        "WHERE b.type = 1 AND p.url IS NOT NULL AND p.url != '' "
        "ORDER BY COALESCE(p.visit_count, 0) DESC, COALESCE(p.last_visit_date, b.dateAdded, 0) DESC "
        "LIMIT ?1;";

    sqlite3_stmt *stmt = nullptr;
    rc = api.prepare_v2(db, kQuery, -1, &stmt, nullptr);
    if (rc != kSqliteOk || !stmt) {
        // Fallback for minimal/older schemas lacking visit_count or last_visit_date/dateAdded.
        static const char kFallbackQuery[] =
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
            "SELECT b.title, p.url, COALESCE(fp.path, ''), 0, 0 "
            "FROM moz_bookmarks b "
            "JOIN moz_places p ON b.fk = p.id "
            "LEFT JOIN folder_path fp ON b.parent = fp.id "
            "WHERE b.type = 1 AND p.url IS NOT NULL AND p.url != '' "
            "LIMIT ?1;";
        rc = api.prepare_v2(db, kFallbackQuery, -1, &stmt, nullptr);
    }

    if (sqliteRcOut)
        *sqliteRcOut = rc;
    if (rc != kSqliteOk || !stmt) {
        if (errorOut)
            *errorOut = QStringLiteral("Unexpected Firefox/Zen bookmark schema");
        api.close(db);
        return false;
    }

    api.bind_int(stmt, 1, std::max(0, maxEntries));

    QSet<QString> seenKeys;
    while ((rc = api.step(stmt)) == kSqliteRow) {
        const auto *rawTitle = reinterpret_cast<const char *>(api.column_text(stmt, 0));
        const auto *rawUrl = reinterpret_cast<const char *>(api.column_text(stmt, 1));
        const auto *rawFolder = reinterpret_cast<const char *>(api.column_text(stmt, 2));
        const int visitCount = api.column_int(stmt, 3);
        const qint64 lastActiveUs = api.column_int64(stmt, 4);

        const QString url = rawUrl ? QString::fromUtf8(rawUrl).trimmed() : QString();
        if (!BookmarksImporter::isSafeHttpUrl(url))
            continue;

        QString title = rawTitle ? QString::fromUtf8(rawTitle).simplified() : QString();
        if (title.isEmpty())
            title = BookmarksImporter::formatDisplayUrl(url);

        const QString canon = BookmarksImporter::normalizeCanonicalUrl(url);
        const QString dedupKey = canon + QLatin1Char('\0') + title;
        if (seenKeys.contains(dedupKey))
            continue;
        seenKeys.insert(dedupKey);

        BookmarkEntry entry;
        entry.id = BookmarksImporter::stableBookmarkId(canon);
        entry.canonicalUrl = canon;
        entry.browserId = browserId;
        entry.browserName = browserName;
        entry.browserIds = {browserId};
        entry.browserNames = {browserName};
        entry.title = title;
        entry.url = url;
        entry.displayUrl = BookmarksImporter::formatDisplayUrl(url);
        entry.folder = rawFolder ? cleanFolderPath(QString::fromUtf8(rawFolder)) : QString();
        entry.visitCount = std::max(0, visitCount);
        entry.lastActiveUs = std::max<qint64>(0, lastActiveUs);
        out->push_back(std::move(entry));
    }

    if (sqliteRcOut)
        *sqliteRcOut = rc;
    const bool stepFailed = (rc != kSqliteDone && rc != kSqliteRow);
    api.finalize(stmt);
    api.close(db);

    if (stepFailed) {
        if (errorOut)
            *errorOut = QStringLiteral("Error reading places.sqlite");
        return false;
    }
    return true;
}

} // namespace

QString BookmarksImporter::browserDisplayName(const QString &browserId) {
    if (const auto *m = findKnownById(browserId))
        return QString::fromLatin1(m->displayName);
    const qsizetype colon = browserId.indexOf(QLatin1Char(':'));
    return titleCaseName(colon >= 0 ? browserId.mid(colon + 1) : browserId);
}

QString BookmarksImporter::browserShortName(const QString &browserId) {
    if (const auto *m = findKnownById(browserId))
        return QString::fromLatin1(m->shortName);
    return browserDisplayName(browserId);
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

QString BookmarksImporter::normalizeCanonicalUrl(const QString &url) {
    const QUrl parsed(url.trimmed());
    if (!parsed.isValid())
        return url.trimmed().toLower();
    QString host = parsed.host().toLower();
    if (host.startsWith(QLatin1String("www.")))
        host = host.mid(4);
    QString path = parsed.path();
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    if (path == QLatin1String("/"))
        path.clear();
    QString out = parsed.scheme().toLower() + QStringLiteral("://") + host;
    if (parsed.port() > 0 && parsed.port() != 80 && parsed.port() != 443)
        out += QLatin1Char(':') + QString::number(parsed.port());
    out += path;
    if (parsed.hasQuery())
        out += QLatin1Char('?') + parsed.query();
    return out;
}

QString BookmarksImporter::formatDisplayUrl(const QString &url) {
    const QString trimmed = url.trimmed();
    const QUrl parsed(trimmed);
    if (!parsed.isValid()) {
        return trimmed.size() > 96 ? (trimmed.left(93) + QStringLiteral("...")) : trimmed;
    }
    const QString scheme = parsed.scheme().toLower();
    QString host = parsed.host();
    if (host.startsWith(QLatin1String("www.")))
        host = host.mid(4);
    QString path = parsed.path();
    if (path == QLatin1String("/"))
        path.clear();
    QString out = host;
    const int port = parsed.port();
    const bool isDefaultPort = (scheme == QLatin1String("http") && port == 80) ||
                               (scheme == QLatin1String("https") && port == 443);
    if (port > 0 && !isDefaultPort)
        out += QLatin1Char(':') + QString::number(port);
    out += path;
    if (parsed.hasQuery())
        out += QLatin1Char('?') + parsed.query();
    if (out.size() > 96)
        out = out.left(93) + QStringLiteral("...");
    return out;
}

QString BookmarksImporter::stableBookmarkId(const QString &canonicalUrl) {
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(canonicalUrl.toUtf8());
    return QStringLiteral("bookmark:%1").arg(QString::fromLatin1(hash.result().toHex().left(16)));
}

bool BookmarksImporter::parseChromiumBookmarksJson(const QByteArray &json,
                                                   const QString &browserId,
                                                   const QString &browserName,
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

    const QString bName = browserName.isEmpty() ? browserShortName(browserId) : browserName;
    QSet<QString> seenKeys;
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
                                              const QString &browserName,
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

    SqliteApi api;
    if (!api.ensureLoaded(errorOut))
        return false;

    const QString bName = browserName.isEmpty() ? browserShortName(browserId) : browserName;

    // Retry once on transient torn-WAL / busy / IO error while a browser checkpoints.
    for (int attempt = 0; attempt < 2; ++attempt) {
        QVector<BookmarkEntry> attemptOut;
        QString attemptErr;
        int sqliteRc = kSqliteOk;
        if (readGeckoOnce(api, sqlitePath, browserId, bName, &attemptOut, &sqliteRc, &attemptErr, maxEntries)) {
            out->append(attemptOut);
            return true;
        }
        const bool retryable = (sqliteRc == kSqliteCorrupt || sqliteRc == kSqliteIoErr || sqliteRc == kSqliteBusy);
        if (!retryable || attempt == 1) {
            if (errorOut)
                *errorOut = attemptErr;
            return false;
        }
        QThread::msleep(50);
    }
    return false;
}

QVector<BookmarkEntry> BookmarksImporter::mergeAndSort(const QVector<BookmarkEntry> &allEntries,
                                                       const QHash<QString, QString> &iconUrlByBrowserId) {
    QVector<BookmarkEntry> merged;
    merged.reserve(allEntries.size());
    QHash<QString, int> indexByCanon;
    indexByCanon.reserve(allEntries.size());

    for (const BookmarkEntry &e : allEntries) {
        const QString canon = e.canonicalUrl.isEmpty() ? normalizeCanonicalUrl(e.url) : e.canonicalUrl;
        auto it = indexByCanon.constFind(canon);
        if (it == indexByCanon.constEnd()) {
            BookmarkEntry copy = e;
            copy.canonicalUrl = canon;
            if (copy.id.isEmpty())
                copy.id = stableBookmarkId(canon);
            if (copy.browserIds.isEmpty() && !copy.browserId.isEmpty())
                copy.browserIds = {copy.browserId};
            if (copy.browserNames.isEmpty() && !copy.browserName.isEmpty())
                copy.browserNames = {copy.browserName};
            if (copy.iconUrl.isEmpty())
                copy.iconUrl = iconUrlByBrowserId.value(copy.browserId);
            indexByCanon.insert(canon, static_cast<int>(merged.size()));
            merged.push_back(std::move(copy));
            continue;
        }

        BookmarkEntry &dst = merged[it.value()];
        if (!e.browserId.isEmpty() && !dst.browserIds.contains(e.browserId))
            dst.browserIds.push_back(e.browserId);
        if (!e.browserName.isEmpty() && !dst.browserNames.contains(e.browserName))
            dst.browserNames.push_back(e.browserName);
        if (dst.folder.isEmpty() && !e.folder.isEmpty())
            dst.folder = e.folder;
        if (e.title.size() > dst.title.size() && dst.title == dst.displayUrl)
            dst.title = e.title;
        if (e.visitCount > dst.visitCount)
            dst.visitCount = e.visitCount;
        if (e.lastActiveUs > dst.lastActiveUs)
            dst.lastActiveUs = e.lastActiveUs;
        if (dst.iconUrl.isEmpty())
            dst.iconUrl = iconUrlByBrowserId.value(e.browserId);
    }

    // Frecency/recency order: visited bookmarks first, then most recently added/used, then title.
    std::sort(merged.begin(), merged.end(), [](const BookmarkEntry &a, const BookmarkEntry &b) {
        if ((a.visitCount > 0) != (b.visitCount > 0))
            return a.visitCount > b.visitCount;
        if (a.visitCount != b.visitCount)
            return a.visitCount > b.visitCount;
        if (a.lastActiveUs != b.lastActiveUs)
            return a.lastActiveUs > b.lastActiveUs;
        return a.title.compare(b.title, Qt::CaseInsensitive) < 0;
    });

    return merged;
}

BrowserBookmarkResult BookmarksImporter::scan(const QStringList &disabledBrowserIds,
                                              const QStringList &customPaths,
                                              const QVector<DesktopApp> &desktopApps,
                                              const BookmarkFileCache &previousCache,
                                              const QHash<QString, QStringList> &rootsOverride) {
    BrowserBookmarkResult result;
    const QSet<QString> disabledSet(disabledBrowserIds.begin(), disabledBrowserIds.end());
    QHash<QString, int> indexById;
    QSet<QString> seenFiles;

    if (!rootsOverride.isEmpty()) {
        for (auto it = rootsOverride.constBegin(); it != rootsOverride.constEnd(); ++it) {
            const QString id = it.key();
            for (const QString &root : it.value()) {
                const QStringList chrom = findChromiumFilesInRoot(root);
                const QStringList gecko = findGeckoFilesInRoot(root);
                const bool isChromium = !chrom.isEmpty();
                const QStringList &found = isChromium ? chrom : gecko;
                if (found.isEmpty())
                    continue;
                const QString family = isChromium ? QStringLiteral("chromium") : QStringLiteral("gecko");
                auto *src = ensureSource(&result.sources, &indexById, id, family,
                                         browserDisplayName(id), browserShortName(id), disabledSet);
                for (const QString &fp : found) {
                    if (!seenFiles.contains(fp)) {
                        seenFiles.insert(fp);
                        src->filePaths.push_back(fp);
                    }
                }
                src->profileCount = static_cast<int>(src->filePaths.size());
                src->detected = !src->filePaths.isEmpty();
                src->installed = true;
            }
        }
    } else {
        const QString home = QDir::homePath();
        const QString xdgConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
        const QString config = xdgConfig.isEmpty() ? (home + QStringLiteral("/.config")) : xdgConfig;

        // 1. Auto-scan $XDG_CONFIG_HOME (depth 1 and vendor/product depth 2) for Chromium/Gecko profiles.
        const QDir cfgDir(config);
        if (cfgDir.exists()) {
            const QFileInfoList topDirs = cfgDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
            int scanned = 0;
            for (const QFileInfo &sub : topDirs) {
                if (++scanned > 160)
                    break;
                const QString name = sub.fileName();
                if (isIgnoredConfigDir(name))
                    continue;
                const QString path = sub.absoluteFilePath();
                const QString prevSize = QString::number(seenFiles.size());
                mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, path, name, {}, disabledSet);
                // Vendor folder such as BraveSoftware/Brave-Origin or mozilla/firefox.
                if (QString::number(seenFiles.size()) == prevSize) {
                    const QDir vendorDir(path);
                    const QFileInfoList kids = vendorDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
                    int kidCount = 0;
                    for (const QFileInfo &kid : kids) {
                        if (++kidCount > 16)
                            break;
                        mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, kid.absoluteFilePath(), kid.fileName(), {}, disabledSet);
                    }
                }
            }
        }

        // 2. Classic Gecko dotdirs.
        const QList<QPair<QString, QString>> dotRoots = {
            {home + QStringLiteral("/.mozilla/firefox"), QStringLiteral("firefox")},
            {home + QStringLiteral("/.zen"), QStringLiteral("zen")},
            {home + QStringLiteral("/.librewolf"), QStringLiteral("librewolf")},
            {home + QStringLiteral("/.floorp"), QStringLiteral("floorp")},
            {home + QStringLiteral("/.waterfox"), QStringLiteral("waterfox")},
        };
        for (const auto &pair : dotRoots)
            mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, pair.first, pair.second, QStringLiteral("gecko"), disabledSet);

        // 3. Flatpak & Snap browser profiles.
        const QDir flatpakDir(home + QStringLiteral("/.var/app"));
        if (flatpakDir.exists()) {
            const QFileInfoList apps = flatpakDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
            for (const QFileInfo &app : apps) {
                const QString appPath = app.absoluteFilePath();
                const QString appId = app.fileName();
                const QDir appCfg(appPath + QStringLiteral("/config"));
                if (appCfg.exists()) {
                    const QFileInfoList cfgKids = appCfg.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
                    for (const QFileInfo &k : cfgKids) {
                        mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, k.absoluteFilePath(), k.fileName(), {}, disabledSet);
                        const QDir vendor(k.absoluteFilePath());
                        for (const QFileInfo &vk : vendor.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name))
                            mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, vk.absoluteFilePath(), vk.fileName(), {}, disabledSet);
                    }
                }
                if (appId.contains(QLatin1String("firefox"), Qt::CaseInsensitive))
                    mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, appPath + QStringLiteral("/.mozilla/firefox"), QStringLiteral("firefox"), QStringLiteral("gecko"), disabledSet);
                if (appId.contains(QLatin1String("zen"), Qt::CaseInsensitive))
                    mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, appPath + QStringLiteral("/.zen"), QStringLiteral("zen"), QStringLiteral("gecko"), disabledSet);
            }
        }

        const QDir snapDir(home + QStringLiteral("/snap"));
        if (snapDir.exists()) {
            const QFileInfoList snaps = snapDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
            for (const QFileInfo &sn : snaps) {
                const QString snName = sn.fileName();
                const QString common = sn.absoluteFilePath() + QStringLiteral("/common");
                const QString curCfg = sn.absoluteFilePath() + QStringLiteral("/current/.config");
                if (QDir(curCfg).exists()) {
                    for (const QFileInfo &k : QDir(curCfg).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name))
                        mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, k.absoluteFilePath(), k.fileName(), {}, disabledSet);
                }
                if (snName == QLatin1String("firefox"))
                    mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, common + QStringLiteral("/.mozilla/firefox"), QStringLiteral("firefox"), QStringLiteral("gecko"), disabledSet);
            }
        }

        // 4. Also show known installed browsers that don't have a bookmarks file yet.
        for (const KnownBrowserMeta &m : kKnownBrowsers) {
            bool foundExe = false;
            for (const char *exec : m.execs) {
                if (!exec)
                    break;
                if (!QStandardPaths::findExecutable(QString::fromLatin1(exec)).isEmpty()) {
                    foundExe = true;
                    break;
                }
            }
            if (!foundExe)
                continue;
            const QString id = QString::fromLatin1(m.id);
            auto *src = ensureSource(&result.sources, &indexById, id,
                                     QString::fromLatin1(m.family),
                                     QString::fromLatin1(m.displayName),
                                     QString::fromLatin1(m.shortName),
                                     disabledSet);
            src->installed = true;
        }
    }

    // 5. User-added custom bookmark paths (direct file or profile directory).
    for (const QString &cp : customPaths) {
        const QFileInfo fi(cp);
        if (!fi.exists())
            continue;
        const QString hint = fi.isFile() ? fi.dir().dirName() : fi.fileName();
        mergeDiscoveredDir(&result.sources, &indexById, &seenFiles, cp, hint, {}, disabledSet, true);
    }

    // 6. Enrich sources with real XDG desktop app icons & launch binaries.
    QHash<QString, QString> iconUrlByBrowserId;
    for (BrowserBookmarkSource &src : result.sources) {
        resolveDesktopAppMetadata(&src, desktopApps);
        if (!src.iconUrl.isEmpty())
            iconUrlByBrowserId.insert(src.id, src.iconUrl);
    }

    // 7. Parse enabled bookmark files using the (mtimeMs, size, walMtimeMs, walSize) cache.
    QVector<BookmarkEntry> allEnabled;
    QSet<QString> watchSet;

    for (BrowserBookmarkSource &src : result.sources) {
        if (!src.detected || !src.enabled)
            continue;

        QVector<BookmarkEntry> browserEntries;
        QString firstErr;
        const bool isChromium = (src.family == QLatin1String("chromium"));

        for (const QString &fp : src.filePaths) {
            const QFileInfo fi(fp);
            if (!fi.exists() || !fi.isFile())
                continue;
            watchSet.insert(fp);
            watchSet.insert(fi.absolutePath());

            const qint64 mtimeMs = fi.lastModified().toMSecsSinceEpoch();
            const qint64 size = fi.size();
            const QFileInfo walInfo(fp + QStringLiteral("-wal"));
            const qint64 walMtimeMs = walInfo.exists() ? walInfo.lastModified().toMSecsSinceEpoch() : 0;
            const qint64 walSize = walInfo.exists() ? walInfo.size() : 0;

            auto cacheIt = previousCache.constFind(fp);
            if (cacheIt != previousCache.constEnd() &&
                cacheIt->mtimeMs == mtimeMs &&
                cacheIt->size == size &&
                cacheIt->walMtimeMs == walMtimeMs &&
                cacheIt->walSize == walSize) {
                result.cache.insert(fp, *cacheIt);
                browserEntries.append(cacheIt->entries);
                continue;
            }

            QVector<BookmarkEntry> fileEntries;
            QString err;
            bool ok = false;
            if (isChromium) {
                QFile f(fp);
                if (!f.open(QIODevice::ReadOnly)) {
                    err = QStringLiteral("Cannot read bookmark file");
                } else if (f.size() > kMaxJsonBytes) {
                    err = QStringLiteral("Bookmark file exceeds size limit");
                } else {
                    ok = parseChromiumBookmarksJson(f.readAll(), src.id, src.shortName, &fileEntries, &err, kMaxBookmarksPerFile);
                }
            } else {
                ok = readGeckoPlacesSqlite(fp, src.id, src.shortName, &fileEntries, &err, kMaxBookmarksPerFile);
            }

            if (ok) {
                result.cache.insert(fp, CachedBookmarkFile{mtimeMs, size, walMtimeMs, walSize, fileEntries});
                browserEntries.append(fileEntries);
            } else if (!err.isEmpty() && firstErr.isEmpty()) {
                firstErr = err;
            }
        }

        // Deduplicate within this browser for accurate per-browser counts.
        const QVector<BookmarkEntry> dedupedBrowser = mergeAndSort(browserEntries, iconUrlByBrowserId);
        src.bookmarkCount = static_cast<int>(dedupedBrowser.size());
        src.lastError = firstErr;
        result.rawByBrowser.insert(src.id, dedupedBrowser);
        allEnabled.append(dedupedBrowser);
    }

    // Sort sources: detected with bookmarks first, then installed without bookmarks, then name.
    std::sort(result.sources.begin(), result.sources.end(), [](const BrowserBookmarkSource &a, const BrowserBookmarkSource &b) {
        if (a.detected != b.detected)
            return a.detected > b.detected;
        if (a.bookmarkCount != b.bookmarkCount)
            return a.bookmarkCount > b.bookmarkCount;
        return a.displayName.compare(b.displayName, Qt::CaseInsensitive) < 0;
    });

    result.bookmarks = mergeAndSort(allEnabled, iconUrlByBrowserId);
    result.watchedFiles = watchSet.values();
    return result;
}

bool BookmarksImporter::openUrl(const QString &url,
                                const QString &preferredBrowserId,
                                const QString &verifiedExecutable,
                                QString *errorOut) {
    if (!isSafeHttpUrl(url)) {
        if (errorOut)
            *errorOut = QStringLiteral("Blocked unsupported or invalid URL");
        return false;
    }

    const QString trimmed = url.trimmed();
    if (!verifiedExecutable.isEmpty()) {
        const QFileInfo exeInfo(verifiedExecutable);
        if (exeInfo.exists() && exeInfo.isFile() && exeInfo.isExecutable()) {
            if (QProcess::startDetached(exeInfo.absoluteFilePath(), {trimmed}, QDir::homePath()))
                return true;
        }
    }

    if (!preferredBrowserId.isEmpty()) {
        if (const auto *meta = findKnownById(preferredBrowserId)) {
            for (const char *candidate : meta->execs) {
                if (!candidate)
                    break;
                const QString exe = QStandardPaths::findExecutable(QString::fromLatin1(candidate));
                if (!exe.isEmpty() && QProcess::startDetached(exe, {trimmed}, QDir::homePath()))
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
    if (!QProcess::startDetached(xdgOpen, {trimmed}, QDir::homePath())) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open URL");
        return false;
    }
    return true;
}

#include "file_index.h"

#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <atomic>
#include <cstring>

namespace {

QString shortenHome(const QString &path) {
    const QString home = QDir::homePath();
    if (!home.isEmpty() && path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    if (path == home)
        return QStringLiteral("~");
    return path;
}

bool containsLowerAscii(const char *hay, int hayLen, const char *needle, int needleLen, int *posOut = nullptr) {
    if (needleLen == 0) {
        if (posOut) *posOut = 0;
        return true;
    }
    if (needleLen > hayLen)
        return false;
    const int limit = hayLen - needleLen;
    for (int i = 0; i <= limit; ++i) {
        if (hay[i] == needle[0] && std::memcmp(hay + i, needle, static_cast<size_t>(needleLen)) == 0) {
            if (posOut) *posOut = i;
            return true;
        }
    }
    return false;
}

} // namespace

QString FileIndexSnapshot::fullPathAt(int idx) const {
    if (idx < 0 || idx >= entries.size())
        return {};
    const FileArenaEntry &e = entries.at(idx);
    if (e.rootIndex >= roots.size())
        return {};
    const QString rel = QString::fromUtf8(pathArena.constData() + e.pathOffset, e.pathLen);
    return roots.at(e.rootIndex) + QLatin1Char('/') + rel;
}

QString FileIndexSnapshot::nameAt(int idx) const {
    if (idx < 0 || idx >= entries.size())
        return {};
    const FileArenaEntry &e = entries.at(idx);
    const int nameLen = static_cast<int>(e.pathLen) - static_cast<int>(e.nameOffset);
    if (nameLen <= 0)
        return {};
    return QString::fromUtf8(pathArena.constData() + e.pathOffset + e.nameOffset, nameLen);
}

QString FileIndexSnapshot::parentDirAt(int idx) const {
    if (idx < 0 || idx >= entries.size())
        return {};
    const FileArenaEntry &e = entries.at(idx);
    if (e.rootIndex >= roots.size())
        return {};
    if (e.nameOffset <= 1)
        return shortenHome(roots.at(e.rootIndex));
    const QString relParent = QString::fromUtf8(pathArena.constData() + e.pathOffset, e.nameOffset - 1);
    return shortenHome(roots.at(e.rootIndex) + QLatin1Char('/') + relParent);
}

QStringList FileIndex::defaultRoots() {
    const QString home = QDir::homePath();
    const QStringList candidates = {
        home + QStringLiteral("/Documents"),
        home + QStringLiteral("/Downloads"),
        home + QStringLiteral("/Desktop"),
        home + QStringLiteral("/Work"),
        home + QStringLiteral("/Projects"),
    };
    QStringList out;
    QSet<QString> seen;
    for (const QString &c : candidates) {
        const QFileInfo fi(c);
        if (!fi.exists() || !fi.isDir())
            continue;
        const QString canon = fi.canonicalFilePath();
        if (!canon.isEmpty() && !seen.contains(canon)) {
            seen.insert(canon);
            out.push_back(canon);
        }
    }
    return out;
}

QStringList FileIndex::defaultExcludedNames() {
    return {
        QStringLiteral(".git"),
        QStringLiteral(".hg"),
        QStringLiteral(".svn"),
        QStringLiteral("node_modules"),
        QStringLiteral("target"),
        QStringLiteral("build"),
        QStringLiteral("dist"),
        QStringLiteral("out"),
        QStringLiteral(".cache"),
        QStringLiteral(".venv"),
        QStringLiteral("venv"),
        QStringLiteral("__pycache__"),
        QStringLiteral(".pytest_cache"),
        QStringLiteral(".mypy_cache"),
        QStringLiteral(".next"),
        QStringLiteral(".nuxt"),
        QStringLiteral(".turbo"),
        QStringLiteral(".cargo"),
        QStringLiteral(".rustup"),
        QStringLiteral(".npm"),
        QStringLiteral(".pnpm-store"),
        QStringLiteral(".ssh"),
        QStringLiteral(".gnupg"),
        QStringLiteral(".mozilla"),
        QStringLiteral("Trash"),
        QStringLiteral("BraveSoftware"),
        QStringLiteral("chromium"),
        QStringLiteral("google-chrome"),
    };
}

bool FileIndex::isExcludedName(const QString &name) {
    static const QSet<QString> kExcluded = []() {
        QSet<QString> s;
        for (const QString &n : defaultExcludedNames())
            s.insert(n);
        return s;
    }();
    return kExcluded.contains(name);
}

FileIndexSnapshot FileIndex::build(const QStringList &roots,
                                   int maxEntries,
                                   const std::atomic<quint64> *cancelGen,
                                   quint64 expectedGen) {
    FileIndexSnapshot snap;
    if (maxEntries <= 0)
        return snap;

    // Canonicalize & deduplicate roots (up to 10 roots).
    QSet<QString> seenRoots;
    for (const QString &raw : roots) {
        if (snap.roots.size() >= 10)
            break;
        QString p = raw.trimmed();
        if (p == QLatin1Char('~'))
            p = QDir::homePath();
        else if (p.startsWith(QLatin1String("~/")))
            p = QDir::homePath() + p.mid(1);
        const QFileInfo fi(p);
        if (!fi.exists() || !fi.isDir())
            continue;
        const QString canon = fi.canonicalFilePath();
        if (!canon.isEmpty() && !seenRoots.contains(canon)) {
            seenRoots.insert(canon);
            snap.roots.push_back(canon);
        }
    }

    struct PendingDir {
        QString absPath;
        QString relPrefix;
        quint8 rootIndex = 0;
        quint16 depth = 0;
    };

    QVector<PendingDir> stack;
    for (int i = 0; i < snap.roots.size(); ++i)
        stack.push_back({snap.roots.at(i), {}, static_cast<quint8>(i), 0});

    snap.entries.reserve(std::min(maxEntries, 16384));
    snap.pathArena.reserve(std::min(maxEntries * 48, 2 * 1024 * 1024));
    snap.lowerNameArena.reserve(std::min(maxEntries * 20, 1024 * 1024));

    while (!stack.isEmpty()) {
        if (cancelGen && cancelGen->load(std::memory_order_relaxed) != expectedGen)
            return FileIndexSnapshot{};

        const PendingDir cur = stack.takeLast();
        const QDir dir(cur.absPath);
        // Never follow symlinks outside selected roots (NoSymLinks).
        const QFileInfoList children = dir.entryInfoList(
            QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
            QDir::NoSort);

        for (const QFileInfo &fi : children) {
            if (snap.entries.size() >= maxEntries) {
                snap.truncated = true;
                return snap;
            }
            const QString name = fi.fileName();
            if (name.isEmpty() || isExcludedName(name))
                continue;
            // Skip hidden dotfiles/dirs inside roots (keep user folders clean).
            if (name.startsWith(QLatin1Char('.')))
                continue;

            const bool isDir = fi.isDir();
            const QString relPath = cur.relPrefix.isEmpty()
                ? name
                : (cur.relPrefix + QLatin1Char('/') + name);

            const QByteArray relUtf8 = relPath.toUtf8();
            const QByteArray nameUtf8 = name.toUtf8();
            const QByteArray lowerUtf8 = name.toLower().toUtf8();

            if (relUtf8.size() > 65000 || nameUtf8.size() > 4096 ||
                relUtf8.size() < nameUtf8.size() ||
                snap.pathArena.size() > 64 * 1024 * 1024) {
                continue;
            }

            FileArenaEntry entry;
            entry.pathOffset = static_cast<quint32>(snap.pathArena.size());
            entry.pathLen = static_cast<quint16>(relUtf8.size());
            entry.nameOffset = static_cast<quint16>(relUtf8.size() - nameUtf8.size());
            entry.rootIndex = cur.rootIndex;
            entry.isDir = isDir ? 1 : 0;
            entry.depth = cur.depth;

            snap.pathArena.append(relUtf8);
            // Store lowercased name bytes aligned right at pathOffset + nameOffset is risky if UTF-8
            // lowercasing changes byte length; use exact length or keep lowercase in separate lookup?
            // Most filenames are ASCII/same-length; handle mismatch safely by padding or fallback.
            if (lowerUtf8.size() == nameUtf8.size())
                snap.lowerNameArena.append(lowerUtf8);
            else
                snap.lowerNameArena.append(nameUtf8);

            snap.entries.push_back(entry);

            if (isDir && cur.depth + 1 < kMaxDepth) {
                stack.push_back({fi.absoluteFilePath(), relPath, cur.rootIndex, static_cast<quint16>(cur.depth + 1)});
            }
        }
    }

    return snap;
}

QVector<FileHit> FileIndex::search(const FileIndexSnapshot &snap,
                                   const QString &query,
                                   int maxResults) {
    QVector<FileHit> hits;
    if (snap.entries.isEmpty() || maxResults <= 0)
        return hits;

    const QString trimmed = query.trimmed().toLower();
    if (trimmed.isEmpty()) {
        // Show top shallow entries quickly in file prefix mode.
        const int limit = std::min(maxResults, static_cast<int>(snap.entries.size()));
        hits.reserve(limit);
        for (int i = 0; i < snap.entries.size() && hits.size() < limit; ++i) {
            if (snap.entries.at(i).depth <= 1) {
                hits.push_back({
                    snap.fullPathAt(i),
                    snap.nameAt(i),
                    snap.parentDirAt(i),
                    snap.entries.at(i).isDir != 0,
                    100 - snap.entries.at(i).depth * 10,
                });
            }
        }
        return hits;
    }

    const QStringList tokenStrings = trimmed.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    QVector<QByteArray> tokens;
    tokens.reserve(tokenStrings.size());
    for (const QString &t : tokenStrings)
        tokens.push_back(t.toUtf8());

    // Compute running offsets into lowerNameArena (sum of name lengths).
    // Since name lengths are (pathLen - nameOffset), keep a rolling cursor for O(N) zero-alloc scan!
    struct Candidate {
        int index;
        int score;
    };
    QVector<Candidate> best;
    best.reserve(std::min(maxResults * 4, 256));

    const char *pathBase = snap.pathArena.constData();
    const char *lowerBase = snap.lowerNameArena.constData();
    int lowerCursor = 0;

    for (int i = 0; i < snap.entries.size(); ++i) {
        const FileArenaEntry &e = snap.entries.at(i);
        const int nameLen = static_cast<int>(e.pathLen) - static_cast<int>(e.nameOffset);
        const char *namePtr = lowerBase + lowerCursor;
        lowerCursor += nameLen;

        int total = 0;
        bool matchedAll = true;
        QByteArray lowerPathCache;

        for (const QByteArray &tok : tokens) {
            int pos = -1;
            if (containsLowerAscii(namePtr, nameLen, tok.constData(), static_cast<int>(tok.size()), &pos)) {
                if (tok.size() == nameLen)
                    total += 220;
                else if (pos == 0)
                    total += 160;
                else if (pos > 0 && (namePtr[pos - 1] == '-' || namePtr[pos - 1] == '_' ||
                                     namePtr[pos - 1] == '.' || namePtr[pos - 1] == ' '))
                    total += 130;
                else
                    total += 90;
            } else {
                // Fall back to relative path match only when basename missed.
                if (lowerPathCache.isEmpty()) {
                    lowerPathCache = QByteArray::fromRawData(pathBase + e.pathOffset, e.pathLen).toLower();
                }
                if (lowerPathCache.contains(tok)) {
                    total += 35;
                } else {
                    matchedAll = false;
                    break;
                }
            }
        }
        if (!matchedAll || total <= 0)
            continue;

        // Slight preference for shallower files & actual files over directories.
        total += std::max(0, 12 - static_cast<int>(e.depth) * 2);
        if (!e.isDir)
            total += 4;

        best.push_back({i, total});
    }

    const int keep = std::min(maxResults, static_cast<int>(best.size()));
    if (keep <= 0)
        return hits;

    std::partial_sort(best.begin(), best.begin() + keep, best.end(),
                      [&snap](const Candidate &a, const Candidate &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return snap.entries.at(a.index).pathLen < snap.entries.at(b.index).pathLen;
    });

    hits.reserve(keep);
    for (int i = 0; i < keep; ++i) {
        const Candidate &c = best.at(i);
        const FileArenaEntry &e = snap.entries.at(c.index);
        hits.push_back({
            snap.fullPathAt(c.index),
            snap.nameAt(c.index),
            snap.parentDirAt(c.index),
            e.isDir != 0,
            c.score,
        });
    }
    return hits;
}

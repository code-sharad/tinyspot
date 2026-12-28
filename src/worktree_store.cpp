#include "worktree_store.h"

#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QSet>

#include <utility>

namespace {

bool isHexString(const QString &value) {
    if (value.isEmpty())
        return false;
    for (const QChar ch : value) {
        const bool isHex = (ch >= QLatin1Char('0') && ch <= QLatin1Char('9'))
                           || (ch >= QLatin1Char('a') && ch <= QLatin1Char('f'))
                           || (ch >= QLatin1Char('A') && ch <= QLatin1Char('F'));
        if (!isHex)
            return false;
    }
    return true;
}

QString normalizeHexAddress(const QString &addr) {
    const QString trimmed = addr.trimmed();
    if (trimmed.size() < 3 || !trimmed.startsWith(QLatin1String("0x")))
        return {};
    if (!isHexString(trimmed.mid(2)))
        return {};
    return trimmed.toLower();
}

QString readTrimmedHeadFile(const QString &headPath) {
    QFile headFile(headPath);
    if (!headFile.open(QIODevice::ReadOnly))
        return {};
    return QString::fromUtf8(headFile.read(1024)).trimmed();
}

} // namespace

WorktreeStore::WorktreeStore(const QString &configPath)
    : m_configPath(configPath.isEmpty() ? defaultConfigPath() : configPath) {
}

QString WorktreeStore::defaultConfigPath() {
    const QString xdgConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = xdgConfig.isEmpty()
                             ? (QDir::homePath() + QStringLiteral("/.config"))
                             : xdgConfig;
    return QDir::cleanPath(base + QStringLiteral("/omarchy-launcher/worktrees.json"));
}

QString WorktreeStore::canonicalizePath(const QString &path) {
    QString p = path.trimmed();
    if (p.isEmpty())
        return {};

    if (p == QLatin1Char('~')) {
        p = QDir::homePath();
    } else if (p.startsWith(QStringLiteral("~/"))) {
        p = QDir::homePath() + p.mid(1);
    }

    const QFileInfo info(p);
    const QString canon = info.canonicalFilePath();
    if (!canon.isEmpty())
        return canon;

    return QDir::cleanPath(info.absoluteFilePath());
}

QString WorktreeStore::detectGitBranch(const QString &worktreePath) {
    if (worktreePath.isEmpty())
        return {};

    const QDir wtDir(worktreePath);
    const QFileInfo gitInfo(wtDir.filePath(QStringLiteral(".git")));
    if (!gitInfo.exists())
        return {};

    QString headPath;
    if (gitInfo.isDir()) {
        headPath = QDir(gitInfo.filePath()).filePath(QStringLiteral("HEAD"));
    } else if (gitInfo.isFile()) {
        QFile gitFile(gitInfo.filePath());
        if (!gitFile.open(QIODevice::ReadOnly))
            return {};
        const QString content = QString::fromUtf8(gitFile.read(4096));
        const qsizetype nl = content.indexOf(QLatin1Char('\n'));
        const QString firstLine = (nl >= 0 ? content.left(nl) : content).trimmed();
        constexpr QLatin1String kGitDirPrefix("gitdir:");
        if (!firstLine.startsWith(kGitDirPrefix))
            return {};
        QString gitDir = firstLine.mid(kGitDirPrefix.size()).trimmed();
        if (gitDir.isEmpty())
            return {};
        if (QDir::isRelativePath(gitDir))
            gitDir = wtDir.filePath(gitDir);
        gitDir = QDir::cleanPath(gitDir);
        headPath = QDir(gitDir).filePath(QStringLiteral("HEAD"));
    } else {
        return {};
    }

    const QString head = readTrimmedHeadFile(headPath);
    if (head.isEmpty())
        return {};

    constexpr QLatin1String kRefHeadsPrefix("ref: refs/heads/");
    if (head.startsWith(kRefHeadsPrefix))
        return head.mid(kRefHeadsPrefix.size()).trimmed();

    constexpr QLatin1String kRefPrefix("ref: ");
    if (head.startsWith(kRefPrefix))
        return head.mid(kRefPrefix.size()).trimmed();

    if (head.size() >= 7 && isHexString(head))
        return QStringLiteral("detached@") + head.left(7);

    return {};
}

int WorktreeStore::indexOfPath(const QString &path) const {
    const QString canon = canonicalizePath(path);
    if (canon.isEmpty())
        return -1;
    for (qsizetype i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).canonicalPath == canon)
            return static_cast<int>(i);
    }
    return -1;
}

bool WorktreeStore::load(QString *errorOut) {
    QFile file(m_configPath);
    if (!file.exists()) {
        m_entries.clear();
        return true;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open worktree config %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid worktree JSON in %1: %2")
                            .arg(m_configPath, parseError.errorString());
        return false;
    }

    if (!doc.isObject()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid worktree JSON: expected top-level object");
        return false;
    }

    const QJsonObject root = doc.object();
    const QJsonValue versionVal = root.value(QStringLiteral("version"));
    if (!versionVal.isDouble() || versionVal.toInt(-1) != 1) {
        if (errorOut)
            *errorOut = QStringLiteral("Unsupported or missing worktree config version");
        return false;
    }

    const QJsonValue worktreesVal = root.value(QStringLiteral("worktrees"));
    if (!worktreesVal.isArray()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid worktree JSON: expected 'worktrees' array");
        return false;
    }

    const QJsonArray arr = worktreesVal.toArray();
    QVector<WorktreeEntry> loaded;
    loaded.reserve(arr.size());
    QSet<QString> seenPaths;

    for (const QJsonValue &val : arr) {
        if (!val.isObject())
            continue;
        const QJsonObject obj = val.toObject();
        const QString canon = canonicalizePath(obj.value(QStringLiteral("path")).toString());
        if (canon.isEmpty() || seenPaths.contains(canon))
            continue;
        seenPaths.insert(canon);

        WorktreeEntry entry;
        entry.canonicalPath = canon;
        entry.name = obj.value(QStringLiteral("name")).toString().trimmed();
        if (entry.name.isEmpty()) {
            entry.name = QFileInfo(canon).fileName();
            if (entry.name.isEmpty())
                entry.name = canon;
        }
        entry.repoName = obj.value(QStringLiteral("repoName")).toString().trimmed();
        // Never restore session-only window links (editorAddress, terminalAddress) from disk.
        loaded.push_back(std::move(entry));
    }

    m_entries = std::move(loaded);
    refreshBranches();
    return true;
}

bool WorktreeStore::save(QString *errorOut) const {
    const QFileInfo fi(m_configPath);
    const QString parentDir = fi.absolutePath();
    if (!parentDir.isEmpty() && !QDir().mkpath(parentDir)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to create worktree config directory: %1").arg(parentDir);
        return false;
    }

    QJsonArray arr;
    for (const WorktreeEntry &entry : m_entries) {
        if (entry.canonicalPath.isEmpty())
            continue;
        QJsonObject obj;
        obj.insert(QStringLiteral("path"), entry.canonicalPath);
        obj.insert(QStringLiteral("name"), entry.name);
        obj.insert(QStringLiteral("repoName"), entry.repoName);
        arr.append(obj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("worktrees"), arr);

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);

    QSaveFile file(m_configPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open worktree config for writing %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    constexpr QFileDevice::Permissions ownerOnly =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    file.setPermissions(ownerOnly);

    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        if (errorOut)
            *errorOut = QStringLiteral("Failed to write worktree config %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    if (!file.commit()) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to commit worktree config %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    QFile::setPermissions(m_configPath, ownerOnly);
    return true;
}

bool WorktreeStore::upsertWorktree(const QString &path,
                                   const QString &name,
                                   const QString &repoName,
                                   QString *errorOut) {
    const QString canon = canonicalizePath(path);
    if (canon.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Worktree path cannot be empty");
        return false;
    }

    const QFileInfo info(canon);
    if (!info.exists() || !info.isDir()) {
        if (errorOut)
            *errorOut = QStringLiteral("Worktree path must be an existing directory: %1").arg(canon);
        return false;
    }

    QString effectiveName = name.trimmed();
    if (effectiveName.isEmpty())
        effectiveName = QFileInfo(canon).fileName();
    if (effectiveName.isEmpty())
        effectiveName = canon;

    const QString trimmedRepo = repoName.trimmed();
    const QString branch = detectGitBranch(canon);

    const int idx = indexOfPath(canon);
    if (idx >= 0) {
        WorktreeEntry &existing = m_entries[idx];
        existing.name = effectiveName;
        existing.repoName = trimmedRepo;
        existing.branch = branch;
        return true;
    }

    WorktreeEntry entry;
    entry.canonicalPath = canon;
    entry.name = effectiveName;
    entry.repoName = trimmedRepo;
    entry.branch = branch;
    m_entries.push_back(std::move(entry));
    return true;
}

bool WorktreeStore::removeWorktree(const QString &path) {
    const int idx = indexOfPath(path);
    if (idx < 0)
        return false;
    m_entries.removeAt(idx);
    return true;
}

bool WorktreeStore::linkWindow(const QString &path,
                               const QString &role,
                               const QString &windowAddress,
                               QString *errorOut) {
    const QString canon = canonicalizePath(path);
    if (canon.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Worktree path cannot be empty");
        return false;
    }

    if (role != QLatin1String("editor") && role != QLatin1String("terminal")) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid link role: expected 'editor' or 'terminal'");
        return false;
    }

    const QString normalizedAddr = normalizeHexAddress(windowAddress);
    if (normalizedAddr.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid Hyprland window address");
        return false;
    }

    const int idx = indexOfPath(canon);
    if (idx < 0) {
        if (errorOut)
            *errorOut = QStringLiteral("Worktree not registered");
        return false;
    }

    if (role == QLatin1String("editor"))
        m_entries[idx].editorAddress = normalizedAddr;
    else
        m_entries[idx].terminalAddress = normalizedAddr;

    return true;
}

bool WorktreeStore::unlinkWindow(const QString &path, const QString &role) {
    const int idx = indexOfPath(path);
    if (idx < 0)
        return false;

    if (role == QLatin1String("editor")) {
        if (m_entries[idx].editorAddress.isEmpty())
            return false;
        m_entries[idx].editorAddress.clear();
        return true;
    }

    if (role == QLatin1String("terminal")) {
        if (m_entries[idx].terminalAddress.isEmpty())
            return false;
        m_entries[idx].terminalAddress.clear();
        return true;
    }

    return false;
}

QStringList WorktreeStore::pruneStaleLinks(const QVector<HyprlandWindow> &liveWindows) {
    QSet<QString> liveAddresses;
    liveAddresses.reserve(liveWindows.size());
    for (const HyprlandWindow &win : liveWindows) {
        const QString normalized = normalizeHexAddress(win.address);
        if (!normalized.isEmpty()) {
            liveAddresses.insert(normalized);
        } else {
            const QString fallback = win.address.trimmed().toLower();
            if (!fallback.isEmpty())
                liveAddresses.insert(fallback);
        }
    }

    QStringList pruned;
    for (WorktreeEntry &entry : m_entries) {
        const QString label = entry.name.isEmpty() ? entry.canonicalPath : entry.name;
        const QString target = entry.branch.isEmpty()
                                   ? label
                                   : QStringLiteral("%1 (%2)").arg(label, entry.branch);

        if (!entry.editorAddress.isEmpty()
            && !liveAddresses.contains(entry.editorAddress.trimmed().toLower())) {
            entry.editorAddress.clear();
            pruned.append(QStringLiteral("%1 editor window closed").arg(target));
        }

        if (!entry.terminalAddress.isEmpty()
            && !liveAddresses.contains(entry.terminalAddress.trimmed().toLower())) {
            entry.terminalAddress.clear();
            pruned.append(QStringLiteral("%1 terminal window closed").arg(target));
        }
    }

    return pruned;
}

void WorktreeStore::refreshBranches() {
    for (WorktreeEntry &entry : m_entries)
        entry.branch = detectGitBranch(entry.canonicalPath);
}

void WorktreeStore::restoreEntries(const QVector<WorktreeEntry> &entries) {
    m_entries = entries;
}

void WorktreeStore::setEntriesForTest(const QVector<WorktreeEntry> &entries) {
    m_entries = entries;
}

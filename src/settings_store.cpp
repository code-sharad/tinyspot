#include "settings_store.h"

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
#include <algorithm>

namespace {

bool isSafeThemeId(const QString &id) {
    if (id == QLatin1String("system") || id == QLatin1String("dark") || id == QLatin1String("light"))
        return true;
    constexpr QLatin1String kPrefix("omarchy:");
    if (!id.startsWith(kPrefix))
        return false;
    const QString slug = id.mid(kPrefix.size());
    if (slug.isEmpty() || slug.size() > 80 || slug.startsWith(QLatin1Char('.')))
        return false;
    for (QChar ch : slug) {
        const bool ok = (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
                        (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z')) ||
                        (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
                        ch == QLatin1Char('-') || ch == QLatin1Char('_') || ch == QLatin1Char('.');
        if (!ok)
            return false;
    }
    return true;
}

QString sanitizeCustomPath(const QString &raw) {
    QString p = raw.trimmed();
    if (p.isEmpty() || p.size() > 1024)
        return {};
    if (p == QLatin1Char('~'))
        p = QDir::homePath();
    else if (p.startsWith(QLatin1String("~/")))
        p = QDir::homePath() + p.mid(1);
    if (!QDir::isAbsolutePath(p))
        return {};
    return QDir::cleanPath(p);
}

} // namespace

QString LauncherSettings::normalizeBookmarkPrefix(const QString &raw) {
    QString out;
    out.reserve(raw.size());
    for (QChar ch : raw.trimmed().toLower()) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char(':') || ch == QLatin1Char('/') || ch == QLatin1Char('!')) {
            out.append(ch);
            if (out.size() >= 6)
                break;
        }
    }
    return out.isEmpty() ? QStringLiteral("br") : out;
}

bool LauncherSettings::isSafeBrowserId(const QString &id) {
    if (id.isEmpty() || id.size() > 80)
        return false;
    for (QChar ch : id) {
        const bool ok = (ch >= QLatin1Char('a') && ch <= QLatin1Char('z')) ||
                        (ch >= QLatin1Char('0') && ch <= QLatin1Char('9')) ||
                        ch == QLatin1Char('-') || ch == QLatin1Char('_') ||
                        ch == QLatin1Char(':') || ch == QLatin1Char('.');
        if (!ok)
            return false;
    }
    return !id.contains(QLatin1String(".."));
}

QStringList LauncherSettings::legacyKnownBrowserIds() {
    return {
        QStringLiteral("brave"),
        QStringLiteral("brave-origin"),
        QStringLiteral("chrome"),
        QStringLiteral("chromium"),
        QStringLiteral("firefox"),
        QStringLiteral("zen"),
    };
}

SettingsStore::SettingsStore(const QString &configPath)
    : m_configPath(configPath.isEmpty() ? defaultConfigPath() : configPath) {}

QString SettingsStore::defaultConfigPath() {
    const QString xdgConfig = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString base = xdgConfig.isEmpty()
                             ? (QDir::homePath() + QStringLiteral("/.config"))
                             : xdgConfig;
    return QDir::cleanPath(base + QStringLiteral("/omarchy-launcher/settings.json"));
}

bool SettingsStore::load(QString *errorOut) {
    QFile file(m_configPath);
    if (!file.exists()) {
        m_settings = LauncherSettings::defaults();
        return true;
    }

    if (!file.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open settings %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    constexpr qint64 kMaxSettingsBytes = 256 * 1024;
    if (file.size() > kMaxSettingsBytes) {
        if (errorOut)
            *errorOut = QStringLiteral("Settings file exceeds maximum allowed size");
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid settings JSON in %1: %2")
                            .arg(m_configPath, parseError.errorString());
        return false;
    }

    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt(1);
    if (version != 1 && version != 2) {
        if (errorOut)
            *errorOut = QStringLiteral("Unsupported settings version: %1").arg(version);
        return false;
    }

    LauncherSettings s = LauncherSettings::defaults();

    if (root.contains(QStringLiteral("bookmarksEnabled")))
        s.bookmarksEnabled = root.value(QStringLiteral("bookmarksEnabled")).toBool(s.bookmarksEnabled);
    if (root.contains(QStringLiteral("bookmarkPrefix")))
        s.bookmarkPrefix = LauncherSettings::normalizeBookmarkPrefix(root.value(QStringLiteral("bookmarkPrefix")).toString());
    if (root.contains(QStringLiteral("includeBookmarksInGlobalSearch")))
        s.includeBookmarksInGlobalSearch = root.value(QStringLiteral("includeBookmarksInGlobalSearch")).toBool(s.includeBookmarksInGlobalSearch);
    if (root.contains(QStringLiteral("openBookmarksInSourceBrowser")))
        s.openBookmarksInSourceBrowser = root.value(QStringLiteral("openBookmarksInSourceBrowser")).toBool(s.openBookmarksInSourceBrowser);

    if (root.value(QStringLiteral("disabledBrowsers")).isArray()) {
        QStringList disabled;
        QSet<QString> seen;
        for (const QJsonValue &v : root.value(QStringLiteral("disabledBrowsers")).toArray()) {
            const QString id = v.toString().trimmed().toLower();
            if (LauncherSettings::isSafeBrowserId(id) && !seen.contains(id)) {
                seen.insert(id);
                disabled.push_back(id);
            }
        }
        s.disabledBrowsers = disabled;
    } else if (root.value(QStringLiteral("enabledBrowsers")).isArray()) {
        // Migrate legacy v1 allowlist into opt-out disabledBrowsers for previously known IDs only,
        // so newly discovered browsers default to enabled instead of getting stuck OFF.
        QSet<QString> enabled;
        for (const QJsonValue &v : root.value(QStringLiteral("enabledBrowsers")).toArray()) {
            const QString id = v.toString().trimmed().toLower();
            if (LauncherSettings::isSafeBrowserId(id))
                enabled.insert(id);
        }
        QStringList disabled;
        for (const QString &knownId : LauncherSettings::legacyKnownBrowserIds()) {
            if (!enabled.contains(knownId))
                disabled.push_back(knownId);
        }
        s.disabledBrowsers = disabled;
    }

    if (root.value(QStringLiteral("customBookmarkPaths")).isArray()) {
        QStringList paths;
        QSet<QString> seen;
        for (const QJsonValue &v : root.value(QStringLiteral("customBookmarkPaths")).toArray()) {
            const QString p = sanitizeCustomPath(v.toString());
            if (!p.isEmpty() && !seen.contains(p) && paths.size() < 20) {
                seen.insert(p);
                paths.push_back(p);
            }
        }
        s.customBookmarkPaths = paths;
    }

    if (root.contains(QStringLiteral("themeId"))) {
        const QString tid = root.value(QStringLiteral("themeId")).toString().trimmed();
        if (isSafeThemeId(tid))
            s.themeId = tid;
    }
    if (root.contains(QStringLiteral("cornerRadiusOverride"))) {
        const int r = root.value(QStringLiteral("cornerRadiusOverride")).toInt(-1);
        s.cornerRadiusOverride = (r < 0) ? -1 : std::clamp(r, 0, 16);
    }
    if (root.contains(QStringLiteral("compactRows")))
        s.compactRows = root.value(QStringLiteral("compactRows")).toBool(s.compactRows);
    if (root.contains(QStringLiteral("showIcons")))
        s.showIcons = root.value(QStringLiteral("showIcons")).toBool(s.showIcons);
    if (root.contains(QStringLiteral("showSectionHeaders")))
        s.showSectionHeaders = root.value(QStringLiteral("showSectionHeaders")).toBool(s.showSectionHeaders);
    if (root.contains(QStringLiteral("showFooterHints")))
        s.showFooterHints = root.value(QStringLiteral("showFooterHints")).toBool(s.showFooterHints);

    if (root.contains(QStringLiteral("showApps")))
        s.showApps = root.value(QStringLiteral("showApps")).toBool(s.showApps);
    if (root.contains(QStringLiteral("showWindows")))
        s.showWindows = root.value(QStringLiteral("showWindows")).toBool(s.showWindows);
    if (root.contains(QStringLiteral("showSystemControls")))
        s.showSystemControls = root.value(QStringLiteral("showSystemControls")).toBool(s.showSystemControls);
    if (root.contains(QStringLiteral("maxVisibleResults")))
        s.maxVisibleResults = std::clamp(root.value(QStringLiteral("maxVisibleResults")).toInt(s.maxVisibleResults), 5, 50);
    if (root.contains(QStringLiteral("closeOnBlur")))
        s.closeOnBlur = root.value(QStringLiteral("closeOnBlur")).toBool(s.closeOnBlur);
    if (root.contains(QStringLiteral("clearQueryOnOpen")))
        s.clearQueryOnOpen = root.value(QStringLiteral("clearQueryOnOpen")).toBool(s.clearQueryOnOpen);
    if (root.contains(QStringLiteral("restoreFocusOnCancel")))
        s.restoreFocusOnCancel = root.value(QStringLiteral("restoreFocusOnCancel")).toBool(s.restoreFocusOnCancel);

    m_settings = std::move(s);
    return true;
}

bool SettingsStore::save(QString *errorOut) const {
    const QFileInfo fi(m_configPath);
    const QString parentDir = fi.absolutePath();
    if (!parentDir.isEmpty() && !QDir().mkpath(parentDir)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to create settings directory: %1").arg(parentDir);
        return false;
    }

    QJsonArray disabledArr;
    for (const QString &b : m_settings.disabledBrowsers) {
        if (LauncherSettings::isSafeBrowserId(b))
            disabledArr.append(b);
    }
    QJsonArray customArr;
    for (const QString &p : m_settings.customBookmarkPaths) {
        const QString clean = sanitizeCustomPath(p);
        if (!clean.isEmpty())
            customArr.append(clean);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 2);

    root.insert(QStringLiteral("bookmarksEnabled"), m_settings.bookmarksEnabled);
    root.insert(QStringLiteral("bookmarkPrefix"), LauncherSettings::normalizeBookmarkPrefix(m_settings.bookmarkPrefix));
    root.insert(QStringLiteral("includeBookmarksInGlobalSearch"), m_settings.includeBookmarksInGlobalSearch);
    root.insert(QStringLiteral("openBookmarksInSourceBrowser"), m_settings.openBookmarksInSourceBrowser);
    root.insert(QStringLiteral("disabledBrowsers"), disabledArr);
    root.insert(QStringLiteral("customBookmarkPaths"), customArr);

    root.insert(QStringLiteral("themeId"), isSafeThemeId(m_settings.themeId) ? m_settings.themeId : QStringLiteral("system"));
    root.insert(QStringLiteral("cornerRadiusOverride"),
                m_settings.cornerRadiusOverride < 0 ? -1 : std::clamp(m_settings.cornerRadiusOverride, 0, 16));
    root.insert(QStringLiteral("compactRows"), m_settings.compactRows);
    root.insert(QStringLiteral("showIcons"), m_settings.showIcons);
    root.insert(QStringLiteral("showSectionHeaders"), m_settings.showSectionHeaders);
    root.insert(QStringLiteral("showFooterHints"), m_settings.showFooterHints);

    root.insert(QStringLiteral("showApps"), m_settings.showApps);
    root.insert(QStringLiteral("showWindows"), m_settings.showWindows);
    root.insert(QStringLiteral("showSystemControls"), m_settings.showSystemControls);
    root.insert(QStringLiteral("maxVisibleResults"), std::clamp(m_settings.maxVisibleResults, 5, 50));
    root.insert(QStringLiteral("closeOnBlur"), m_settings.closeOnBlur);
    root.insert(QStringLiteral("clearQueryOnOpen"), m_settings.clearQueryOnOpen);
    root.insert(QStringLiteral("restoreFocusOnCancel"), m_settings.restoreFocusOnCancel);

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);

    QSaveFile file(m_configPath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to write settings %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    constexpr QFileDevice::Permissions ownerOnly =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    file.setPermissions(ownerOnly);

    if (file.write(payload) != payload.size()) {
        file.cancelWriting();
        if (errorOut)
            *errorOut = QStringLiteral("Failed to write settings %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    if (!file.commit()) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to commit settings %1: %2")
                            .arg(m_configPath, file.errorString());
        return false;
    }

    QFile::setPermissions(m_configPath, ownerOnly);
    return true;
}

void SettingsStore::reset() {
    m_settings = LauncherSettings::defaults();
}

void SettingsStore::setSettings(const LauncherSettings &settings) {
    m_settings = settings;
    m_settings.bookmarkPrefix = LauncherSettings::normalizeBookmarkPrefix(m_settings.bookmarkPrefix);
    m_settings.cornerRadiusOverride = m_settings.cornerRadiusOverride < 0
        ? -1
        : std::clamp(m_settings.cornerRadiusOverride, 0, 16);
    m_settings.maxVisibleResults = std::clamp(m_settings.maxVisibleResults, 5, 50);
    if (!isSafeThemeId(m_settings.themeId))
        m_settings.themeId = QStringLiteral("system");
    QStringList disabled;
    QSet<QString> seenDisabled;
    for (const QString &b : m_settings.disabledBrowsers) {
        const QString clean = b.trimmed().toLower();
        if (LauncherSettings::isSafeBrowserId(clean) && !seenDisabled.contains(clean)) {
            seenDisabled.insert(clean);
            disabled.push_back(clean);
        }
    }
    m_settings.disabledBrowsers = disabled;
    QStringList customPaths;
    QSet<QString> seenPaths;
    for (const QString &raw : m_settings.customBookmarkPaths) {
        const QString clean = sanitizeCustomPath(raw);
        if (!clean.isEmpty() && !seenPaths.contains(clean) && customPaths.size() < 20) {
            seenPaths.insert(clean);
            customPaths.push_back(clean);
        }
    }
    m_settings.customBookmarkPaths = customPaths;
}

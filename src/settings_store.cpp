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
    if (id == QLatin1String("tinyspot") || id == QLatin1String("system") ||
        id == QLatin1String("dark") || id == QLatin1String("light") ||
        id == QLatin1String("t3-dark"))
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

bool isValidAppearanceMode(const QString &mode) {
    return mode == QLatin1String("dark") || mode == QLatin1String("light") ||
           mode == QLatin1String("system");
}

bool isValidSurfaceMode(const QString &mode) {
    return mode == QLatin1String("frosted") || mode == QLatin1String("solid");
}

// Legacy ReUI theme ids fold into the TinySpot Light/Dark variants.
void normalizeLegacyTheme(LauncherSettings &settings) {
    if (settings.themeId == QLatin1String("reui")) {
        settings.themeId = QStringLiteral("tinyspot");
        settings.appearanceMode = QStringLiteral("light");
    } else if (settings.themeId == QLatin1String("reui-dark")) {
        settings.themeId = QStringLiteral("tinyspot");
        settings.appearanceMode = QStringLiteral("dark");
    }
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

QString LauncherSettings::normalizePrefix(const QString &raw, const QString &fallback) {
    QString out;
    out.reserve(raw.size());
    for (QChar ch : raw.trimmed().toLower()) {
        if (ch.isLetterOrNumber() || ch == QLatin1Char(':') || ch == QLatin1Char('/') || ch == QLatin1Char('!')) {
            out.append(ch);
            if (out.size() >= 6)
                break;
        }
    }
    return out.isEmpty() ? fallback : out;
}

QString LauncherSettings::normalizeBookmarkPrefix(const QString &raw) {
    return normalizePrefix(raw, QStringLiteral("br"));
}

QString LauncherSettings::defaultPrefix(PrefixSource source) {
    switch (source) {
    case PrefixSource::Bookmarks:
        return QStringLiteral("br");
    case PrefixSource::Files:
        return QStringLiteral("f");
    case PrefixSource::Clipboard:
        return QStringLiteral("cb");
    case PrefixSource::Emoji:
        return QStringLiteral("em");
    case PrefixSource::Google:
        return QStringLiteral("gg");
    }
    return QStringLiteral("br");
}

QString LauncherSettings::prefixLabel(PrefixSource source) {
    switch (source) {
    case PrefixSource::Bookmarks:
        return QStringLiteral("Bookmarks");
    case PrefixSource::Files:
        return QStringLiteral("Files");
    case PrefixSource::Clipboard:
        return QStringLiteral("Clipboard");
    case PrefixSource::Emoji:
        return QStringLiteral("Emoji");
    case PrefixSource::Google:
        return QStringLiteral("Google");
    }
    return QStringLiteral("another source");
}

QString LauncherSettings::normalizePrefixFor(PrefixSource source, const QString &raw) {
    return normalizePrefix(raw, defaultPrefix(source));
}

QString LauncherSettings::prefixValue(const LauncherSettings &settings, PrefixSource source) {
    switch (source) {
    case PrefixSource::Bookmarks:
        return settings.bookmarkPrefix;
    case PrefixSource::Files:
        return settings.filePrefix;
    case PrefixSource::Clipboard:
        return settings.clipboardPrefix;
    case PrefixSource::Emoji:
        return settings.emojiPrefix;
    case PrefixSource::Google:
        return settings.googleSearchPrefix;
    }
    return {};
}

void LauncherSettings::setPrefixValue(LauncherSettings &settings, PrefixSource source, const QString &prefix) {
    switch (source) {
    case PrefixSource::Bookmarks:
        settings.bookmarkPrefix = prefix;
        break;
    case PrefixSource::Files:
        settings.filePrefix = prefix;
        break;
    case PrefixSource::Clipboard:
        settings.clipboardPrefix = prefix;
        break;
    case PrefixSource::Emoji:
        settings.emojiPrefix = prefix;
        break;
    case PrefixSource::Google:
        settings.googleSearchPrefix = prefix;
        break;
    }
}

bool LauncherSettings::findPrefixOwner(const LauncherSettings &settings,
                                       const QString &prefix,
                                       PrefixSource ignore,
                                       PrefixSource *ownerOut) {
    const PrefixSource sources[] = {
        PrefixSource::Bookmarks,
        PrefixSource::Files,
        PrefixSource::Clipboard,
        PrefixSource::Emoji,
        PrefixSource::Google,
    };
    for (PrefixSource source : sources) {
        if (source == ignore)
            continue;
        if (normalizePrefixFor(source, prefixValue(settings, source)) == prefix) {
            if (ownerOut)
                *ownerOut = source;
            return true;
        }
    }
    return false;
}

void LauncherSettings::resolvePrefixCollisions(LauncherSettings &settings) {
    const PrefixSource order[] = {
        PrefixSource::Bookmarks,
        PrefixSource::Files,
        PrefixSource::Clipboard,
        PrefixSource::Emoji,
        PrefixSource::Google,
    };
    QSet<QString> used;
    for (PrefixSource source : order) {
        QString candidate = normalizePrefixFor(source, prefixValue(settings, source));
        if (used.contains(candidate)) {
            const QString fallback = defaultPrefix(source);
            if (!used.contains(fallback)) {
                candidate = fallback;
            } else {
                const QString base = fallback.left(5);
                for (int suffix = 2; suffix < 1000; ++suffix) {
                    const QString next = (base + QString::number(suffix)).left(6);
                    if (!used.contains(next)) {
                        candidate = next;
                        break;
                    }
                }
            }
        }
        used.insert(candidate);
        setPrefixValue(settings, source, candidate);
    }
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
    return QDir::cleanPath(base + QStringLiteral("/tinyspot/settings.json"));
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

    if (root.contains(QStringLiteral("calculatorEnabled")))
        s.calculatorEnabled = root.value(QStringLiteral("calculatorEnabled")).toBool(s.calculatorEnabled);
    if (root.contains(QStringLiteral("fileSearchEnabled")))
        s.fileSearchEnabled = root.value(QStringLiteral("fileSearchEnabled")).toBool(s.fileSearchEnabled);
    if (root.contains(QStringLiteral("filePreviewEnabled")))
        s.filePreviewEnabled = root.value(QStringLiteral("filePreviewEnabled")).toBool(s.filePreviewEnabled);
    if (root.contains(QStringLiteral("filePrefix")))
        s.filePrefix = LauncherSettings::normalizePrefix(root.value(QStringLiteral("filePrefix")).toString(), QStringLiteral("f"));
    if (root.contains(QStringLiteral("includeFilesInGlobalSearch")))
        s.includeFilesInGlobalSearch = root.value(QStringLiteral("includeFilesInGlobalSearch")).toBool(s.includeFilesInGlobalSearch);
    if (root.contains(QStringLiteral("fileSearchRootsConfigured")))
        s.fileSearchRootsConfigured = root.value(QStringLiteral("fileSearchRootsConfigured")).toBool(false);
    if (root.value(QStringLiteral("fileSearchRoots")).isArray()) {
        QStringList roots;
        QSet<QString> seen;
        for (const QJsonValue &v : root.value(QStringLiteral("fileSearchRoots")).toArray()) {
            const QString p = sanitizeCustomPath(v.toString());
            if (!p.isEmpty() && !seen.contains(p) && roots.size() < 10) {
                seen.insert(p);
                roots.push_back(p);
            }
        }
        s.fileSearchRoots = roots;
        // Migrate existing files that stored custom roots without the explicit flag.
        if (!roots.isEmpty())
            s.fileSearchRootsConfigured = true;
    }
    if (root.contains(QStringLiteral("clipboardEnabled")))
        s.clipboardEnabled = root.value(QStringLiteral("clipboardEnabled")).toBool(s.clipboardEnabled);
    if (root.contains(QStringLiteral("clipboardPrefix")))
        s.clipboardPrefix = LauncherSettings::normalizePrefix(root.value(QStringLiteral("clipboardPrefix")).toString(), QStringLiteral("cb"));
    if (root.contains(QStringLiteral("emojiEnabled")))
        s.emojiEnabled = root.value(QStringLiteral("emojiEnabled")).toBool(s.emojiEnabled);
    if (root.contains(QStringLiteral("emojiPrefix")))
        s.emojiPrefix = LauncherSettings::normalizePrefix(root.value(QStringLiteral("emojiPrefix")).toString(), QStringLiteral("em"));
    if (root.contains(QStringLiteral("googleSearchEnabled")))
        s.googleSearchEnabled = root.value(QStringLiteral("googleSearchEnabled")).toBool(s.googleSearchEnabled);
    if (root.contains(QStringLiteral("googleSearchPrefix")))
        s.googleSearchPrefix = LauncherSettings::normalizePrefix(root.value(QStringLiteral("googleSearchPrefix")).toString(), QStringLiteral("gg"));
    if (root.contains(QStringLiteral("googleSuggestionsEnabled")))
        s.googleSuggestionsEnabled = root.value(QStringLiteral("googleSuggestionsEnabled")).toBool(s.googleSuggestionsEnabled);
    if (root.contains(QStringLiteral("adaptiveRankingEnabled")))
        s.adaptiveRankingEnabled = root.value(QStringLiteral("adaptiveRankingEnabled")).toBool(s.adaptiveRankingEnabled);

    if (root.contains(QStringLiteral("themeId"))) {
        const QString tid = root.value(QStringLiteral("themeId")).toString().trimmed();
        if (isSafeThemeId(tid))
            s.themeId = tid;
    }
    if (root.contains(QStringLiteral("appearanceMode"))) {
        const QString mode = root.value(QStringLiteral("appearanceMode")).toString().trimmed().toLower();
        if (isValidAppearanceMode(mode))
            s.appearanceMode = mode;
    }
    if (root.contains(QStringLiteral("surfaceMode"))) {
        const QString mode = root.value(QStringLiteral("surfaceMode")).toString().trimmed().toLower();
        if (isValidSurfaceMode(mode))
            s.surfaceMode = mode;
    }
    normalizeLegacyTheme(s);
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
    if (root.contains(QStringLiteral("showFooterStrip")))
        s.showFooterStrip = root.value(QStringLiteral("showFooterStrip")).toBool(s.showFooterStrip);

    if (root.contains(QStringLiteral("hasCompletedOnboarding")))
        s.hasCompletedOnboarding = root.value(QStringLiteral("hasCompletedOnboarding")).toBool(true);
    else
        s.hasCompletedOnboarding = true; // Existing users upgrading skip automatic onboarding.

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

    LauncherSettings::resolvePrefixCollisions(s);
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

    QJsonArray fileRootsArr;
    for (const QString &p : m_settings.fileSearchRoots) {
        const QString clean = sanitizeCustomPath(p);
        if (!clean.isEmpty())
            fileRootsArr.append(clean);
    }

    root.insert(QStringLiteral("calculatorEnabled"), m_settings.calculatorEnabled);
    root.insert(QStringLiteral("fileSearchEnabled"), m_settings.fileSearchEnabled);
    root.insert(QStringLiteral("filePreviewEnabled"), m_settings.filePreviewEnabled);
    root.insert(QStringLiteral("filePrefix"), LauncherSettings::normalizePrefix(m_settings.filePrefix, QStringLiteral("f")));
    root.insert(QStringLiteral("includeFilesInGlobalSearch"), m_settings.includeFilesInGlobalSearch);
    root.insert(QStringLiteral("fileSearchRootsConfigured"), m_settings.fileSearchRootsConfigured);
    root.insert(QStringLiteral("fileSearchRoots"), fileRootsArr);
    root.insert(QStringLiteral("clipboardEnabled"), m_settings.clipboardEnabled);
    root.insert(QStringLiteral("clipboardPrefix"), LauncherSettings::normalizePrefix(m_settings.clipboardPrefix, QStringLiteral("cb")));
    root.insert(QStringLiteral("emojiEnabled"), m_settings.emojiEnabled);
    root.insert(QStringLiteral("emojiPrefix"), LauncherSettings::normalizePrefix(m_settings.emojiPrefix, QStringLiteral("em")));
    root.insert(QStringLiteral("googleSearchEnabled"), m_settings.googleSearchEnabled);
    root.insert(QStringLiteral("googleSearchPrefix"), LauncherSettings::normalizePrefix(m_settings.googleSearchPrefix, QStringLiteral("gg")));
    root.insert(QStringLiteral("googleSuggestionsEnabled"), m_settings.googleSuggestionsEnabled);
    root.insert(QStringLiteral("adaptiveRankingEnabled"), m_settings.adaptiveRankingEnabled);

    root.insert(QStringLiteral("themeId"), isSafeThemeId(m_settings.themeId) ? m_settings.themeId : QStringLiteral("tinyspot"));
    root.insert(QStringLiteral("appearanceMode"), isValidAppearanceMode(m_settings.appearanceMode) ? m_settings.appearanceMode : QStringLiteral("dark"));
    root.insert(QStringLiteral("surfaceMode"), isValidSurfaceMode(m_settings.surfaceMode) ? m_settings.surfaceMode : QStringLiteral("frosted"));
    root.insert(QStringLiteral("cornerRadiusOverride"),
                m_settings.cornerRadiusOverride < 0 ? -1 : std::clamp(m_settings.cornerRadiusOverride, 0, 16));
    root.insert(QStringLiteral("compactRows"), m_settings.compactRows);
    root.insert(QStringLiteral("showIcons"), m_settings.showIcons);
    root.insert(QStringLiteral("showSectionHeaders"), m_settings.showSectionHeaders);
    root.insert(QStringLiteral("showFooterStrip"), m_settings.showFooterStrip);

    root.insert(QStringLiteral("hasCompletedOnboarding"), m_settings.hasCompletedOnboarding);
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
    LauncherSettings::resolvePrefixCollisions(m_settings);
    m_settings.cornerRadiusOverride = m_settings.cornerRadiusOverride < 0
        ? -1
        : std::clamp(m_settings.cornerRadiusOverride, 0, 16);
    m_settings.maxVisibleResults = std::clamp(m_settings.maxVisibleResults, 5, 50);
    normalizeLegacyTheme(m_settings);
    if (!isSafeThemeId(m_settings.themeId))
        m_settings.themeId = QStringLiteral("tinyspot");
    m_settings.appearanceMode = m_settings.appearanceMode.trimmed().toLower();
    if (!isValidAppearanceMode(m_settings.appearanceMode))
        m_settings.appearanceMode = QStringLiteral("dark");
    m_settings.surfaceMode = m_settings.surfaceMode.trimmed().toLower();
    if (!isValidSurfaceMode(m_settings.surfaceMode))
        m_settings.surfaceMode = QStringLiteral("frosted");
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
    QStringList fileRoots;
    QSet<QString> seenFileRoots;
    for (const QString &raw : m_settings.fileSearchRoots) {
        const QString clean = sanitizeCustomPath(raw);
        if (!clean.isEmpty() && !seenFileRoots.contains(clean) && fileRoots.size() < 10) {
            seenFileRoots.insert(clean);
            fileRoots.push_back(clean);
        }
    }
    m_settings.fileSearchRoots = fileRoots;
    if (!m_settings.fileSearchRoots.isEmpty())
        m_settings.fileSearchRootsConfigured = true;
}

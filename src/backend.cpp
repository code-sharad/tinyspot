#include "backend.h"
#include "bookmarks.h"
#include "desktop_apps.h"
#include "hyprland.h"
#include "omarchy_controls.h"
#include "settings_store.h"
#include "worktree_store.h"

#include <QClipboard>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QThreadPool>
#include <QVariantMap>
#include <algorithm>
#include <chrono>

namespace {

qint64 monotonicNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

QString shortAddress(const QString &addr) {
    if (addr.size() <= 6)
        return addr;
    return addr.right(6);
}

QString windowSummary(const HyprlandWindow &w) {
    QStringList parts;
    if (w.workspaceId > 0)
        parts.push_back(QStringLiteral("ws %1").arg(w.workspaceId));
    if (!w.windowClass.isEmpty())
        parts.push_back(w.windowClass);
    if (!w.title.isEmpty())
        parts.push_back(w.title);
    return parts.join(QStringLiteral(" · "));
}

} // namespace

Backend::Backend(const QString &backendName, QObject *parent)
    : Backend(backendName, Mode::Sample, parent) {}

Backend::Backend(const QString &backendName, Mode mode, QObject *parent)
    : QObject(parent)
    , m_mode(mode)
    , m_hyprland(new HyprlandAdapter(this))
    , m_worktrees(new WorktreeStore())
    , m_controls(new OmarchyControls(QString(), this))
    , m_settings(new SettingsStore())
    , m_backendName(backendName) {
    if (m_mode == Mode::Sample) {
        // Initialize browser metadata list for Settings UI without reading user profiles in tests.
        for (const QString &id : LauncherSettings::legacyKnownBrowserIds()) {
            BrowserBookmarkSource src;
            src.id = id;
            src.displayName = BookmarksImporter::browserDisplayName(id);
            src.shortName = BookmarksImporter::browserShortName(id);
            src.enabled = !m_settings->settings().disabledBrowsers.contains(id);
            m_bookmarkSources.push_back(std::move(src));
        }
        rebuildBookmarkSourcesVariant();
        m_entries = sampleEntries();
        recomputeFilter(false);
    } else {
        m_settings->load();
        m_bookmarkWatcher = new QFileSystemWatcher(this);
        m_bookmarkWatchTimer = new QTimer(this);
        m_bookmarkWatchTimer->setSingleShot(true);
        m_bookmarkWatchTimer->setInterval(1000);
        connect(m_bookmarkWatchTimer, &QTimer::timeout, this, &Backend::rescanBookmarks);
        connect(m_bookmarkWatcher, &QFileSystemWatcher::fileChanged, this, [this](const QString &) {
            if (m_bookmarkWatchTimer)
                m_bookmarkWatchTimer->start();
        });
        connect(m_bookmarkWatcher, &QFileSystemWatcher::directoryChanged, this, [this](const QString &) {
            if (m_bookmarkWatchTimer)
                m_bookmarkWatchTimer->start();
        });

        connect(m_hyprland, &HyprlandAdapter::windowsChanged, this, [this]() {
            const QStringList pruned = m_worktrees->pruneStaleLinks(m_hyprland->windows());
            if (!pruned.isEmpty())
                setStatusBanner(pruned.join(QStringLiteral(" · ")));
            rebuildEntries(true);
        });
        connect(m_hyprland, &HyprlandAdapter::availabilityChanged, this, [this]() {
            if (!m_hyprland->available())
                setStatusBanner(QStringLiteral("Window search unavailable"));
            else if (m_statusBanner == QStringLiteral("Window search unavailable"))
                setStatusBanner({});
            rebuildEntries(true);
        });
        connect(m_controls, &OmarchyControls::nightLightChanged, this, [this]() {
            m_nightLightOn = m_controls->nightLight().enabled;
            rebuildEntries(true);
        });
        m_worktrees->load();
        reloadDesktopApps();
        refreshLiveState();
        rebuildEntries(false);
        // Kick off non-blocking background bookmark discovery & scan.
        rescanBookmarks();
    }
}

Backend::~Backend() {
    m_bookmarkScanGen.fetch_add(1, std::memory_order_relaxed);
    delete m_worktrees;
    m_worktrees = nullptr;
    delete m_settings;
    m_settings = nullptr;
}

QVector<Entry> Backend::sampleEntries() {
    return {
        {
            QStringLiteral("worktree:atlas-fix-login"),
            QStringLiteral("WORKTREE"),
            QStringLiteral("WT"),
            QStringLiteral("Atlas · fix-login"),
            QStringLiteral("workspace 4 · editor · ~/Work/atlas-fix-login"),
            QStringLiteral("Focus"),
            QStringLiteral("atlas fix login branch editor worktree ws4"),
            {},
            {},
            QStringLiteral("~/Work/atlas-fix-login"),
            4,
            false,
            false,
            300,
            {
                {QStringLiteral("focus-editor"), QStringLiteral("Focus editor window"), QStringLiteral("Switch to workspace 4"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("focus-terminal"), QStringLiteral("Focus linked terminal"), QStringLiteral("Ghostty · fix-login"), QStringLiteral("Alt+T"), {}, {}},
                {QStringLiteral("open-folder"), QStringLiteral("Open worktree folder"), QStringLiteral("~/Work/atlas-fix-login"), QStringLiteral("Alt+O"), {}, {}},
                {QStringLiteral("copy-path"), QStringLiteral("Copy canonical path"), QStringLiteral("/home/user/Work/atlas-fix-login"), QStringLiteral("Alt+C"), {}, {}},
                {QStringLiteral("new-window"), QStringLiteral("Open new editor window"), QStringLiteral("Explicit new instance"), QStringLiteral("Alt+N"), {}, {}},
            },
        },
        {
            QStringLiteral("worktree:atlas-main"),
            QStringLiteral("WORKTREE"),
            QStringLiteral("WT"),
            QStringLiteral("Atlas · main"),
            QStringLiteral("workspace 2 · editor · ~/Work/atlas"),
            QStringLiteral("Focus"),
            QStringLiteral("atlas main branch editor worktree ws2"),
            {},
            {},
            QStringLiteral("~/Work/atlas"),
            2,
            false,
            false,
            300,
            {
                {QStringLiteral("focus-editor"), QStringLiteral("Focus editor window"), QStringLiteral("Switch to workspace 2"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("focus-terminal"), QStringLiteral("Focus linked terminal"), QStringLiteral("Ghostty · main"), QStringLiteral("Alt+T"), {}, {}},
                {QStringLiteral("open-folder"), QStringLiteral("Open worktree folder"), QStringLiteral("~/Work/atlas"), QStringLiteral("Alt+O"), {}, {}},
                {QStringLiteral("copy-path"), QStringLiteral("Copy canonical path"), QStringLiteral("/home/user/Work/atlas"), QStringLiteral("Alt+C"), {}, {}},
            },
        },
        {
            QStringLiteral("window:chrome"),
            QStringLiteral("WINDOW"),
            QStringLiteral("WIN"),
            QStringLiteral("Google Chrome"),
            QStringLiteral("workspace 1 · 5 tabs · localhost:3000"),
            QStringLiteral("Focus"),
            QStringLiteral("chrome browser web tabs localhost ws1"),
            {},
            {},
            {},
            1,
            false,
            false,
            200,
            {
                {QStringLiteral("focus-window"), QStringLiteral("Focus existing window"), QStringLiteral("workspace 1"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("new-window"), QStringLiteral("Open new Chrome window"), QStringLiteral("Launch fresh window"), QStringLiteral("Alt+N"), {}, {}},
                {QStringLiteral("new-incognito"), QStringLiteral("Open incognito window"), QStringLiteral("Private browsing"), QStringLiteral("Alt+I"), {}, {}},
            },
        },
        {
            QStringLiteral("terminal:ghostty-launcher"),
            QStringLiteral("TERMINAL"),
            QStringLiteral("TERM"),
            QStringLiteral("Ghostty · omarchy-launcher"),
            QStringLiteral("workspace 3 · zsh · ~/Work/omarchy-launcher"),
            QStringLiteral("Focus"),
            QStringLiteral("ghostty terminal shell zsh launcher ws3"),
            {},
            {},
            {},
            3,
            false,
            false,
            200,
            {
                {QStringLiteral("focus-term"), QStringLiteral("Focus terminal"), QStringLiteral("workspace 3"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("new-term"), QStringLiteral("Open new terminal"), QStringLiteral("Same working directory"), QStringLiteral("Alt+N"), {}, {}},
                {QStringLiteral("copy-cwd"), QStringLiteral("Copy working directory"), QStringLiteral("~/Work/omarchy-launcher"), QStringLiteral("Alt+C"), {}, {}},
            },
        },
        {
            QStringLiteral("omarchy:night-light"),
            QStringLiteral("OMARCHY"),
            QStringLiteral("SYS"),
            QStringLiteral("Night Light"),
            QStringLiteral("currently off · warm color temperature"),
            QStringLiteral("Toggle"),
            QStringLiteral("night light sunset warm hyprsunset blue omarchy toggle"),
            {},
            {},
            {},
            0,
            false,
            false,
            100,
            {
                {QStringLiteral("toggle"), QStringLiteral("Toggle Night Light"), QStringLiteral("Switch warm tint on or off"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("enable-warm"), QStringLiteral("Enable warm preset (4200K)"), QStringLiteral("Explicit override"), QStringLiteral("Alt+W"), {}, {}},
                {QStringLiteral("reset-auto"), QStringLiteral("Reset schedule"), QStringLiteral("Follow sunset schedule"), QStringLiteral("Alt+R"), {}, {}},
            },
        },
        {
            QStringLiteral("omarchy:theme"),
            QStringLiteral("OMARCHY"),
            QStringLiteral("SYS"),
            QStringLiteral("Theme · Catppuccin"),
            QStringLiteral("desktop appearance · live preview"),
            QStringLiteral("Switch"),
            QStringLiteral("theme appearance colors dark light catppuccin omarchy"),
            {},
            {},
            {},
            0,
            false,
            false,
            100,
            {
                {QStringLiteral("preview"), QStringLiteral("Preview theme"), QStringLiteral("Apply temporarily"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("apply"), QStringLiteral("Apply theme"), QStringLiteral("Persist across apps"), QStringLiteral("Alt+A"), {}, {}},
                {QStringLiteral("restore"), QStringLiteral("Restore previous theme"), QStringLiteral("Cancel preview"), QStringLiteral("Alt+R"), {}, {}},
            },
        },
        {
            QStringLiteral("file:invoice-q4"),
            QStringLiteral("FILE"),
            QStringLiteral("FILE"),
            QStringLiteral("Invoice Q4.pdf"),
            QStringLiteral("~/Documents/Finance · modified yesterday"),
            QStringLiteral("Open"),
            QStringLiteral("invoice q4 pdf document finance yesterday file"),
            {},
            {},
            {},
            0,
            false,
            false,
            50,
            {
                {QStringLiteral("open-file"), QStringLiteral("Open PDF"), QStringLiteral("Default viewer"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("reveal"), QStringLiteral("Reveal containing folder"), QStringLiteral("~/Documents/Finance"), QStringLiteral("Alt+O"), {}, {}},
                {QStringLiteral("copy-path"), QStringLiteral("Copy file path"), QStringLiteral("~/Documents/Finance/Invoice Q4.pdf"), QStringLiteral("Alt+C"), {}, {}},
            },
        },
        {
            QStringLiteral("launcher:settings"),
            QStringLiteral("LAUNCHER"),
            QStringLiteral("CFG"),
            QStringLiteral("Settings"),
            QStringLiteral("shortcut, appearance and enabled sources"),
            QStringLiteral("Open"),
            QStringLiteral("settings config preferences shortcut diagnostics ranking"),
            {},
            {},
            {},
            0,
            false,
            false,
            40,
            {
                {QStringLiteral("open-settings"), QStringLiteral("Open settings"), QStringLiteral("Configure palette"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("diagnostics"), QStringLiteral("Show renderer diagnostics"), QStringLiteral("Layer-shell & backend status"), QStringLiteral("Alt+D"), {}, {}},
                {QStringLiteral("reset-ranking"), QStringLiteral("Reset local ranking"), QStringLiteral("Clear learned weights"), QStringLiteral("Alt+R"), {}, {}},
            },
        },
    };
}

QString Backend::shortenPath(const QString &path) {
    const QString home = QDir::homePath();
    if (!home.isEmpty() && path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    return path;
}

QString Backend::entryIcon(const Entry &e) {
    if (e.id == QStringLiteral("omarchy:night-light"))
        return QStringLiteral("\U000F0594"); // nf-md-weather_night
    if (e.id == QStringLiteral("omarchy:theme"))
        return QStringLiteral("\U000F03D8"); // nf-md-palette
    if (e.id == QStringLiteral("launcher:settings"))
        return QStringLiteral("\U000F0493"); // nf-md-cog
    if (e.kind == QStringLiteral("WORKTREE"))
        return QStringLiteral("\U000F062C"); // nf-md-source_branch
    if (e.kind == QStringLiteral("TERMINAL"))
        return QStringLiteral("\U000F018D"); // nf-md-console
    if (e.kind == QStringLiteral("WINDOW"))
        return QStringLiteral("\U000F05AF"); // nf-md-application_outline
    if (e.kind == QStringLiteral("APP"))
        return QStringLiteral("\U000F003B"); // nf-md-apps
    if (e.kind == QStringLiteral("OMARCHY"))
        return QStringLiteral("\U000F0493"); // nf-md-cog
    if (e.kind == QStringLiteral("FILE"))
        return QStringLiteral("\U000F09EE"); // nf-md-file_document_outline
    if (e.kind == QStringLiteral("BOOKMARK"))
        return QStringLiteral("\U000F00C0"); // nf-md-bookmark_outline
    return QStringLiteral("\U000F0493");
}

QString Backend::actionIcon(const QString &actionId) {
    if (actionId == QStringLiteral("focus-editor") || actionId == QStringLiteral("focus-window"))
        return QStringLiteral("\U000F05AF"); // window
    if (actionId == QStringLiteral("focus-terminal") || actionId == QStringLiteral("focus-term") ||
        actionId == QStringLiteral("new-term"))
        return QStringLiteral("\U000F018D"); // console
    if (actionId == QStringLiteral("open-folder") || actionId == QStringLiteral("reveal"))
        return QStringLiteral("\U000F024B"); // folder
    if (actionId == QStringLiteral("copy-path") || actionId == QStringLiteral("copy-cwd"))
        return QStringLiteral("\U000F018F"); // copy
    if (actionId == QStringLiteral("new-window"))
        return QStringLiteral("\U000F0415"); // plus
    if (actionId == QStringLiteral("new-incognito"))
        return QStringLiteral("\U000F05F9"); // incognito
    if (actionId == QStringLiteral("link-editor") || actionId == QStringLiteral("link-terminal"))
        return QStringLiteral("\U000F0337"); // link
    if (actionId == QStringLiteral("unlink-editor") || actionId == QStringLiteral("unlink-terminal"))
        return QStringLiteral("\U000F0338"); // unlink
    if (actionId == QStringLiteral("toggle") || actionId == QStringLiteral("toggle-night-light") ||
        actionId == QStringLiteral("enable-warm"))
        return QStringLiteral("\U000F0594"); // night
    if (actionId == QStringLiteral("refresh-night-light"))
        return QStringLiteral("\U000F0450"); // refresh
    if (actionId == QStringLiteral("reset-auto") || actionId == QStringLiteral("reset-ranking") ||
        actionId == QStringLiteral("restore"))
        return QStringLiteral("\U000F0453"); // restore
    if (actionId == QStringLiteral("preview") || actionId == QStringLiteral("apply"))
        return QStringLiteral("\U000F03D8"); // palette
    if (actionId == QStringLiteral("open-file"))
        return QStringLiteral("\U000F09EE"); // file-document-outline
    if (actionId == QStringLiteral("open-settings"))
        return QStringLiteral("\U000F0493"); // cog
    if (actionId == QStringLiteral("diagnostics"))
        return QStringLiteral("\U000F0438"); // pulse
    if (actionId == QStringLiteral("launch-app"))
        return QStringLiteral("\U000F003B"); // apps
    if (actionId == QStringLiteral("open-bookmark") || actionId == QStringLiteral("open-in-browser"))
        return QStringLiteral("\U000F03CC"); // open-in-new
    if (actionId == QStringLiteral("copy-url") || actionId == QStringLiteral("copy-title-url"))
        return QStringLiteral("\U000F018F"); // copy
    return QStringLiteral("\U000F0142"); // chevron-right
}

QString Backend::kindDisplayLabel(const QString &kind) {
    if (kind == QStringLiteral("WORKTREE"))
        return QStringLiteral("Worktree");
    if (kind == QStringLiteral("TERMINAL"))
        return QStringLiteral("Terminal");
    if (kind == QStringLiteral("WINDOW"))
        return QStringLiteral("Window");
    if (kind == QStringLiteral("APP"))
        return QStringLiteral("App");
    if (kind == QStringLiteral("BOOKMARK"))
        return QStringLiteral("Bookmark");
    if (kind == QStringLiteral("OMARCHY"))
        return QStringLiteral("System");
    if (kind == QStringLiteral("FILE"))
        return QStringLiteral("File");
    if (kind == QStringLiteral("LAUNCHER"))
        return QStringLiteral("Launcher");
    return kind;
}

QString Backend::groupDisplayLabel(const QString &kind) {
    if (kind == QStringLiteral("WORKTREE"))
        return QStringLiteral("WORKTREES");
    if (kind == QStringLiteral("WINDOW") || kind == QStringLiteral("TERMINAL"))
        return QStringLiteral("OPEN WINDOWS");
    if (kind == QStringLiteral("APP"))
        return QStringLiteral("APPLICATIONS");
    if (kind == QStringLiteral("BOOKMARK"))
        return QStringLiteral("BOOKMARKS");
    if (kind == QStringLiteral("OMARCHY"))
        return QStringLiteral("SYSTEM");
    return QStringLiteral("FILES & LAUNCHER");
}

void Backend::splitDisplayTitle(const Entry &e, QString *primaryOut, QString *tagOut) {
    const QString sep = QStringLiteral(" · ");
    const qsizetype pos = e.title.indexOf(sep);
    if (pos > 0 && (e.kind == QStringLiteral("WORKTREE") || e.kind == QStringLiteral("TERMINAL") ||
                    e.id == QStringLiteral("omarchy:theme"))) {
        if (primaryOut)
            *primaryOut = e.title.left(pos);
        if (tagOut)
            *tagOut = e.title.mid(pos + sep.size());
        return;
    }
    if (primaryOut)
        *primaryOut = e.title;
    if (tagOut)
        tagOut->clear();
}

QString Backend::compactDetail(const Entry &e) {
    if (e.workspaceId <= 0)
        return e.subtitle;
    const QString wsPrefix = QStringLiteral("workspace %1 · ").arg(e.workspaceId);
    if (e.subtitle.startsWith(wsPrefix))
        return e.subtitle.mid(wsPrefix.size());
    const QString runPrefix = QStringLiteral("running · workspace %1 · ").arg(e.workspaceId);
    if (e.subtitle.startsWith(runPrefix))
        return QStringLiteral("running · ") + e.subtitle.mid(runPrefix.size());
    return e.subtitle;
}

void Backend::setWorktreeConfigPathForTest(const QString &path) {
    delete m_worktrees;
    m_worktrees = new WorktreeStore(path);
    if (m_mode == Mode::Live)
        rebuildEntries(false);
}

void Backend::setSettingsConfigPathForTest(const QString &path) {
    delete m_settings;
    m_settings = new SettingsStore(path);
    m_rawBookmarksByBrowser.clear();
    m_bookmarkCache.clear();
    if (m_mode == Mode::Live) {
        m_settings->load();
        rescanBookmarks();
        rebuildEntries(false);
    }
    emit settingsChanged();
}

void Backend::setBookmarkSearchRootsForTest(const QHash<QString, QStringList> &roots) {
    m_bookmarkRootsOverride = roots;
    m_rawBookmarksByBrowser.clear();
    m_bookmarkCache.clear();
    if (m_mode == Mode::Live) {
        rescanBookmarks();
        rebuildEntries(false);
    }
}

QString Backend::settingsConfigPath() const {
    return m_settings ? m_settings->configPath() : QString();
}

const Entry *Backend::entryAt(int idx) const {
    if (idx < 0)
        return nullptr;
    const int baseCount = static_cast<int>(m_entries.size());
    if (idx < baseCount)
        return &m_entries.at(idx);
    const int bmIdx = idx - baseCount;
    if (bmIdx >= 0 && bmIdx < m_bookmarkEntries.size())
        return &m_bookmarkEntries.at(bmIdx);
    return nullptr;
}

int Backend::totalEntryCount() const {
    return static_cast<int>(m_entries.size() + m_bookmarkEntries.size());
}

void Backend::rebuildBookmarkSourcesVariant() {
    m_bookmarkSourcesVariant.clear();
    m_bookmarkSourcesVariant.reserve(m_bookmarkSources.size());
    for (const BrowserBookmarkSource &src : m_bookmarkSources) {
        if (m_mode == Mode::Live && !src.installed && !src.detected)
            continue;
        m_bookmarkSourcesVariant.push_back(QVariantMap{
            {QStringLiteral("id"), src.id},
            {QStringLiteral("family"), src.family},
            {QStringLiteral("displayName"), src.displayName},
            {QStringLiteral("shortName"), src.shortName},
            {QStringLiteral("iconUrl"), src.iconUrl},
            {QStringLiteral("installed"), src.installed},
            {QStringLiteral("detected"), src.detected},
            {QStringLiteral("enabled"), src.enabled},
            {QStringLiteral("profileCount"), src.profileCount},
            {QStringLiteral("bookmarkCount"), src.bookmarkCount},
            {QStringLiteral("lastError"), src.lastError},
        });
    }
}

void Backend::rebuildMergedBookmarksFromMemory() {
    QHash<QString, QString> iconByBrowser;
    QVector<BookmarkEntry> allEnabled;
    const bool enabledGlobal = !m_settings || m_settings->settings().bookmarksEnabled;
    const QStringList disabled = m_settings ? m_settings->settings().disabledBrowsers : QStringList{};

    for (const BrowserBookmarkSource &src : m_bookmarkSources) {
        if (!src.iconUrl.isEmpty())
            iconByBrowser.insert(src.id, src.iconUrl);
        if (!enabledGlobal || disabled.contains(src.id))
            continue;
        auto it = m_rawBookmarksByBrowser.constFind(src.id);
        if (it != m_rawBookmarksByBrowser.constEnd())
            allEnabled.append(*it);
    }

    m_bookmarks = BookmarksImporter::mergeAndSort(allEnabled, iconByBrowser);
    m_bookmarkEntries.clear();
    m_bookmarkEntries.reserve(m_bookmarks.size());
    for (const BookmarkEntry &bm : m_bookmarks)
        m_bookmarkEntries.push_back(makeBookmarkEntry(bm));
}

void Backend::updateBookmarkWatcher(const QStringList &paths) {
    if (!m_bookmarkWatcher)
        return;
    const QStringList existingFiles = m_bookmarkWatcher->files();
    if (!existingFiles.isEmpty())
        m_bookmarkWatcher->removePaths(existingFiles);
    const QStringList existingDirs = m_bookmarkWatcher->directories();
    if (!existingDirs.isEmpty())
        m_bookmarkWatcher->removePaths(existingDirs);

    // Keep watch list bounded so we never approach inotify limits.
    int count = 0;
    for (const QString &p : paths) {
        if (count++ >= 64)
            break;
        if (QFileInfo::exists(p))
            m_bookmarkWatcher->addPath(p);
    }
}

QString Backend::verifiedExecutableForBrowser(const QString &browserId) const {
    for (const BrowserBookmarkSource &src : m_bookmarkSources) {
        if (src.id == browserId && !src.executable.isEmpty())
            return src.executable;
    }
    return {};
}

void Backend::applyBookmarkScanResult(const BrowserBookmarkResult &res, quint64 gen) {
    if (gen != m_bookmarkScanGen.load(std::memory_order_relaxed))
        return;
    m_bookmarksScanning = false;
    m_bookmarkSources = res.sources;
    m_bookmarkCache = res.cache;
    m_rawBookmarksByBrowser = res.rawByBrowser;
    m_bookmarks = res.bookmarks;

    m_bookmarkEntries.clear();
    m_bookmarkEntries.reserve(m_bookmarks.size());
    for (const BookmarkEntry &bm : m_bookmarks)
        m_bookmarkEntries.push_back(makeBookmarkEntry(bm));

    rebuildBookmarkSourcesVariant();
    updateBookmarkWatcher(res.watchedFiles);
    emit bookmarksChanged();
    if (m_bookmarkMode || (m_settings && m_settings->settings().includeBookmarksInGlobalSearch))
        recomputeFilter(true);
}

Entry Backend::makeBookmarkEntry(const BookmarkEntry &bm) const {
    const QStringList bNames = !bm.browserNames.isEmpty()
        ? bm.browserNames
        : QStringList{bm.browserName.isEmpty() ? bm.browserId : bm.browserName};
    const QStringList bIds = !bm.browserIds.isEmpty()
        ? bm.browserIds
        : QStringList{bm.browserId};
    const QString bLabel = bNames.join(QStringLiteral(", "));

    QStringList subParts;
    subParts.push_back(bm.displayUrl);
    if (!bm.folder.isEmpty())
        subParts.push_back(bm.folder);
    subParts.push_back(bLabel);

    QVector<ItemAction> actions;
    const bool openInSource = m_settings && m_settings->settings().openBookmarksInSourceBrowser;
    actions.push_back({QStringLiteral("open-bookmark"),
                       openInSource
                           ? QStringLiteral("Open in %1").arg(bNames.constFirst())
                           : QStringLiteral("Open bookmark"),
                       bm.displayUrl,
                       QStringLiteral("Enter"),
                       {},
                       {}});
    for (int i = 0; i < bIds.size(); ++i) {
        const QString bid = bIds.at(i);
        const QString bname = i < bNames.size() ? bNames.at(i) : bid;
        actions.push_back({QStringLiteral("open-in-browser"),
                           QStringLiteral("Open in %1").arg(bname),
                           QStringLiteral("Launch source browser"),
                           i == 0 ? QStringLiteral("Alt+O") : QString(),
                           bid,
                           {}});
    }
    actions.push_back({QStringLiteral("copy-url"),
                       QStringLiteral("Copy URL"),
                       bm.url,
                       QStringLiteral("Alt+C"),
                       {},
                       {}});
    actions.push_back({QStringLiteral("copy-title-url"),
                       QStringLiteral("Copy title & URL"),
                       bm.title,
                       QStringLiteral("Alt+T"),
                       {},
                       {}});

    Entry e;
    e.id = bm.id;
    e.kind = QStringLiteral("BOOKMARK");
    e.badge = QStringLiteral("BM");
    e.title = bm.title;
    e.subtitle = subParts.join(QStringLiteral(" · "));
    e.verb = QStringLiteral("Open");
    e.keywords = QStringLiteral("%1 %2 %3 %4 bookmark").arg(bm.url, bm.displayUrl, bm.folder, bLabel);
    e.sourcePriority = 40;
    e.actions = std::move(actions);
    e.iconUrl = bm.iconUrl;
    e.url = bm.url;
    e.browserId = bIds.constFirst();
    return e;
}

bool Backend::extractBookmarkQuery(const QString &queryLower, QString *subQueryOut) const {
    if (!m_settings || !m_settings->settings().bookmarksEnabled)
        return false;
    const QString prefix = LauncherSettings::normalizeBookmarkPrefix(m_settings->settings().bookmarkPrefix);
    if (queryLower == prefix) {
        if (subQueryOut)
            subQueryOut->clear();
        return true;
    }
    if (queryLower.startsWith(prefix + QLatin1Char(' '))) {
        if (subQueryOut)
            *subQueryOut = queryLower.mid(prefix.size() + 1).trimmed();
        return true;
    }
    return false;
}

void Backend::saveAndNotifySettings(bool rebuild, bool rescan) {
    if (m_mode == Mode::Live && m_settings)
        m_settings->save();
    if (rescan && m_mode == Mode::Live)
        rescanBookmarks();
    if (rebuild && m_mode == Mode::Live)
        rebuildEntries(true);
    emit settingsChanged();
    if (m_mode == Mode::Sample)
        recomputeFilter(true);
}

void Backend::setBookmarksEnabled(bool on) {
    if (!m_settings || m_settings->settings().bookmarksEnabled == on)
        return;
    m_settings->settings().bookmarksEnabled = on;
    if (m_mode == Mode::Live)
        m_settings->save();
    if (!on) {
        rebuildMergedBookmarksFromMemory();
        emit settingsChanged();
        emit bookmarksChanged();
        recomputeFilter(true);
        return;
    }
    emit settingsChanged();
    if (!m_rawBookmarksByBrowser.isEmpty()) {
        rebuildMergedBookmarksFromMemory();
        emit bookmarksChanged();
        recomputeFilter(true);
    } else if (m_mode == Mode::Live) {
        rescanBookmarks();
    }
}

void Backend::setBookmarkPrefix(const QString &prefix) {
    if (!m_settings)
        return;
    const QString norm = LauncherSettings::normalizeBookmarkPrefix(prefix);
    if (m_settings->settings().bookmarkPrefix == norm)
        return;
    m_settings->settings().bookmarkPrefix = norm;
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setIncludeBookmarksInGlobalSearch(bool on) {
    if (!m_settings || m_settings->settings().includeBookmarksInGlobalSearch == on)
        return;
    m_settings->settings().includeBookmarksInGlobalSearch = on;
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setOpenBookmarksInSourceBrowser(bool on) {
    if (!m_settings || m_settings->settings().openBookmarksInSourceBrowser == on)
        return;
    m_settings->settings().openBookmarksInSourceBrowser = on;
    // Rebuild cached bookmark action labels cleanly.
    m_bookmarkEntries.clear();
    m_bookmarkEntries.reserve(m_bookmarks.size());
    for (const BookmarkEntry &bm : m_bookmarks)
        m_bookmarkEntries.push_back(makeBookmarkEntry(bm));
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setThemeId(const QString &id) {
    if (!m_settings)
        return;
    LauncherSettings copy = m_settings->settings();
    copy.themeId = id;
    m_settings->setSettings(copy);
    const QString effective = m_settings->settings().themeId;
    if (m_mode == Mode::Live)
        m_settings->save();
    emit settingsChanged();
    emit themeSettingChanged(effective);
}

void Backend::setCornerRadiusOverride(int r) {
    if (!m_settings)
        return;
    const int norm = (r < 0) ? -1 : std::clamp(r, 0, 16);
    if (m_settings->settings().cornerRadiusOverride == norm)
        return;
    m_settings->settings().cornerRadiusOverride = norm;
    if (m_mode == Mode::Live)
        m_settings->save();
    emit settingsChanged();
    emit cornerRadiusSettingChanged(norm);
}

void Backend::setCompactRows(bool on) {
    if (!m_settings || m_settings->settings().compactRows == on)
        return;
    m_settings->settings().compactRows = on;
    saveAndNotifySettings(false, false);
}

void Backend::setShowIcons(bool on) {
    if (!m_settings || m_settings->settings().showIcons == on)
        return;
    m_settings->settings().showIcons = on;
    saveAndNotifySettings(false, false);
}

void Backend::setShowSectionHeaders(bool on) {
    if (!m_settings || m_settings->settings().showSectionHeaders == on)
        return;
    m_settings->settings().showSectionHeaders = on;
    saveAndNotifySettings(false, false);
}

void Backend::setShowFooterHints(bool on) {
    if (!m_settings || m_settings->settings().showFooterHints == on)
        return;
    m_settings->settings().showFooterHints = on;
    saveAndNotifySettings(false, false);
}

void Backend::setShowApps(bool on) {
    if (!m_settings || m_settings->settings().showApps == on)
        return;
    m_settings->settings().showApps = on;
    saveAndNotifySettings(true, false);
}

void Backend::setShowWindows(bool on) {
    if (!m_settings || m_settings->settings().showWindows == on)
        return;
    m_settings->settings().showWindows = on;
    saveAndNotifySettings(true, false);
}

void Backend::setShowSystemControls(bool on) {
    if (!m_settings || m_settings->settings().showSystemControls == on)
        return;
    m_settings->settings().showSystemControls = on;
    saveAndNotifySettings(true, false);
}

void Backend::setMaxVisibleResults(int n) {
    if (!m_settings)
        return;
    const int clamped = std::clamp(n, 5, 50);
    if (m_settings->settings().maxVisibleResults == clamped)
        return;
    m_settings->settings().maxVisibleResults = clamped;
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setCloseOnBlur(bool on) {
    if (!m_settings || m_settings->settings().closeOnBlur == on)
        return;
    m_settings->settings().closeOnBlur = on;
    if (m_mode == Mode::Live)
        m_settings->save();
    emit settingsChanged();
    emit closeOnBlurChanged(on);
}

void Backend::setClearQueryOnOpen(bool on) {
    if (!m_settings || m_settings->settings().clearQueryOnOpen == on)
        return;
    m_settings->settings().clearQueryOnOpen = on;
    saveAndNotifySettings(false, false);
}

void Backend::setRestoreFocusOnCancel(bool on) {
    if (!m_settings || m_settings->settings().restoreFocusOnCancel == on)
        return;
    m_settings->settings().restoreFocusOnCancel = on;
    saveAndNotifySettings(false, false);
}

void Backend::setBrowserEnabled(const QString &browserId, bool enabled) {
    if (!m_settings)
        return;
    const QString id = browserId.trimmed().toLower();
    if (!LauncherSettings::isSafeBrowserId(id))
        return;

    QStringList disabled = m_settings->settings().disabledBrowsers;
    const bool currentlyEnabled = !disabled.contains(id);
    if (currentlyEnabled == enabled)
        return;

    if (enabled)
        disabled.removeAll(id);
    else
        disabled.push_back(id);
    m_settings->settings().disabledBrowsers = disabled;

    for (BrowserBookmarkSource &src : m_bookmarkSources) {
        if (src.id == id)
            src.enabled = enabled;
    }

    if (m_mode == Mode::Sample) {
        rebuildBookmarkSourcesVariant();
        emit bookmarksChanged();
        emit settingsChanged();
        return;
    }

    m_settings->save();
    emit settingsChanged();

    // Instant in-memory filter when disabling or when already cached!
    if (!enabled || m_rawBookmarksByBrowser.contains(id)) {
        rebuildMergedBookmarksFromMemory();
        rebuildBookmarkSourcesVariant();
        emit bookmarksChanged();
        recomputeFilter(true);
        return;
    }

    // Enabling a browser not yet parsed: scan in background (reusing cache for unchanged browsers).
    rebuildBookmarkSourcesVariant();
    emit bookmarksChanged();
    rescanBookmarks();
}

bool Backend::addCustomBookmarkPath(const QString &path) {
    if (!m_settings)
        return false;
    QString p = path.trimmed();
    if (p.isEmpty())
        return false;
    if (p == QLatin1Char('~'))
        p = QDir::homePath();
    else if (p.startsWith(QLatin1String("~/")))
        p = QDir::homePath() + p.mid(1);
    if (!QDir::isAbsolutePath(p))
        return false;
    p = QDir::cleanPath(p);
    if (!QFileInfo::exists(p))
        return false;

    QStringList list = m_settings->settings().customBookmarkPaths;
    if (list.contains(p) || list.size() >= 20)
        return false;
    list.push_back(p);
    m_settings->settings().customBookmarkPaths = list;
    saveAndNotifySettings(false, true);
    return true;
}

void Backend::removeCustomBookmarkPath(const QString &path) {
    if (!m_settings)
        return;
    QStringList list = m_settings->settings().customBookmarkPaths;
    if (list.removeAll(path) == 0)
        return;
    m_settings->settings().customBookmarkPaths = list;
    saveAndNotifySettings(false, true);
}

void Backend::rescanBookmarksSync() {
    if (!m_settings || m_mode == Mode::Sample) {
        emit bookmarksChanged();
        return;
    }
    const quint64 gen = m_bookmarkScanGen.fetch_add(1, std::memory_order_relaxed) + 1;
    const bool enabledGlobal = m_settings->settings().bookmarksEnabled;
    QStringList disabled = m_settings->settings().disabledBrowsers;
    if (!enabledGlobal) {
        for (const BrowserBookmarkSource &src : m_bookmarkSources) {
            if (!disabled.contains(src.id))
                disabled.push_back(src.id);
        }
    }
    const BrowserBookmarkResult res = BookmarksImporter::scan(
        disabled,
        m_settings->settings().customBookmarkPaths,
        m_apps,
        m_bookmarkCache,
        m_bookmarkRootsOverride);
    applyBookmarkScanResult(res, gen);
}

void Backend::rescanBookmarks() {
    if (!m_settings)
        return;
    if (m_mode == Mode::Sample) {
        emit bookmarksChanged();
        return;
    }
    if (m_syncBookmarksForTest) {
        rescanBookmarksSync();
        return;
    }

    const quint64 gen = m_bookmarkScanGen.fetch_add(1, std::memory_order_relaxed) + 1;
    const bool enabledGlobal = m_settings->settings().bookmarksEnabled;
    QStringList disabled = m_settings->settings().disabledBrowsers;
    if (!enabledGlobal) {
        // When bookmarks are disabled globally, still discover present sources without parsing files.
        for (const BrowserBookmarkSource &src : m_bookmarkSources) {
            if (!disabled.contains(src.id))
                disabled.push_back(src.id);
        }
    }
    const QStringList customPaths = m_settings->settings().customBookmarkPaths;
    const QVector<DesktopApp> appsCopy = m_apps;
    const BookmarkFileCache cacheCopy = m_bookmarkCache;
    const QHash<QString, QStringList> rootsCopy = m_bookmarkRootsOverride;

    m_bookmarksScanning = true;
    emit bookmarksChanged();

    QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, gen, disabled, customPaths, appsCopy, cacheCopy, rootsCopy, enabledGlobal]() {
        BrowserBookmarkResult res = BookmarksImporter::scan(disabled, customPaths, appsCopy, cacheCopy, rootsCopy);
        if (!enabledGlobal)
            res.bookmarks.clear();
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, res = std::move(res), gen]() {
            if (!self)
                return;
            self->applyBookmarkScanResult(res, gen);
        }, Qt::QueuedConnection);
    });
}

void Backend::resetSettings() {
    if (!m_settings)
        return;
    m_settings->reset();
    if (m_mode == Mode::Live) {
        m_settings->save();
        m_rawBookmarksByBrowser.clear();
        m_bookmarkCache.clear();
        rescanBookmarks();
        rebuildEntries(true);
    } else {
        for (BrowserBookmarkSource &src : m_bookmarkSources)
            src.enabled = !m_settings->settings().disabledBrowsers.contains(src.id);
        rebuildBookmarkSourcesVariant();
        emit bookmarksChanged();
    }
    emit settingsChanged();
    emit themeSettingChanged(m_settings->settings().themeId);
    emit cornerRadiusSettingChanged(m_settings->settings().cornerRadiusOverride);
    emit closeOnBlurChanged(m_settings->settings().closeOnBlur);
    m_lastStatus = QStringLiteral("Settings reset to defaults");
    emit statusChanged();
}

void Backend::openSettings() {
    if (m_settingsOpen)
        return;
    if (m_actionsOpen)
        closeActions();
    m_settingsOpen = true;
    emit settingsOpenChanged();
}

void Backend::closeSettings() {
    if (!m_settingsOpen)
        return;
    m_settingsOpen = false;
    emit settingsOpenChanged();
}

void Backend::toggleSettings() {
    if (m_settingsOpen)
        closeSettings();
    else
        openSettings();
}

void Backend::enterBookmarkMode() {
    if (!m_settings)
        return;
    const QString prefix = LauncherSettings::normalizeBookmarkPrefix(m_settings->settings().bookmarkPrefix);
    closeSettings();
    closeActions();
    m_userMovedSelection = false;
    setQuery(prefix + QLatin1Char(' '));
}

void Backend::setDesktopApps(const QVector<DesktopApp> &apps) {
    m_apps = apps;
    if (m_mode == Mode::Live)
        rebuildEntries(true);
}

void Backend::reloadDesktopApps() {
    m_apps = DesktopApps::scanDefaultDirectories();
    DesktopApps::resolveIconUrls(m_apps);
    if (m_mode == Mode::Live)
        rebuildEntries(true);
}

void Backend::refreshLiveState() {
    if (m_mode != Mode::Live)
        return;
    m_worktrees->refreshBranches();
    QString hyprErr;
    m_hyprland->refresh(&hyprErr);
    const QStringList pruned = m_worktrees->pruneStaleLinks(m_hyprland->windows());
    if (!pruned.isEmpty())
        setStatusBanner(pruned.join(QStringLiteral(" · ")));
    else if (!m_hyprland->available())
        setStatusBanner(QStringLiteral("Window search unavailable"));
    m_controls->refreshNightLight();
}

void Backend::rebuildEntries(bool preserveSelection) {
    if (m_mode != Mode::Live)
        return;

    const auto &windows = m_hyprland->windows();
    const auto &worktrees = m_worktrees->entries();
    const NightLightState nl = m_controls->nightLight();
    m_nightLightOn = nl.enabled;

    // Count normalized window classes to flag ambiguous matches cleanly.
    QHash<QString, int> classCounts;
    for (const HyprlandWindow &w : windows) {
        const QString cls = w.windowClass.trimmed().toLower();
        if (!cls.isEmpty())
            ++classCounts[cls];
    }

    QVector<Entry> entries;
    entries.reserve(worktrees.size() + windows.size() + m_apps.size() + 1);

    // 1. Registered worktrees with explicit session-only window links.
    for (const WorktreeEntry &wt : worktrees) {
        const auto edWin = wt.editorAddress.isEmpty() ? std::nullopt : m_hyprland->findWindow(wt.editorAddress);
        const auto tmWin = wt.terminalAddress.isEmpty() ? std::nullopt : m_hyprland->findWindow(wt.terminalAddress);

        const QString shortDir = shortenPath(wt.canonicalPath);
        const QString branchLabel = wt.branch.isEmpty() ? QStringLiteral("no-branch") : wt.branch;
        const QString title = QStringLiteral("%1 · %2").arg(wt.name, branchLabel);

        QStringList subParts;
        int primaryWs = 0;
        QString primaryAddr;
        QString verb = QStringLiteral("Open");
        QVector<ItemAction> actions;

        if (edWin.has_value()) {
            primaryWs = edWin->workspaceId;
            primaryAddr = edWin->address;
            verb = QStringLiteral("Focus");
            subParts.push_back(QStringLiteral("workspace %1").arg(edWin->workspaceId));
            subParts.push_back(QStringLiteral("editor"));
            actions.push_back({QStringLiteral("focus-editor"),
                               QStringLiteral("Focus editor window"),
                               QStringLiteral("workspace %1 · %2").arg(edWin->workspaceId).arg(edWin->windowClass),
                               QStringLiteral("Enter"),
                               edWin->address,
                               wt.canonicalPath});
        }
        if (tmWin.has_value()) {
            if (!edWin.has_value()) {
                primaryWs = tmWin->workspaceId;
                primaryAddr = tmWin->address;
                verb = QStringLiteral("Focus");
            }
            subParts.push_back(edWin.has_value()
                                   ? QStringLiteral("term ws %1").arg(tmWin->workspaceId)
                                   : QStringLiteral("workspace %1 · terminal").arg(tmWin->workspaceId));
            actions.push_back({QStringLiteral("focus-terminal"),
                               QStringLiteral("Focus linked terminal"),
                               QStringLiteral("workspace %1 · %2").arg(tmWin->workspaceId).arg(tmWin->title),
                               edWin.has_value() ? QStringLiteral("Alt+T") : QStringLiteral("Enter"),
                               tmWin->address,
                               wt.canonicalPath});
        }
        if (!edWin.has_value() && !tmWin.has_value()) {
            subParts.push_back(QStringLiteral("not linked"));
        }
        subParts.push_back(shortDir);

        actions.push_back({QStringLiteral("open-folder"),
                           QStringLiteral("Open worktree folder"),
                           shortDir,
                           QStringLiteral("Alt+O"),
                           {},
                           wt.canonicalPath});
        actions.push_back({QStringLiteral("copy-path"),
                           QStringLiteral("Copy canonical path"),
                           wt.canonicalPath,
                           QStringLiteral("Alt+C"),
                           {},
                           wt.canonicalPath});
        if (edWin.has_value()) {
            actions.push_back({QStringLiteral("unlink-editor"),
                               QStringLiteral("Unlink editor window"),
                               shortAddress(edWin->address),
                               QStringLiteral("Alt+E"),
                               edWin->address,
                               wt.canonicalPath});
        }
        if (tmWin.has_value()) {
            actions.push_back({QStringLiteral("unlink-terminal"),
                               QStringLiteral("Unlink terminal window"),
                               shortAddress(tmWin->address),
                               QStringLiteral("Alt+X"),
                               tmWin->address,
                               wt.canonicalPath});
        }

        const QString kw = QStringLiteral("%1 %2 %3 %4 worktree branch ws%5")
                               .arg(wt.name, wt.repoName, branchLabel, shortDir)
                               .arg(primaryWs);

        entries.push_back({
            QStringLiteral("worktree:%1").arg(wt.canonicalPath),
            QStringLiteral("WORKTREE"),
            QStringLiteral("WT"),
            title,
            subParts.join(QStringLiteral(" · ")),
            verb,
            kw,
            {},
            primaryAddr,
            wt.canonicalPath,
            primaryWs,
            false,
            false,
            (edWin.has_value() || tmWin.has_value()) ? 320 : 180,
            actions,
        });
    }

    const bool allowWindows = !m_settings || m_settings->settings().showWindows;
    const bool allowApps = !m_settings || m_settings->settings().showApps;
    const bool allowSystem = !m_settings || m_settings->settings().showSystemControls;

    // 2. Open Hyprland windows (always distinguish focus from launch/new-window).
    if (allowWindows) for (const HyprlandWindow &w : windows) {
        if (w.windowClass.compare(QStringLiteral("omarchy-launcher"), Qt::CaseInsensitive) == 0)
            continue;

        const DesktopApp *matchedApp = nullptr;
        for (const DesktopApp &app : m_apps) {
            if (DesktopApps::matchesWindowClass(app, w)) {
                matchedApp = &app;
                break;
            }
        }

        const QString clsLower = w.windowClass.trimmed().toLower();
        const bool isTerm = clsLower.contains(QStringLiteral("ghostty")) ||
                            clsLower.contains(QStringLiteral("kitty")) ||
                            clsLower.contains(QStringLiteral("foot")) ||
                            clsLower.contains(QStringLiteral("alacritty")) ||
                            clsLower.contains(QStringLiteral("wezterm"));
        const bool ambiguous = classCounts.value(clsLower, 0) > 1;

        const QString displayTitle = !w.title.isEmpty()
            ? w.title
            : (matchedApp ? matchedApp->name : w.windowClass);

        QStringList subParts;
        subParts.push_back(QStringLiteral("workspace %1").arg(w.workspaceId));
        if (!w.windowClass.isEmpty())
            subParts.push_back(w.windowClass);
        if (ambiguous)
            subParts.push_back(shortAddress(w.address));

        QVector<ItemAction> actions;
        actions.push_back({QStringLiteral("focus-window"),
                           QStringLiteral("Focus existing window"),
                           QStringLiteral("workspace %1 · %2").arg(w.workspaceId).arg(shortAddress(w.address)),
                           QStringLiteral("Enter"),
                           w.address,
                           {}});
        if (matchedApp) {
            actions.push_back({QStringLiteral("new-window"),
                               QStringLiteral("Open new %1 window").arg(matchedApp->name),
                               QStringLiteral("Explicit new instance"),
                               QStringLiteral("Alt+N"),
                               {},
                               {}});
        }

        // Offer explicit linking to registered worktrees.
        if (!worktrees.isEmpty()) {
            for (const WorktreeEntry &wt : worktrees) {
                const QString wtLabel = wt.branch.isEmpty()
                    ? wt.name
                    : QStringLiteral("%1 · %2").arg(wt.name, wt.branch);
                actions.push_back({QStringLiteral("link-editor"),
                                   QStringLiteral("Link as editor · %1").arg(wtLabel),
                                   shortenPath(wt.canonicalPath),
                                   {},
                                   w.address,
                                   wt.canonicalPath});
                actions.push_back({QStringLiteral("link-terminal"),
                                   QStringLiteral("Link as terminal · %1").arg(wtLabel),
                                   shortenPath(wt.canonicalPath),
                                   {},
                                   w.address,
                                   wt.canonicalPath});
            }
        }

        entries.push_back({
            QStringLiteral("window:%1").arg(w.address),
            isTerm ? QStringLiteral("TERMINAL") : QStringLiteral("WINDOW"),
            isTerm ? QStringLiteral("TERM") : QStringLiteral("WIN"),
            displayTitle,
            subParts.join(QStringLiteral(" · ")),
            QStringLiteral("Focus"),
            QStringLiteral("%1 %2 %3 %4 ws%5")
                .arg(w.windowClass, w.initialClass, matchedApp ? matchedApp->name : QString(), w.title)
                .arg(w.workspaceId),
            matchedApp ? matchedApp->id : QString(),
            w.address,
            {},
            w.workspaceId,
            false,
            ambiguous,
            200,
            actions,
            matchedApp ? matchedApp->iconUrl : QString(),
        });
    }

    // 3. Installed desktop applications (focus if 1 running, choose if ambiguous, launch if none).
    if (allowApps) for (const DesktopApp &app : m_apps) {
        QVector<HyprlandWindow> matches;
        for (const HyprlandWindow &w : windows) {
            if (DesktopApps::matchesWindowClass(app, w))
                matches.push_back(w);
        }

        QString subtitle;
        QString verb;
        QString primaryAddr;
        int primaryWs = 0;
        bool ambiguous = false;
        int priority = 60;
        QVector<ItemAction> actions;

        if (matches.size() == 1) {
            const HyprlandWindow &m = matches.constFirst();
            primaryAddr = m.address;
            primaryWs = m.workspaceId;
            verb = QStringLiteral("Focus");
            priority = 130;
            subtitle = QStringLiteral("running · workspace %1 · %2")
                           .arg(m.workspaceId)
                           .arg(m.title.isEmpty() ? app.id : m.title);
            actions.push_back({QStringLiteral("focus-window"),
                               QStringLiteral("Focus existing window"),
                               windowSummary(m),
                               QStringLiteral("Enter"),
                               m.address,
                               {}});
            actions.push_back({QStringLiteral("new-window"),
                               QStringLiteral("Open new %1 window").arg(app.name),
                               QStringLiteral("Launch fresh instance"),
                               QStringLiteral("Alt+N"),
                               {},
                               {}});
        } else if (matches.size() > 1) {
            ambiguous = true;
            verb = QStringLiteral("Choose");
            priority = 140;
            subtitle = QStringLiteral("%1 open windows · choose target").arg(matches.size());
            for (const HyprlandWindow &m : matches) {
                actions.push_back({QStringLiteral("focus-window"),
                                   QStringLiteral("Focus ws %1 · %2").arg(m.workspaceId).arg(m.title),
                                   shortAddress(m.address),
                                   {},
                                   m.address,
                                   {}});
            }
            actions.push_back({QStringLiteral("new-window"),
                               QStringLiteral("Open new %1 window").arg(app.name),
                               QStringLiteral("Launch fresh instance"),
                               QStringLiteral("Alt+N"),
                               {},
                               {}});
        } else {
            verb = QStringLiteral("Launch");
            subtitle = !app.genericName.isEmpty()
                ? app.genericName
                : (!app.comment.isEmpty() ? app.comment : app.id);
            actions.push_back({QStringLiteral("launch-app"),
                               QStringLiteral("Launch %1").arg(app.name),
                               app.id,
                               QStringLiteral("Enter"),
                               {},
                               {}});
        }

        const QString kw = QStringLiteral("%1 %2 %3 %4")
                               .arg(app.id, app.genericName, app.comment, app.keywords.join(QLatin1Char(' ')));

        entries.push_back({
            QStringLiteral("app:%1").arg(app.id),
            QStringLiteral("APP"),
            QStringLiteral("APP"),
            app.name,
            subtitle,
            verb,
            kw,
            app.id,
            primaryAddr,
            {},
            primaryWs,
            false,
            ambiguous,
            priority,
            actions,
            app.iconUrl,
        });
    }

    // 4. Explicit allowlisted Omarchy control: Night Light (hidden if unavailable).
    if (allowSystem && nl.available) {
        QString stateText = nl.enabled ? QStringLiteral("currently on") : QStringLiteral("currently off");
        if (nl.temperature > 0)
            stateText += QStringLiteral(" · %1K").arg(nl.temperature);
        else
            stateText += QStringLiteral(" · warm color temperature");

        entries.push_back({
            QStringLiteral("omarchy:night-light"),
            QStringLiteral("OMARCHY"),
            QStringLiteral("SYS"),
            QStringLiteral("Night Light"),
            stateText,
            QStringLiteral("Toggle"),
            QStringLiteral("night light sunset warm hyprsunset blue omarchy toggle"),
            {},
            {},
            {},
            0,
            false,
            false,
            100,
            {
                {QStringLiteral("toggle-night-light"), QStringLiteral("Toggle Night Light"), stateText, QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("refresh-night-light"), QStringLiteral("Refresh status"), QStringLiteral("Query hyprsunset temperature"), QStringLiteral("Alt+R"), {}, {}},
            },
        });
    }

    // 5. Built-in Settings entry (always accessible from palette, Ctrl+,, or header icon).
    {
        const QString bmPrefix = m_settings
            ? LauncherSettings::normalizeBookmarkPrefix(m_settings->settings().bookmarkPrefix)
            : QStringLiteral("br");
        entries.push_back({
            QStringLiteral("launcher:settings"),
            QStringLiteral("LAUNCHER"),
            QStringLiteral("CFG"),
            QStringLiteral("Settings"),
            QStringLiteral("bookmarks (%1), theme, sources & shortcuts").arg(bmPrefix),
            QStringLiteral("Open"),
            QStringLiteral("settings config preferences bookmarks theme browsers appearance shortcut diagnostics"),
            {},
            {},
            {},
            0,
            false,
            false,
            30,
            {
                {QStringLiteral("open-settings"), QStringLiteral("Open settings"), QStringLiteral("Configure bookmarks, theme & sources"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("rescan-bookmarks"), QStringLiteral("Rescan browser bookmarks"), QStringLiteral("Reload enabled browser profiles"), QStringLiteral("Alt+R"), {}, {}},
            },
        });
    }

    const QString prevId = preserveSelection ? selectedEntryId() : QString();
    m_entries = std::move(entries);
    recomputeFilter(preserveSelection, prevId);
}

bool Backend::registerWorktree(const QString &path, const QString &name, QString *errorOut) {
    if (!m_worktrees->upsertWorktree(path, name, {}, errorOut))
        return false;
    QString saveErr;
    m_worktrees->save(&saveErr);
    if (m_mode == Mode::Live)
        rebuildEntries(true);
    return true;
}

bool Backend::linkWorktreeWindow(const QString &path,
                                 const QString &role,
                                 const QString &windowAddress,
                                 QString *errorOut) {
    const QString norm = HyprlandAdapter::normalizeAddress(windowAddress);
    if (m_mode == Mode::Live && m_hyprland->available() && !m_hyprland->findWindow(norm).has_value()) {
        if (errorOut)
            *errorOut = QStringLiteral("Target window closed");
        return false;
    }
    if (!m_worktrees->linkWindow(path, role, norm, errorOut))
        return false;
    if (m_mode == Mode::Live)
        rebuildEntries(true);
    return true;
}

bool Backend::unlinkWorktreeWindow(const QString &path, const QString &role) {
    if (!m_worktrees->unlinkWindow(path, role))
        return false;
    if (m_mode == Mode::Live)
        rebuildEntries(true);
    return true;
}

int Backend::scoreText(const QString &title, const QString &subtitle, const QString &keywords, const QString &queryLower) {
    if (queryLower.isEmpty())
        return 100;
    const QString t = title.toLower();
    const QString sub = subtitle.toLower();
    const QString kw = keywords.toLower();
    const QStringList tokens = queryLower.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (tokens.isEmpty())
        return 100;

    int total = 0;
    for (const QString &tok : tokens) {
        if (t == tok) {
            total += 180;
        } else if (t.startsWith(tok)) {
            total += 130;
        } else {
            // Check word-boundary prefix inside title before plain substring.
            const qsizetype pos = t.indexOf(tok);
            if (pos > 0 && !t.at(pos - 1).isLetterOrNumber())
                total += 110;
            else if (pos >= 0)
                total += 75;
            else if (sub.contains(tok))
                total += 40;
            else if (kw.contains(tok))
                total += 25;
            else
                return 0;
        }
    }
    return total;
}

int Backend::scoreEntry(const Entry &e, const QString &queryLower) {
    const int base = scoreText(e.title, e.subtitle, e.keywords, queryLower);
    if (base <= 0)
        return 0;
    // Live-context boost breaks close ties without overpowering a strong exact title match.
    return base * 10 + std::clamp(e.sourcePriority, 0, 500);
}

QString Backend::popLastWord(const QString &s) {
    qsizetype i = s.size();
    while (i > 0 && s.at(i - 1).isSpace())
        --i;
    while (i > 0 && !s.at(i - 1).isSpace())
        --i;
    return s.left(i);
}

quint64 Backend::percentileUs(const QVector<quint64> &samples, int pct) {
    if (samples.isEmpty())
        return 0;
    QVector<quint64> sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    const qsizetype n = sorted.size();
    const qsizetype rank = (n * pct + 99) / 100;
    const qsizetype idx = std::clamp<qsizetype>(rank - 1, 0, n - 1);
    return sorted.at(idx);
}

void Backend::setQuery(const QString &q) {
    if (m_query == q)
        return;
    m_query = q;
    ++m_queryGen;
    emit queryChanged();
    recomputeFilter(m_userMovedSelection);
}

bool Backend::applyQueryIfCurrent(const QString &q, quint64 generation) {
    if (generation < m_queryGen)
        return false;
    m_query = q;
    m_queryGen = generation;
    emit queryChanged();
    recomputeFilter(m_userMovedSelection);
    return true;
}

void Backend::setActionQuery(const QString &q) {
    if (m_actionQuery == q)
        return;
    m_actionQuery = q;
    emit actionQueryChanged();
    recomputeActions();
}

void Backend::setSelectedIndex(int idx) {
    if (m_filtered.isEmpty())
        return;
    const int clamped = std::clamp(idx, 0, static_cast<int>(m_filtered.size()) - 1);
    m_userMovedSelection = true;
    if (m_selected == clamped)
        return;
    m_selected = clamped;
    emit selectionChanged();
    recomputeActions();
}

void Backend::setActionSelectedIndex(int idx) {
    if (m_filteredActions.isEmpty())
        return;
    const int clamped = std::clamp(idx, 0, static_cast<int>(m_filteredActions.size()) - 1);
    if (m_actionSelected == clamped)
        return;
    m_actionSelected = clamped;
    emit selectionChanged();
}

QString Backend::selectedEntryId() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? e->id : QString();
}

QString Backend::selectedEntryTitle() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? e->title : QString();
}

QString Backend::selectedEntryKind() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? e->kind : QString();
}

QString Backend::selectedEntryVerb() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? e->verb : QString();
}

QString Backend::selectedEntryIcon() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? entryIcon(*e) : QString();
}

QString Backend::selectedEntryIconUrl() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? e->iconUrl : QString();
}

QString Backend::selectedEntryWorkspace() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    if (!e)
        return {};
    return e->workspaceId > 0 ? QStringLiteral("ws %1").arg(e->workspaceId) : QString();
}

bool Backend::windowsAvailable() const {
    if (m_mode == Mode::Sample)
        return true;
    return m_hyprland->available();
}

QString Backend::emptyMessage() const {
    if (m_bookmarkMode) {
        if (m_bookmarkEntries.isEmpty())
            return QStringLiteral("No bookmarks imported yet");
        return QStringLiteral("No matching bookmarks");
    }
    if (m_mode == Mode::Live && !m_hyprland->available())
        return QStringLiteral("Window search unavailable");
    const QString trimmed = m_query.trimmed();
    if (trimmed.compare(QStringLiteral("window"), Qt::CaseInsensitive) == 0 ||
        trimmed.compare(QStringLiteral("windows"), Qt::CaseInsensitive) == 0) {
        return QStringLiteral("No matching windows");
    }
    return QStringLiteral("No matching entries for \"%1\"").arg(m_query);
}

void Backend::setLayerShell(bool on) {
    if (m_layerShell == on)
        return;
    m_layerShell = on;
    emit statusChanged();
}

void Backend::setPanelVisible(bool on) {
    if (m_panelVisible == on)
        return;
    m_panelVisible = on;
    emit panelVisibleChanged();
}

void Backend::setStatusBanner(const QString &msg) {
    const QString clean = msg.simplified();
    if (m_statusBanner == clean)
        return;
    m_statusBanner = clean;
    emit statusChanged();
}

QString Backend::statsLine() const {
    return QStringLiteral(
               "backend=%1 layer_shell=%2 visible=%3 opens=%4 hides=%5 "
               "open_last_us=%6 open_med_us=%7 open_p95_us=%8 open_max_us=%9 "
               "keys=%10 key_last_us=%11 key_med_us=%12 key_p95_us=%13 key_max_us=%14")
        .arg(m_backendName)
        .arg(m_layerShell ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(m_panelVisible ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(m_openCount)
        .arg(m_hideCount)
        .arg(m_lastOpenUs)
        .arg(percentileUs(m_openSamplesUs, 50))
        .arg(percentileUs(m_openSamplesUs, 95))
        .arg(m_maxOpenUs)
        .arg(m_keyCount)
        .arg(m_lastKeyUs)
        .arg(percentileUs(m_keySamplesUs, 50))
        .arg(percentileUs(m_keySamplesUs, 95))
        .arg(m_maxKeyUs);
}

void Backend::recomputeFilter(bool preserveSelection, const QString &prevIdOverride) {
    const QString prevId = prevIdOverride.isEmpty() ? selectedEntryId() : prevIdOverride;
    const QString q = m_query.trimmed().toLower();

    QString bookmarkSubQuery;
    const bool bmMode = (m_mode == Mode::Live) && extractBookmarkQuery(q, &bookmarkSubQuery);
    m_bookmarkMode = bmMode;

    struct Scored {
        int index;
        int score;
    };
    QVector<Scored> matches;

    const int baseCount = static_cast<int>(m_entries.size());
    if (bmMode) {
        matches.reserve(m_bookmarkEntries.size());
        for (int i = 0; i < m_bookmarkEntries.size(); ++i) {
            const Entry &e = m_bookmarkEntries.at(i);
            const int sc = bookmarkSubQuery.isEmpty()
                ? (1000 - std::min(i, 999))
                : scoreEntry(e, bookmarkSubQuery);
            if (sc > 0)
                matches.push_back({baseCount + i, sc});
        }
    } else {
        const bool includeBm = (m_mode == Mode::Live) &&
                               m_settings &&
                               m_settings->settings().bookmarksEnabled &&
                               m_settings->settings().includeBookmarksInGlobalSearch &&
                               !q.isEmpty();
        matches.reserve(m_entries.size() + (includeBm ? 32 : 0));
        for (int i = 0; i < baseCount; ++i) {
            const Entry &e = m_entries.at(i);
            const int sc = (m_mode == Mode::Sample)
                ? scoreText(e.title, e.subtitle, e.keywords, q)
                : scoreEntry(e, q);
            if (sc > 0)
                matches.push_back({i, sc});
        }
        if (includeBm) {
            int bmAdded = 0;
            constexpr int kMaxGlobalBookmarks = 25;
            for (int i = 0; i < m_bookmarkEntries.size() && bmAdded < kMaxGlobalBookmarks; ++i) {
                const Entry &e = m_bookmarkEntries.at(i);
                const int sc = scoreEntry(e, q);
                if (sc > 0) {
                    matches.push_back({baseCount + i, sc});
                    ++bmAdded;
                }
            }
        }
    }

    std::stable_sort(matches.begin(), matches.end(), [this, bmMode, &bookmarkSubQuery](const Scored &a, const Scored &b) {
        if (a.score != b.score)
            return a.score > b.score;
        if (bmMode && bookmarkSubQuery.isEmpty())
            return a.index < b.index;
        const Entry *ea = entryAt(a.index);
        const Entry *eb = entryAt(b.index);
        if (m_mode == Mode::Live && ea && eb)
            return ea->id < eb->id;
        return a.index < b.index;
    });

    // Bound rendered list size so typing and scrolling remain instant.
    const int maxRows = bmMode
        ? 200
        : ((m_mode == Mode::Live && m_settings && q.isEmpty())
               ? std::max(5, m_settings->settings().maxVisibleResults)
               : (m_mode == Mode::Live ? 60 : static_cast<int>(matches.size())));
    if (matches.size() > maxRows)
        matches.resize(maxRows);

    m_filtered.clear();
    m_resultsVariant.clear();
    m_filtered.reserve(matches.size());
    m_resultsVariant.reserve(matches.size());
    const bool groupHeaders = (q.isEmpty() || bmMode);
    QString prevGroup;
    for (const Scored &m : matches) {
        const Entry *ep = entryAt(m.index);
        if (!ep)
            continue;
        const Entry &e = *ep;
        m_filtered.push_back(m.index);
        QString primaryTitle;
        QString titleTag;
        splitDisplayTitle(e, &primaryTitle, &titleTag);
        const QString group = bmMode
            ? QStringLiteral("BOOKMARKS · %1").arg(matches.size())
            : groupDisplayLabel(e.kind);
        const bool showGroup = groupHeaders && (group != prevGroup);
        if (groupHeaders)
            prevGroup = group;
        const QString wsLabel = e.workspaceId > 0
            ? QStringLiteral("ws %1").arg(e.workspaceId)
            : (e.kind == QStringLiteral("BOOKMARK") ? e.browserId : QString());
        m_resultsVariant.push_back(QVariantMap{
            {QStringLiteral("id"), e.id},
            {QStringLiteral("kind"), e.kind},
            {QStringLiteral("badge"), e.badge},
            {QStringLiteral("kindLabel"), kindDisplayLabel(e.kind)},
            {QStringLiteral("icon"), entryIcon(e)},
            {QStringLiteral("iconUrl"), e.iconUrl},
            {QStringLiteral("title"), e.title},
            {QStringLiteral("primaryTitle"), primaryTitle},
            {QStringLiteral("titleTag"), titleTag},
            {QStringLiteral("subtitle"), e.subtitle},
            {QStringLiteral("detail"), compactDetail(e)},
            {QStringLiteral("workspaceLabel"), wsLabel},
            {QStringLiteral("verb"), e.verb},
            {QStringLiteral("ambiguous"), e.ambiguous},
            {QStringLiteral("stale"), e.stale},
            {QStringLiteral("groupLabel"), group},
            {QStringLiteral("showGroup"), showGroup},
        });
    }

    if (m_filtered.isEmpty()) {
        m_selected = 0;
    } else {
        bool restored = false;
        if (!prevId.isEmpty() && preserveSelection) {
            for (int pos = 0; pos < m_filtered.size(); ++pos) {
                const Entry *ep = entryAt(m_filtered.at(pos));
                if (ep && ep->id == prevId) {
                    m_selected = pos;
                    restored = true;
                    break;
                }
            }
        }
        if (!restored) {
            if (!preserveSelection || m_selected >= m_filtered.size())
                m_selected = 0;
        }
    }

    emit resultsChanged();
    emit selectionChanged();
    recomputeActions();
}

void Backend::recomputeActions() {
    m_filteredActions.clear();
    m_actionsVariant.clear();

    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size()) {
        m_actionSelected = 0;
        emit actionsChanged();
        return;
    }

    const Entry *ep = entryAt(m_filtered.at(m_selected));
    if (!ep) {
        m_actionSelected = 0;
        emit actionsChanged();
        return;
    }

    const Entry &e = *ep;
    const QString q = m_actionQuery.trimmed().toLower();
    for (int i = 0; i < e.actions.size(); ++i) {
        const ItemAction &act = e.actions.at(i);
        if (scoreText(act.title, act.detail, act.id, q) > 0) {
            m_filteredActions.push_back(i);
            m_actionsVariant.push_back(QVariantMap{
                {QStringLiteral("id"), act.id},
                {QStringLiteral("title"), act.title},
                {QStringLiteral("detail"), act.detail},
                {QStringLiteral("shortcut"), act.shortcut},
                {QStringLiteral("icon"), actionIcon(act.id)},
                {QStringLiteral("isPrimary"), i == 0},
            });
        }
    }

    if (m_filteredActions.isEmpty() || m_actionSelected >= m_filteredActions.size())
        m_actionSelected = 0;

    emit actionsChanged();
    emit selectionChanged();
}

void Backend::moveSelection(int delta) {
    if (m_actionsOpen) {
        const int n = static_cast<int>(m_filteredActions.size());
        if (n == 0)
            return;
        m_actionSelected = (m_actionSelected + delta % n + n) % n;
        emit selectionChanged();
    } else {
        const int n = static_cast<int>(m_filtered.size());
        if (n == 0)
            return;
        m_userMovedSelection = true;
        m_selected = (m_selected + delta % n + n) % n;
        emit selectionChanged();
        recomputeActions();
    }
}

void Backend::openActions() {
    if (m_settingsOpen || m_filtered.isEmpty())
        return;
    m_actionsOpen = true;
    m_actionQuery.clear();
    m_actionSelected = 0;
    emit actionsOpenChanged();
    emit actionQueryChanged();
    recomputeActions();
}

void Backend::closeActions() {
    if (!m_actionsOpen)
        return;
    m_actionsOpen = false;
    m_actionQuery.clear();
    m_actionSelected = 0;
    emit actionsOpenChanged();
    emit actionQueryChanged();
    emit selectionChanged();
}

void Backend::toggleActions() {
    if (m_actionsOpen)
        closeActions();
    else
        openActions();
}

void Backend::clearActiveQuery() {
    if (m_actionsOpen) {
        setActionQuery({});
    } else {
        m_userMovedSelection = false;
        setQuery({});
    }
}

void Backend::backspaceWord() {
    if (m_actionsOpen)
        setActionQuery(popLastWord(m_actionQuery));
    else
        setQuery(popLastWord(m_query));
}

void Backend::appendNormalizedText(const QString &text) {
    QString normalized;
    normalized.reserve(text.size());
    for (QChar ch : text) {
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r') || ch == QLatin1Char('\t'))
            normalized.append(QLatin1Char(' '));
        else if (ch.unicode() >= 32)
            normalized.append(ch);
    }
    if (normalized.isEmpty())
        return;
    if (m_actionsOpen)
        setActionQuery(m_actionQuery + normalized);
    else
        setQuery(m_query + normalized);
}

void Backend::pasteClipboard() {
    if (auto *cb = QGuiApplication::clipboard())
        appendNormalizedText(cb->text());
}

bool Backend::launchDesktopAppById(const QString &appId, QString *errorOut) {
    for (const DesktopApp &app : m_apps) {
        if (app.id == appId) {
            m_lastLaunchedAppId = app.id;
            ++m_launchedAppCount;
            if (m_launchDisabledForTest)
                return true;
            return DesktopApps::launchApp(app, errorOut);
        }
    }
    if (errorOut)
        *errorOut = QStringLiteral("Application entry not found");
    return false;
}

void Backend::openFolder(const QString &path) {
    if (m_launchDisabledForTest || path.isEmpty())
        return;
    const QString xdgOpen = QStandardPaths::findExecutable(QStringLiteral("xdg-open"));
    if (!xdgOpen.isEmpty())
        QProcess::startDetached(xdgOpen, {path});
}

bool Backend::executeAction(const Entry &entry, const ItemAction &action, bool isPrimary) {
    if (m_mode == Mode::Sample) {
        if (entry.id == QStringLiteral("launcher:settings") &&
            (isPrimary || action.id == QStringLiteral("open-settings"))) {
            openSettings();
            m_lastOutcome = QStringLiteral("launcher:settings:open");
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        if (entry.id == QStringLiteral("omarchy:night-light") &&
            (isPrimary || action.id == QStringLiteral("toggle"))) {
            toggleSampleNightLight();
        }
        m_lastStatus = isPrimary
            ? QStringLiteral("%1 · %2").arg(entry.verb, entry.title)
            : QStringLiteral("%1 · %2").arg(action.title, entry.title);
        m_lastOutcome = isPrimary
            ? QStringLiteral("%1:primary").arg(entry.id)
            : QStringLiteral("%1:%2").arg(entry.id, action.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    // Ambiguous app primary Enter opens the action chooser instead of guessing or duplicating.
    if (isPrimary && entry.ambiguous && entry.kind == QStringLiteral("APP")) {
        openActions();
        setStatusBanner(QStringLiteral("Multiple open windows — choose a target"));
        return false;
    }

    // Window focus actions (re-validate target live; never auto-relaunch stale targets).
    if (action.id == QStringLiteral("focus-editor") ||
        action.id == QStringLiteral("focus-terminal") ||
        action.id == QStringLiteral("focus-window")) {
        const QString targetAddr = !action.targetAddress.isEmpty() ? action.targetAddress : entry.windowAddress;
        QString err;
        if (!m_hyprland->focusWindow(targetAddr, &err)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Target window closed") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("stale:%1").arg(entry.id);
            m_worktrees->pruneStaleLinks(m_hyprland->windows());
            rebuildEntries(true);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_hyprland->clearPreviousWindow();
        m_lastStatus = QStringLiteral("Focused · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner({});
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("new-window") || action.id == QStringLiteral("launch-app")) {
        QString err;
        if (!launchDesktopAppById(entry.appId, &err)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Failed to launch application") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_hyprland->clearPreviousWindow();
        m_lastStatus = QStringLiteral("Launched · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner({});
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("copy-path")) {
        const QString path = !action.targetPath.isEmpty() ? action.targetPath : entry.canonicalPath;
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(path);
        m_lastStatus = QStringLiteral("Copied path");
        m_lastOutcome = QStringLiteral("%1:copy-path").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("open-folder")) {
        const QString path = !action.targetPath.isEmpty() ? action.targetPath : entry.canonicalPath;
        openFolder(path);
        m_hyprland->clearPreviousWindow();
        m_lastStatus = QStringLiteral("Opened folder · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:open-folder").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("link-editor") || action.id == QStringLiteral("link-terminal")) {
        const QString role = (action.id == QStringLiteral("link-editor"))
            ? QStringLiteral("editor")
            : QStringLiteral("terminal");
        QString err;
        if (!linkWorktreeWindow(action.targetPath, role, action.targetAddress, &err)) {
            setStatusBanner(err.isEmpty() ? QStringLiteral("Link failed") : err);
            m_lastOutcome = QStringLiteral("error:%1").arg(action.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_lastStatus = QStringLiteral("Linked %1 window").arg(role);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner(m_lastStatus);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("unlink-editor") || action.id == QStringLiteral("unlink-terminal")) {
        const QString role = (action.id == QStringLiteral("unlink-editor"))
            ? QStringLiteral("editor")
            : QStringLiteral("terminal");
        unlinkWorktreeWindow(action.targetPath, role);
        m_lastStatus = QStringLiteral("Unlinked %1 window").arg(role);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner(m_lastStatus);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("toggle-night-light")) {
        m_controls->toggleNightLight();
        m_nightLightOn = m_controls->nightLight().enabled;
        m_lastStatus = QStringLiteral("Night Light · %1")
                           .arg(m_nightLightOn ? QStringLiteral("on") : QStringLiteral("off"));
        m_lastOutcome = QStringLiteral("omarchy:night-light:toggle");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("refresh-night-light")) {
        m_controls->refreshNightLight();
        m_lastStatus = QStringLiteral("Refreshed Night Light status");
        m_lastOutcome = QStringLiteral("omarchy:night-light:refresh");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("open-settings")) {
        openSettings();
        m_lastOutcome = QStringLiteral("launcher:settings:open");
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("rescan-bookmarks")) {
        rescanBookmarks();
        m_lastStatus = QStringLiteral("Scanned %1 bookmarks").arg(m_bookmarks.size());
        m_lastOutcome = QStringLiteral("launcher:bookmarks:rescan");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("open-bookmark") || action.id == QStringLiteral("open-in-browser")) {
        const bool useSource = (action.id == QStringLiteral("open-in-browser")) ||
                               (m_settings && m_settings->settings().openBookmarksInSourceBrowser);
        const QString preferred = useSource
            ? (!action.targetAddress.isEmpty() ? action.targetAddress : entry.browserId)
            : QString();
        m_lastOpenedUrl = entry.url;
        m_lastOpenedBrowserId = preferred;
        if (!m_openUrlDisabledForTest) {
            QString err;
            const QString verifiedExe = preferred.isEmpty() ? QString() : verifiedExecutableForBrowser(preferred);
            if (!BookmarksImporter::openUrl(entry.url, preferred, verifiedExe, &err)) {
                const QString msg = err.isEmpty() ? QStringLiteral("Failed to open URL") : err;
                setStatusBanner(msg);
                m_lastStatus = msg;
                m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
                emit statusChanged();
                emit executed(m_lastOutcome);
                return false;
            }
        }
        m_hyprland->clearPreviousWindow();
        m_lastStatus = QStringLiteral("Opened · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner({});
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("copy-url")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.url);
        m_lastStatus = QStringLiteral("Copied URL");
        m_lastOutcome = QStringLiteral("%1:copy-url").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("copy-title-url")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(QStringLiteral("%1 - %2").arg(entry.title, entry.url));
        m_lastStatus = QStringLiteral("Copied title & URL");
        m_lastOutcome = QStringLiteral("%1:copy-title-url").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    // Unlinked worktree fallback when Enter pressed directly: open actions to pick/open folder.
    if (isPrimary && entry.kind == QStringLiteral("WORKTREE") && entry.windowAddress.isEmpty()) {
        openActions();
        setStatusBanner(QStringLiteral("No live linked window — choose an action"));
        return false;
    }

    return false;
}

void Backend::activate() {
    if (m_settingsOpen)
        return;
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return;
    const Entry *ep = entryAt(m_filtered.at(m_selected));
    if (!ep)
        return;
    const Entry entryCopy = *ep;

    if (m_actionsOpen) {
        if (m_filteredActions.isEmpty() || m_actionSelected < 0 || m_actionSelected >= m_filteredActions.size())
            return;
        const ItemAction act = entryCopy.actions.at(m_filteredActions.at(m_actionSelected));
        if (executeAction(entryCopy, act, false))
            emit dismissRequested();
        return;
    }

    ItemAction primary;
    if (!entryCopy.actions.isEmpty())
        primary = entryCopy.actions.constFirst();
    if (executeAction(entryCopy, primary, true))
        emit dismissRequested();
}

void Backend::activateIndex(int idx) {
    if (m_actionsOpen)
        setActionSelectedIndex(idx);
    else
        setSelectedIndex(idx);
    activate();
}

bool Backend::triggerActionShortcut(const QString &key) {
    if (!m_actionsOpen || m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return false;
    const QString k = key.trimmed();
    if (k.isEmpty())
        return false;
    const QString target = QStringLiteral("Alt+") + k;
    const Entry *ep = entryAt(m_filtered.at(m_selected));
    if (!ep)
        return false;
    const Entry entryCopy = *ep;
    for (int pos = 0; pos < m_filteredActions.size(); ++pos) {
        const ItemAction &act = entryCopy.actions.at(m_filteredActions.at(pos));
        if (act.shortcut.compare(target, Qt::CaseInsensitive) == 0) {
            setActionSelectedIndex(pos);
            if (executeAction(entryCopy, act, false))
                emit dismissRequested();
            return true;
        }
    }
    // Allow triggering a shortcut on the selected entry even if the filter hid it.
    for (const ItemAction &act : entryCopy.actions) {
        if (act.shortcut.compare(target, Qt::CaseInsensitive) == 0) {
            if (executeAction(entryCopy, act, false))
                emit dismissRequested();
            return true;
        }
    }
    return false;
}

void Backend::pressEscape() {
    if (m_settingsOpen) {
        closeSettings();
        return;
    }
    if (m_actionsOpen) {
        closeActions();
        return;
    }
    if (m_mode == Mode::Live && (!m_settings || m_settings->settings().restoreFocusOnCancel))
        m_hyprland->restorePreviousWindow();
    m_lastOutcome = QStringLiteral("dismissed");
    emit statusChanged();
    emit dismissRequested();
}

void Backend::toggleSampleNightLight() {
    m_nightLightOn = !m_nightLightOn;
    for (Entry &e : m_entries) {
        if (e.id == QStringLiteral("omarchy:night-light")) {
            e.subtitle = m_nightLightOn
                ? QStringLiteral("currently on · warm color temperature (4200K)")
                : QStringLiteral("currently off · warm color temperature");
            break;
        }
    }
    recomputeFilter(true);
}

void Backend::resetForOpen() {
    const bool shouldClear = !m_settings || m_settings->settings().clearQueryOnOpen;
    if (shouldClear) {
        m_query.clear();
        m_selected = 0;
        m_userMovedSelection = false;
    }
    m_actionQuery.clear();
    ++m_queryGen;
    m_actionsOpen = false;
    const bool wasSettingsOpen = m_settingsOpen;
    m_settingsOpen = false;
    m_actionSelected = 0;
    m_statusBanner.clear();
    if (m_mode == Mode::Live) {
        m_hyprland->capturePreviousWindow();
        refreshLiveState();
        rebuildEntries(!shouldClear);
    }
    emit queryChanged();
    emit actionQueryChanged();
    emit actionsOpenChanged();
    if (wasSettingsOpen)
        emit settingsOpenChanged();
    emit statusChanged();
    if (m_mode == Mode::Sample)
        recomputeFilter(!shouldClear);
}

void Backend::markKeyEventStart() {
    m_pendingKeyStartNs = monotonicNs();
}

void Backend::recordOpenLatencyUs(quint64 us) {
    ++m_openCount;
    m_lastOpenUs = us;
    if (us > m_maxOpenUs)
        m_maxOpenUs = us;
    if (m_openSamplesUs.size() < 2048)
        m_openSamplesUs.push_back(us);
    emit statusChanged();
}

void Backend::recordHide() {
    ++m_hideCount;
    emit statusChanged();
}

void Backend::recordFrameRendered() {
    if (m_pendingKeyStartNs <= 0)
        return;
    const qint64 now = monotonicNs();
    const qint64 dt = now - m_pendingKeyStartNs;
    m_pendingKeyStartNs = 0;
    if (dt < 0)
        return;
    const quint64 us = static_cast<quint64>(dt / 1000);
    ++m_keyCount;
    m_lastKeyUs = us;
    if (us > m_maxKeyUs)
        m_maxKeyUs = us;
    if (m_keySamplesUs.size() < 4096)
        m_keySamplesUs.push_back(us);
    emit statusChanged();
}

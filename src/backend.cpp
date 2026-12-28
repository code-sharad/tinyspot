#include "backend.h"
#include "bookmarks.h"
#include "calculator.h"
#include "clipboard_history.h"
#include "desktop_apps.h"
#include "emoji_catalog.h"
#include "file_index.h"
#include "file_preview.h"
#include "google_search.h"
#include "hyprland.h"
#include "omarchy_controls.h"
#include "settings_store.h"
#include "usage_store.h"
#include "worktree_store.h"

#include <QClipboard>
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QPointer>
#include <QProcess>
#include <QSet>
#include <QSettings>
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

QString normalizedEmojiCategory(const QString &raw) {
    const QString id = raw.trimmed();
    if (id.compare(QStringLiteral("Frequent"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Frequent");
    for (const EmojiCategory &cat : EmojiCatalog::categories()) {
        const QString categoryId = QString::fromUtf8(cat.id);
        if (id.compare(categoryId, Qt::CaseInsensitive) == 0)
            return categoryId;
    }
    return {};
}

QString expandUserPath(const QString &raw) {
    QString p = raw.trimmed();
    if (p.isEmpty())
        return {};
    if (p == QLatin1Char('~'))
        return QDir::homePath();
    if (p.startsWith(QLatin1String("~/")))
        return QDir::homePath() + p.mid(1);
    return p;
}

QString fileExtensionLower(const QString &name) {
    const int slash = name.lastIndexOf(QLatin1Char('/'));
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0 || dot < slash || dot + 1 >= name.size())
        return {};
    return name.mid(dot + 1).toLower();
}

const QSet<QString> &imageFileExtensions() {
    static const QSet<QString> exts = {
        QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
        QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp"),
        QStringLiteral("tif"), QStringLiteral("tiff"), QStringLiteral("svg"),
        QStringLiteral("heic"), QStringLiteral("heif"), QStringLiteral("avif"),
        QStringLiteral("ico"), QStringLiteral("psd"), QStringLiteral("raw"),
        QStringLiteral("cr2"), QStringLiteral("nef"), QStringLiteral("dng"),
    };
    return exts;
}

const QSet<QString> &videoFileExtensions() {
    static const QSet<QString> exts = {
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"),
        QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("m4v"),
        QStringLiteral("flv"), QStringLiteral("wmv"), QStringLiteral("mpg"),
        QStringLiteral("mpeg"), QStringLiteral("ogv"), QStringLiteral("3gp"),
    };
    return exts;
}

const QSet<QString> &audioFileExtensions() {
    static const QSet<QString> exts = {
        QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("wav"),
        QStringLiteral("ogg"), QStringLiteral("m4a"), QStringLiteral("opus"),
        QStringLiteral("aac"), QStringLiteral("wma"), QStringLiteral("mid"),
        QStringLiteral("midi"), QStringLiteral("aiff"), QStringLiteral("aif"),
        QStringLiteral("alac"),
    };
    return exts;
}

const QSet<QString> &archiveFileExtensions() {
    static const QSet<QString> exts = {
        QStringLiteral("zip"), QStringLiteral("tar"), QStringLiteral("gz"),
        QStringLiteral("tgz"), QStringLiteral("bz2"), QStringLiteral("xz"),
        QStringLiteral("7z"), QStringLiteral("rar"), QStringLiteral("zst"),
        QStringLiteral("tbz2"), QStringLiteral("txz"),
    };
    return exts;
}

const QSet<QString> &documentFileExtensions() {
    static const QSet<QString> exts = {
        QStringLiteral("txt"), QStringLiteral("text"), QStringLiteral("md"),
        QStringLiteral("markdown"), QStringLiteral("mdown"), QStringLiteral("mkd"),
        QStringLiteral("log"), QStringLiteral("doc"), QStringLiteral("docx"),
        QStringLiteral("odt"), QStringLiteral("rtf"), QStringLiteral("pages"),
        QStringLiteral("csv"), QStringLiteral("tsv"), QStringLiteral("xls"),
        QStringLiteral("xlsx"), QStringLiteral("ods"), QStringLiteral("ppt"),
        QStringLiteral("pptx"), QStringLiteral("odp"), QStringLiteral("epub"),
    };
    return exts;
}

const QSet<QString> &codeFileExtensions() {
    static const QSet<QString> exts = {
        QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("cc"),
        QStringLiteral("cpp"), QStringLiteral("cxx"), QStringLiteral("hpp"),
        QStringLiteral("hh"), QStringLiteral("hxx"), QStringLiteral("m"),
        QStringLiteral("mm"), QStringLiteral("py"), QStringLiteral("pyi"),
        QStringLiteral("js"), QStringLiteral("mjs"), QStringLiteral("cjs"),
        QStringLiteral("jsx"), QStringLiteral("ts"), QStringLiteral("tsx"),
        QStringLiteral("json"), QStringLiteral("jsonc"), QStringLiteral("yaml"),
        QStringLiteral("yml"), QStringLiteral("toml"), QStringLiteral("xml"),
        QStringLiteral("html"), QStringLiteral("htm"), QStringLiteral("css"),
        QStringLiteral("scss"), QStringLiteral("sass"), QStringLiteral("less"),
        QStringLiteral("sh"), QStringLiteral("bash"), QStringLiteral("zsh"),
        QStringLiteral("fish"), QStringLiteral("ps1"), QStringLiteral("bat"),
        QStringLiteral("cmd"), QStringLiteral("sql"), QStringLiteral("go"),
        QStringLiteral("rs"), QStringLiteral("java"), QStringLiteral("kt"),
        QStringLiteral("kts"), QStringLiteral("scala"), QStringLiteral("rb"),
        QStringLiteral("php"), QStringLiteral("lua"), QStringLiteral("pl"),
        QStringLiteral("pm"), QStringLiteral("r"), QStringLiteral("swift"),
        QStringLiteral("cs"), QStringLiteral("dart"), QStringLiteral("ex"),
        QStringLiteral("exs"), QStringLiteral("erl"), QStringLiteral("clj"),
        QStringLiteral("cljs"), QStringLiteral("hs"), QStringLiteral("ml"),
        QStringLiteral("mli"), QStringLiteral("fs"), QStringLiteral("fsx"),
        QStringLiteral("vue"), QStringLiteral("svelte"), QStringLiteral("astro"),
        QStringLiteral("tex"), QStringLiteral("bib"), QStringLiteral("ini"),
        QStringLiteral("cfg"), QStringLiteral("conf"), QStringLiteral("properties"),
        QStringLiteral("cmake"), QStringLiteral("gradle"), QStringLiteral("nix"),
        QStringLiteral("qml"),
    };
    return exts;
}

const QSet<QString> &codeFileBasenames() {
    static const QSet<QString> names = {
        QStringLiteral("makefile"), QStringLiteral("gnumakefile"),
        QStringLiteral("dockerfile"), QStringLiteral("containerfile"),
        QStringLiteral("justfile"), QStringLiteral("cmakelists.txt"),
    };
    return names;
}

struct FileVisual {
    QString iconName;
    QString shortLabel;
    QString typeLabel;
};

FileVisual fileVisualFor(const QString &name, bool isDir) {
    if (isDir)
        return {QStringLiteral("folder"), QStringLiteral("folder"), QStringLiteral("Folder")};
    const QString ext = fileExtensionLower(name);
    if (ext == QLatin1String("pdf"))
        return {QStringLiteral("file-pdf"), QStringLiteral("pdf"), QStringLiteral("PDF document")};
    if (imageFileExtensions().contains(ext))
        return {QStringLiteral("image"), QStringLiteral("image"), QStringLiteral("Image")};
    if (videoFileExtensions().contains(ext))
        return {QStringLiteral("video-camera"), QStringLiteral("video"), QStringLiteral("Video")};
    if (audioFileExtensions().contains(ext))
        return {QStringLiteral("music-notes"), QStringLiteral("audio"), QStringLiteral("Audio")};
    if (archiveFileExtensions().contains(ext))
        return {QStringLiteral("archive"), QStringLiteral("archive"), QStringLiteral("Archive")};
    if (codeFileExtensions().contains(ext) ||
        codeFileBasenames().contains(name.toLower()))
        return {QStringLiteral("code"), QStringLiteral("code"), QStringLiteral("Code")};
    if (documentFileExtensions().contains(ext))
        return {QStringLiteral("file-text"), QStringLiteral("document"), QStringLiteral("Document")};
    return {QStringLiteral("file"), QStringLiteral("file"), QStringLiteral("File")};
}

QString normalizeInputText(const QString &text) {
    QString normalized;
    normalized.reserve(text.size());
    for (QChar ch : text) {
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r') || ch == QLatin1Char('\t'))
            normalized.append(QLatin1Char(' '));
        else if (ch.unicode() >= 32)
            normalized.append(ch);
    }
    return normalized;
}

bool detectReducedMotion() {
    const QByteArray env = qgetenv("TINYSPOT_REDUCED_MOTION").trimmed().toLower();
    if (!env.isEmpty())
        return env == "1" || env == "true" || env == "yes" || env == "on";

    const QString home = QDir::homePath();
    for (const QString &rel : {QStringLiteral("/.config/gtk-3.0/settings.ini"),
                               QStringLiteral("/.config/gtk-4.0/settings.ini")}) {
        const QString path = home + rel;
        if (!QFileInfo::exists(path))
            continue;
        QSettings ini(path, QSettings::IniFormat);
        for (const QString &key : {QStringLiteral("Settings/gtk-enable-animations"),
                                   QStringLiteral("gtk-enable-animations")}) {
            if (!ini.contains(key))
                continue;
            const QString value = ini.value(key).toString().trimmed().toLower();
            if (value == "false" || value == "0")
                return true;
            break;
        }
    }
    const QString kde = home + QStringLiteral("/.config/kdeglobals");
    if (QFileInfo::exists(kde)) {
        QSettings ini(kde, QSettings::IniFormat);
        if (ini.contains(QStringLiteral("KDE/AnimationDurationFactor")) &&
            ini.value(QStringLiteral("KDE/AnimationDurationFactor")).toDouble() <= 0.0)
            return true;
    }
    return false;
}

} // namespace

Backend::Backend(const QString &backendName, QObject *parent)
    : Backend(backendName, Mode::Sample, parent) {}

Backend::Backend(const QString &backendName, Mode mode, QObject *parent)
    : QObject(parent)
    , m_mode(mode)
    , m_hyprland(new HyprlandAdapter(this))
    , m_desktop(new DesktopIntegration(this))
    , m_worktrees(new WorktreeStore())
    , m_controls(new OmarchyControls(QString(), this))
    , m_settings(new SettingsStore())
    , m_usage(new UsageStore(QString(), this))
    , m_preview(new FilePreviewService(this))
    , m_googleClient(new GoogleSearchClient(this))
    , m_backendName(backendName) {
    m_reducedMotion = detectReducedMotion();
    connect(m_preview, &FilePreviewService::previewChanged, this, &Backend::previewChanged);
    connect(m_googleClient, &GoogleSearchClient::suggestionsReady, this,
            [this](const QString &query, const QStringList &suggestions) {
        if (!m_googleMode || !m_settings ||
            !m_settings->settings().googleSearchEnabled ||
            !m_settings->settings().googleSuggestionsEnabled) {
            return;
        }
        if (query != m_googleSuggestionsQuery)
            return;
        if (suggestions == m_googleSuggestions)
            return;
        m_googleSuggestions = suggestions;
        recomputeFilter(true);
    });
    connect(m_googleClient, &GoogleSearchClient::suggestionsFailed, this,
            [this](const QString &query) {
        if (query == m_googleSuggestionsQuery)
            m_googleSuggestionsQuery.clear();
    });

    if (m_mode == Mode::Sample) {
        m_usage->setAutoSaveEnabled(false);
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
        if (m_preview)
            m_preview->setEnabled(m_settings->settings().filePreviewEnabled);
        m_usage->load();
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
        m_lockPollTimer = new QTimer(this);
        m_lockPollTimer->setInterval(250);
        connect(m_lockPollTimer, &QTimer::timeout, this, &Backend::pollLockState);
        connect(m_hyprland, &HyprlandAdapter::lockStateChanged, this, [this](bool locked) {
            if (!locked)
                return;
            clearSensitiveCaches();
            if (!m_query.isEmpty()) {
                m_userMovedSelection = false;
                setQuery({});
            }
            if (m_panelVisible) {
                QTimer::singleShot(0, this, [this]() {
                    if (m_hyprland && m_hyprland->locked())
                        emit dismissRequested();
                });
            }
        });
        connect(m_controls, &OmarchyControls::nightLightChanged, this, [this]() {
            m_nightLightOn = m_controls->nightLight().enabled;
            rebuildEntries(true);
        });
        connect(m_controls, &OmarchyControls::commandsChanged, this, [this]() {
            rebuildEntries(true);
        });
        m_worktrees->load();
        reloadDesktopApps();
        refreshLiveState();
        rebuildEntries(false);
        // Kick off non-blocking background bookmark discovery & file indexing.
        rescanBookmarks();
        rescanFiles();
    }
}

Backend::~Backend() {
    if (m_lockPollTimer)
        m_lockPollTimer->stop();
    m_bookmarkScanGen.fetch_add(1, std::memory_order_relaxed);
    if (m_fileScanGen)
        m_fileScanGen->fetch_add(1, std::memory_order_relaxed);
    if (m_googleClient)
        m_googleClient->cancel();
    if (m_preview)
        m_preview->setVisible(false);
    clearClipboardMemory();
    delete m_worktrees;
    m_worktrees = nullptr;
    delete m_settings;
    m_settings = nullptr;
}

QVector<Entry> Backend::sampleEntries() const {
    QVector<Entry> entries = {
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
                {QStringLiteral("new-window"), QStringLiteral("New Window"), QStringLiteral("Open a blank browser window"), QStringLiteral("Alt+N"), {}, {}},
                {QStringLiteral("new-incognito"), QStringLiteral("New Incognito Window"), QStringLiteral("Private browsing session"), QStringLiteral("Alt+I"), {}, {}},
                {QStringLiteral("copy-desktop-path"), QStringLiteral("Copy Desktop Entry Path"), QStringLiteral("/usr/share/applications/google-chrome.desktop"), QStringLiteral("Alt+C"), {}, QStringLiteral("/usr/share/applications/google-chrome.desktop")},
                {QStringLiteral("reveal"), QStringLiteral("Reveal in File Manager"), QStringLiteral("Open containing directory"), QStringLiteral("Alt+R"), {}, QStringLiteral("/usr/share/applications")},
            },
        },
        {
            QStringLiteral("terminal:ghostty-launcher"),
            QStringLiteral("TERMINAL"),
            QStringLiteral("TERM"),
            QStringLiteral("Ghostty · tinyspot"),
            QStringLiteral("workspace 3 · zsh · ~/Work/tinyspot"),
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
                {QStringLiteral("copy-cwd"), QStringLiteral("Copy working directory"), QStringLiteral("~/Work/tinyspot"), QStringLiteral("Alt+C"), {}, {}},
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

    if (!m_settings)
        return entries;
    const LauncherSettings &s = m_settings->settings();
    QVector<Entry> visible;
    visible.reserve(entries.size());
    for (Entry &e : entries) {
        if (!s.showWindows && (e.kind == QLatin1String("WINDOW") || e.kind == QLatin1String("TERMINAL")))
            continue;
        if (!s.showApps && e.kind == QLatin1String("APP"))
            continue;
        if (!s.showSystemControls && e.kind == QLatin1String("OMARCHY"))
            continue;
        visible.push_back(std::move(e));
    }
    return visible;
}

QString Backend::shortenPath(const QString &path) {
    const QString home = QDir::homePath();
    if (!home.isEmpty() && path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    return path;
}

QString Backend::entryIcon(const Entry &e) {
    if (!e.iconGlyph.isEmpty())
        return e.iconGlyph;
    if (e.id == QStringLiteral("omarchy:night-light"))
        return QStringLiteral("\U000F0594"); // nf-md-weather_night
    if (e.id == QStringLiteral("omarchy:theme"))
        return QStringLiteral("\U000F03D8"); // nf-md-palette
    if (e.id == QStringLiteral("launcher:settings"))
        return QStringLiteral("\U000F0493"); // nf-md-cog
    if (e.kind == QStringLiteral("CALC"))
        return QStringLiteral("\U000F00EC"); // nf-md-calculator
    if (e.kind == QStringLiteral("CLIP"))
        return QStringLiteral("\U000F0147"); // nf-md-clipboard_text_outline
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
    if (e.kind == QStringLiteral("GOOGLE"))
        return QStringLiteral("\U000F0349"); // nf-md-magnify
    return QStringLiteral("\U000F0493");
}

QString Backend::entryIconName(const Entry &e) {
    if (!e.iconName.isEmpty())
        return e.iconName;
    if (e.id == QStringLiteral("omarchy:night-light"))
        return QStringLiteral("moon");
    if (e.id == QStringLiteral("omarchy:theme"))
        return QStringLiteral("palette");
    if (e.id == QStringLiteral("launcher:settings"))
        return QStringLiteral("gear");
    if (e.kind == QStringLiteral("CALC"))
        return QStringLiteral("calculator");
    if (e.kind == QStringLiteral("CLIP")) {
        if (!e.id.startsWith(QStringLiteral("clip:")))
            return QStringLiteral("clipboard");
        return e.canonicalPath.isEmpty() ? QStringLiteral("text-align-left")
                                         : QStringLiteral("image");
    }
    if (e.kind == QStringLiteral("WORKTREE"))
        return QStringLiteral("branch");
    if (e.kind == QStringLiteral("TERMINAL"))
        return QStringLiteral("terminal");
    if (e.kind == QStringLiteral("WINDOW"))
        return QStringLiteral("window");
    if (e.kind == QStringLiteral("APP"))
        return QStringLiteral("apps");
    if (e.kind == QStringLiteral("OMARCHY"))
        return QStringLiteral("gear");
    if (e.kind == QStringLiteral("FILE"))
        return fileVisualFor(e.title, e.isDirectory).iconName;
    if (e.kind == QStringLiteral("BOOKMARK"))
        return QStringLiteral("bookmark");
    if (e.kind == QStringLiteral("EMOJI"))
        return QStringLiteral("face");
    if (e.kind == QStringLiteral("GOOGLE"))
        return QStringLiteral("search");
    return QStringLiteral("gear");
}

QString Backend::actionIconName(const QString &actionId) {
    if (actionId == QStringLiteral("focus-editor") || actionId == QStringLiteral("focus-window"))
        return QStringLiteral("window");
    if (actionId == QStringLiteral("focus-terminal") || actionId == QStringLiteral("focus-term") ||
        actionId == QStringLiteral("new-term"))
        return QStringLiteral("terminal");
    if (actionId == QStringLiteral("open-folder") || actionId == QStringLiteral("reveal"))
        return QStringLiteral("folder");
    if (actionId == QStringLiteral("copy-path") || actionId == QStringLiteral("copy-cwd"))
        return QStringLiteral("copy");
    if (actionId == QStringLiteral("new-window"))
        return QStringLiteral("window");
    if (actionId == QStringLiteral("new-incognito"))
        return QStringLiteral("incognito");
    if (actionId.startsWith(QLatin1String("desktop-action:"))) {
        const QString lower = actionId.toLower();
        if (lower.contains(QLatin1String("incognito")) || lower.contains(QLatin1String("private")))
            return QStringLiteral("incognito");
        if (lower.contains(QLatin1String("window")) || lower.contains(QLatin1String("new")))
            return QStringLiteral("window");
        return QStringLiteral("apps");
    }
    if (actionId == QStringLiteral("copy-desktop-path") || actionId == QStringLiteral("copy-exec")
        || actionId == QStringLiteral("copy-path"))
        return QStringLiteral("copy");
    if (actionId == QStringLiteral("reveal"))
        return QStringLiteral("folder");
    if (actionId == QStringLiteral("link-editor") || actionId == QStringLiteral("link-terminal"))
        return QStringLiteral("link");
    if (actionId == QStringLiteral("unlink-editor") || actionId == QStringLiteral("unlink-terminal"))
        return QStringLiteral("unlink");
    if (actionId == QStringLiteral("toggle") || actionId == QStringLiteral("toggle-night-light") ||
        actionId == QStringLiteral("enable-warm"))
        return QStringLiteral("moon");
    if (actionId == QStringLiteral("refresh-night-light"))
        return QStringLiteral("refresh");
    if (actionId == QStringLiteral("reset-auto") || actionId == QStringLiteral("reset-ranking") ||
        actionId == QStringLiteral("restore"))
        return QStringLiteral("restore");
    if (actionId == QStringLiteral("preview") || actionId == QStringLiteral("apply"))
        return QStringLiteral("palette");
    if (actionId == QStringLiteral("open-file"))
        return QStringLiteral("file");
    if (actionId == QStringLiteral("open-settings"))
        return QStringLiteral("gear");
    if (actionId == QStringLiteral("diagnostics"))
        return QStringLiteral("pulse");
    if (actionId == QStringLiteral("launch-app"))
        return QStringLiteral("play");
    if (actionId == QStringLiteral("open-bookmark") || actionId == QStringLiteral("open-in-browser") ||
        actionId == QStringLiteral("open-google"))
        return QStringLiteral("open-external");
    if (actionId == QStringLiteral("copy-url") || actionId == QStringLiteral("copy-title-url") ||
        actionId == QStringLiteral("copy-result") || actionId == QStringLiteral("copy-expr") ||
        actionId == QStringLiteral("copy-clip") || actionId == QStringLiteral("copy-filename") ||
        actionId == QStringLiteral("copy-emoji") || actionId == QStringLiteral("copy-emoji-label") ||
        actionId == QStringLiteral("copy-label"))
        return QStringLiteral("copy");
    if (actionId == QStringLiteral("use-result"))
        return QStringLiteral("calculator");
    if (actionId == QStringLiteral("run-omarchy"))
        return QStringLiteral("play");
    if (actionId == QStringLiteral("paste-clip"))
        return QStringLiteral("clipboard");
    if (actionId == QStringLiteral("open-clip"))
        return QStringLiteral("open-external");
    if (actionId == QStringLiteral("clear-clip-view"))
        return QStringLiteral("trash");
    return QStringLiteral("chevron-right");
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
    if (actionId == QStringLiteral("open-bookmark") || actionId == QStringLiteral("open-in-browser") ||
        actionId == QStringLiteral("open-google"))
        return QStringLiteral("\U000F03CC"); // open-in-new
    if (actionId == QStringLiteral("copy-url") || actionId == QStringLiteral("copy-title-url") ||
        actionId == QStringLiteral("copy-result") || actionId == QStringLiteral("copy-expr") ||
        actionId == QStringLiteral("copy-clip") || actionId == QStringLiteral("copy-filename") ||
        actionId == QStringLiteral("copy-emoji") || actionId == QStringLiteral("copy-emoji-label") ||
        actionId == QStringLiteral("copy-label"))
        return QStringLiteral("\U000F018F"); // copy
    if (actionId == QStringLiteral("use-result"))
        return QStringLiteral("\U000F00EC"); // calc
    if (actionId == QStringLiteral("run-omarchy"))
        return QStringLiteral("\U000F040A"); // play
    if (actionId == QStringLiteral("paste-clip"))
        return QStringLiteral("\U000F0192"); // paste
    if (actionId == QStringLiteral("open-clip"))
        return QStringLiteral("\U000F03CC"); // open-in-new
    if (actionId == QStringLiteral("clear-clip-view"))
        return QStringLiteral("\U000F01B4"); // trash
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
    if (kind == QStringLiteral("CALC"))
        return QStringLiteral("Calculator");
    if (kind == QStringLiteral("CLIP"))
        return QStringLiteral("Clipboard");
    if (kind == QStringLiteral("EMOJI"))
        return QStringLiteral("Emoji");
    if (kind == QStringLiteral("GOOGLE"))
        return QStringLiteral("Google");
    if (kind == QStringLiteral("LAUNCHER"))
        return QStringLiteral("Launcher");
    return kind;
}

QString Backend::groupDisplayLabel(const QString &kind) {
    if (kind == QStringLiteral("CALC"))
        return QStringLiteral("CALCULATOR");
    if (kind == QStringLiteral("CLIP"))
        return QStringLiteral("CLIPBOARD");
    if (kind == QStringLiteral("WORKTREE"))
        return QStringLiteral("WORKTREES");
    if (kind == QStringLiteral("WINDOW") || kind == QStringLiteral("TERMINAL"))
        return QStringLiteral("OPEN WINDOWS");
    if (kind == QStringLiteral("APP"))
        return QStringLiteral("APPLICATIONS");
    if (kind == QStringLiteral("BOOKMARK"))
        return QStringLiteral("BOOKMARKS");
    if (kind == QStringLiteral("FILE"))
        return QStringLiteral("FILES");
    if (kind == QStringLiteral("OMARCHY"))
        return QStringLiteral("SYSTEM");
    if (kind == QStringLiteral("GOOGLE"))
        return QStringLiteral("GOOGLE SEARCH");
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
    if (m_googleClient)
        m_googleClient->cancel();
    m_googleMode = false;
    m_googleQuery.clear();
    m_googleSuggestionsQuery.clear();
    m_googleSuggestions.clear();
    delete m_settings;
    m_settings = new SettingsStore(path);
    m_rawBookmarksByBrowser.clear();
    m_bookmarkCache.clear();
    if (m_mode == Mode::Live) {
        m_settings->load();
        if (m_preview) {
            m_preview->clearAll();
            m_preview->setEnabled(m_settings->settings().filePreviewEnabled);
        }
        rescanBookmarks();
        rebuildEntries(false);
    }
    emit settingsChanged();
    syncPreviewSelection();
}

void Backend::setDesktopConfigDirForTest(const QString &dir) {
    if (!m_desktop)
        return;
    m_desktop->setSkipHyprctlForTest(true);
    m_desktop->setConfigDirForTest(dir);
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

void Backend::setGoogleSuggestEndpointForTest(const QUrl &url, int debounceMs) {
    if (m_googleClient)
        m_googleClient->setEndpointForTest(url, debounceMs);
    m_googleSuggestionsQuery.clear();
    m_googleSuggestions.clear();
}

QString Backend::settingsConfigPath() const {
    return m_settings ? m_settings->configPath() : QString();
}

void Backend::setUsageStatePathForTest(const QString &path) {
    delete m_usage;
    m_usage = new UsageStore(path, this);
    m_usage->setAutoSaveEnabled(true);
    m_usage->load();
    emit usageChanged();
}

void Backend::setClipboardHistoryPathForTest(const QString &path) {
    m_clipboardPathOverride = path;
    clearClipboardMemory();
}

void Backend::setFileIndexSnapshotForTest(const FileIndexSnapshot &snap) {
    m_fileScanGen->fetch_add(1, std::memory_order_relaxed);
    m_fileIndex = snap;
    m_filesScanning = false;
    emit filesChanged();
    recomputeFilter(true);
}

int Backend::usageItemCount() const {
    return m_usage ? m_usage->itemCount() : 0;
}

QStringList Backend::effectiveFileRoots() const {
    if (m_settings && m_settings->settings().fileSearchRootsConfigured)
        return m_settings->settings().fileSearchRoots;
    return FileIndex::defaultRoots();
}

const Entry *Backend::entryAt(int idx) const {
    if (idx < 0)
        return nullptr;
    const int baseCount = static_cast<int>(m_entries.size());
    if (idx < baseCount)
        return &m_entries.at(idx);
    const int bmIdx = idx - baseCount;
    const int bmCount = static_cast<int>(m_bookmarkEntries.size());
    if (bmIdx < bmCount)
        return &m_bookmarkEntries.at(bmIdx);
    const int transIdx = bmIdx - bmCount;
    if (transIdx >= 0 && transIdx < m_transientEntries.size())
        return &m_transientEntries.at(transIdx);
    return nullptr;
}

int Backend::totalEntryCount() const {
    return static_cast<int>(m_entries.size() + m_bookmarkEntries.size() + m_transientEntries.size());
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

bool Backend::extractPrefixQuery(const QString &rawQuery, const QString &prefix, QString *subQueryOut) const {
    if (prefix.isEmpty())
        return false;
    const QString trigger = prefix.toLower() + QLatin1Char(' ');
    const QString lower = rawQuery.toLower();
    if (!lower.startsWith(trigger))
        return false;
    if (subQueryOut)
        *subQueryOut = lower.mid(trigger.size()).trimmed();
    return true;
}

bool Backend::extractPrefixQueryPreserveCase(const QString &rawQuery,
                                             const QString &prefix,
                                             QString *subQueryOut) {
    if (prefix.isEmpty())
        return false;
    const QString trigger = prefix.toLower() + QLatin1Char(' ');
    if (!rawQuery.toLower().startsWith(trigger))
        return false;
    if (subQueryOut)
        *subQueryOut = rawQuery.mid(trigger.size()).trimmed();
    return true;
}

bool Backend::extractBookmarkQuery(const QString &rawQuery, QString *subQueryOut) const {
    if (!m_settings)
        return false;
    const QString prefix = LauncherSettings::normalizeBookmarkPrefix(m_settings->settings().bookmarkPrefix);
    return extractPrefixQuery(rawQuery, prefix, subQueryOut);
}

Entry Backend::makeFileEntry(const FileHit &hit) const {
    Entry e;
    e.id = QStringLiteral("file:%1").arg(hit.fullPath);
    e.kind = QStringLiteral("FILE");
    e.badge = QStringLiteral("FILE");
    e.title = hit.name;
    e.subtitle = hit.dirDisplay;
    e.verb = QStringLiteral("Open");
    e.keywords = QStringLiteral("%1 %2 file").arg(hit.name, hit.dirDisplay);
    e.canonicalPath = hit.fullPath;
    e.sourcePriority = hit.isDir ? 32 : 36;
    e.isDirectory = hit.isDir;
    e.iconGlyph = hit.isDir ? QStringLiteral("\U000F024B") : QStringLiteral("\U000F09EE");

    const QString parentDir = QFileInfo(hit.fullPath).absolutePath();
    e.actions = {
        {QStringLiteral("open-file"), hit.isDir ? QStringLiteral("Open folder") : QStringLiteral("Open file"),
         hit.dirDisplay, QStringLiteral("Enter"), {}, hit.fullPath},
        {QStringLiteral("reveal"), QStringLiteral("Reveal containing folder"),
         shortenPath(parentDir), QStringLiteral("Alt+O"), {}, parentDir},
        {QStringLiteral("copy-path"), QStringLiteral("Copy full path"),
         hit.fullPath, QStringLiteral("Alt+C"), {}, hit.fullPath},
        {QStringLiteral("copy-filename"), QStringLiteral("Copy file name"),
         hit.name, QStringLiteral("Alt+N"), {}, hit.name},
    };
    return e;
}

Entry Backend::makeClipboardEntry(const ClipboardItem &item) const {
    Entry e;
    e.id = QStringLiteral("clip:%1").arg(item.historyIndex);
    e.kind = QStringLiteral("CLIP");
    e.badge = QStringLiteral("CLIP");
    e.title = item.preview;
    e.subtitle = QStringLiteral("#%1").arg(item.historyIndex + 1);
    e.verb = QStringLiteral("Copy");
    e.sourcePriority = 250;
    e.iconGlyph = (item.type == QLatin1String("image"))
        ? QStringLiteral("\U000F02E9")
        : QStringLiteral("\U000F0147");
    e.rawText = item.text;
    e.canonicalPath = item.imagePath;
    e.historyIndex = item.historyIndex;

    if (item.type == QLatin1String("text")) {
        e.actions = {
            {QStringLiteral("copy-clip"), QStringLiteral("Copy to clipboard"),
             QStringLiteral("Place on Wayland clipboard"), QStringLiteral("Enter"), {}, {}},
            {QStringLiteral("paste-clip"), QStringLiteral("Paste into active window"),
             QStringLiteral("Via omarchy-clipboard-paste-text"), QStringLiteral("Alt+P"), {}, {}},
            {QStringLiteral("open-clip"), QStringLiteral("Open entry"),
             QStringLiteral("URL in browser or text in editor"), QStringLiteral("Alt+O"), {}, {}},
            {QStringLiteral("clear-clip-view"), QStringLiteral("Clear in-memory view"),
             QStringLiteral("Does not delete Omarchy history"), QStringLiteral("Alt+X"), {}, {}},
        };
    } else {
        e.actions = {
            {QStringLiteral("open-clip"), QStringLiteral("Open image"),
             shortenPath(item.imagePath), QStringLiteral("Enter"), {}, item.imagePath},
            {QStringLiteral("copy-path"), QStringLiteral("Copy image path"),
             item.imagePath, QStringLiteral("Alt+C"), {}, item.imagePath},
            {QStringLiteral("clear-clip-view"), QStringLiteral("Clear in-memory view"),
             QStringLiteral("Does not delete Omarchy history"), QStringLiteral("Alt+X"), {}, {}},
        };
    }
    return e;
}

void Backend::applyFileIndexResult(FileIndexSnapshot snap, quint64 gen) {
    if (gen != m_fileScanGen->load(std::memory_order_relaxed))
        return;
    m_fileIndex = std::move(snap);
    m_filesScanning = false;
    emit filesChanged();
    if (m_fileMode || (m_settings && m_settings->settings().includeFilesInGlobalSearch && m_query.trimmed().size() >= 2))
        recomputeFilter(true);
}

void Backend::ensureClipboardLoaded() {
    if (m_clipboardLoaded || m_clipboardLoading)
        return;
    if (!m_settings || !m_settings->settings().clipboardEnabled)
        return;
    m_clipboardItems.clear();
    m_clipboardLoading = true;
    emit clipboardLoadingChanged();
    const quint64 gen = ++m_clipboardLoadGen;
    const QString path = m_clipboardPathOverride;
    QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, path, gen]() {
        QString err;
        QVector<ClipboardItem> items = ClipboardHistory::loadFromFile(path, &err);
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, items = std::move(items), err, gen]() {
            if (!self)
                return;
            self->applyClipboardLoadResult(std::move(items), err, gen);
        }, Qt::QueuedConnection);
    });
}

void Backend::applyClipboardLoadResult(QVector<ClipboardItem> items, const QString &error, quint64 gen) {
    if (gen != m_clipboardLoadGen)
        return;
    if (m_clipboardLoading) {
        m_clipboardLoading = false;
        emit clipboardLoadingChanged();
    }
    if (!m_clipboardMode || !m_settings || !m_settings->settings().clipboardEnabled)
        return;
    m_clipboardLoaded = true;
    m_clipboardItems = std::move(items);
    if (!error.isEmpty() && m_clipboardItems.isEmpty())
        setStatusBanner(error);
    recomputeFilter(true);
}

void Backend::clearClipboardMemory() {
    ++m_clipboardLoadGen;
    if (m_clipboardLoading) {
        m_clipboardLoading = false;
        emit clipboardLoadingChanged();
    }
    if (m_preview)
        m_preview->clearAll();
    if (!m_clipboardItems.isEmpty()) {
        for (ClipboardItem &it : m_clipboardItems)
            it.text.clear();
        m_clipboardItems.clear();
    }
    m_clipboardLoaded = false;
}

void Backend::clearSensitiveCaches() {
    if (m_preview)
        m_preview->clearAll();
    clearClipboardMemory();
    const bool hadGoogle = m_googleMode || !m_googleSuggestions.isEmpty() ||
                           !m_googleSuggestionsQuery.isEmpty();
    if (m_googleClient)
        m_googleClient->cancel();
    m_googleSuggestions.clear();
    m_googleSuggestionsQuery.clear();
    if (m_clipboardMode) {
        m_clipboardMode = false;
        m_transientEntries.clear();
    m_emojiSections.clear();
        m_query.clear();
        ++m_queryGen;
        emit queryChanged();
        recomputeFilter(false);
    } else if (hadGoogle && m_googleMode) {
        // Re-render the visible direct search row without retaining suggestions or issuing network I/O.
        recomputeFilter(false, {}, false);
    }
}

void Backend::recordUsageIfEligible(const Entry &entry) {
    if (!m_usage || !m_settings || !m_settings->settings().adaptiveRankingEnabled)
        return;
    if (entry.kind == QLatin1String("CALC") || entry.kind == QLatin1String("CLIP") ||
        entry.kind == QLatin1String("GOOGLE"))
        return;
    // Never store query text for bookmarks (privacy) or when in clipboard mode.
    const QString qForStore = (entry.kind == QLatin1String("BOOKMARK") || m_clipboardMode)
        ? QString()
        : m_query.trimmed().toLower();
    m_usage->recordActivation(entry.id, qForStore);
    emit usageChanged();
}

void Backend::setSettingsSaveError(const QString &error) {
    if (m_settingsSaveError == error)
        return;
    m_settingsSaveError = error;
    emit settingsSaveErrorChanged();
}

bool Backend::persistSettings() {
    if (m_mode != Mode::Live || !m_settings)
        return true;
    QString saveErr;
    if (!m_settings->save(&saveErr)) {
        const QString msg = saveErr.isEmpty() ? QStringLiteral("Failed to save settings") : saveErr;
        setSettingsSaveError(msg);
        setStatusBanner(msg);
        return false;
    }
    const QString previous = m_settingsSaveError;
    setSettingsSaveError({});
    if (!previous.isEmpty() && m_statusBanner == previous)
        setStatusBanner({});
    return true;
}

bool Backend::saveAndNotifySettings(bool rebuild, bool rescan) {
    const bool saved = persistSettings();
    if (rescan && m_mode == Mode::Live)
        rescanBookmarks();
    if (rebuild) {
        if (m_mode == Mode::Live)
            rebuildEntries(true);
        else if (m_mode == Mode::Sample)
            m_entries = sampleEntries();
    }
    emit settingsChanged();
    if (m_mode == Mode::Sample)
        recomputeFilter(true);
    return saved;
}

void Backend::setBookmarksEnabled(bool on) {
    if (!m_settings || m_settings->settings().bookmarksEnabled == on)
        return;
    m_settings->settings().bookmarksEnabled = on;
    persistSettings();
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
    applyPrefixSetting(LauncherSettings::PrefixSource::Bookmarks, prefix);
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
    persistSettings();
    emit settingsChanged();
    emit themeSettingChanged(effective);
}

void Backend::setAppearanceMode(const QString &mode) {
    if (!m_settings)
        return;
    const QString normalized = (mode == QLatin1String("light") || mode == QLatin1String("system"))
        ? mode
        : QStringLiteral("dark");
    if (m_settings->settings().appearanceMode == normalized)
        return;
    m_settings->settings().appearanceMode = normalized;
    persistSettings();
    emit settingsChanged();
    emit appearanceSettingChanged(normalized);
}

void Backend::setSurfaceMode(const QString &mode) {
    if (!m_settings)
        return;
    const QString normalized = mode == QLatin1String("solid") ? QStringLiteral("solid")
                                                               : QStringLiteral("frosted");
    if (m_settings->settings().surfaceMode == normalized)
        return;
    m_settings->settings().surfaceMode = normalized;
    persistSettings();
    emit settingsChanged();
    emit surfaceSettingChanged(normalized);
}

void Backend::setCornerRadiusOverride(int r) {
    if (!m_settings)
        return;
    const int norm = (r < 0) ? -1 : std::clamp(r, 0, 16);
    if (m_settings->settings().cornerRadiusOverride == norm)
        return;
    m_settings->settings().cornerRadiusOverride = norm;
    persistSettings();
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

void Backend::setShowFooterStrip(bool on) {
    if (!m_settings || m_settings->settings().showFooterStrip == on)
        return;
    m_settings->settings().showFooterStrip = on;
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
    persistSettings();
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

void Backend::setCalculatorEnabled(bool on) {
    if (!m_settings || m_settings->settings().calculatorEnabled == on)
        return;
    m_settings->settings().calculatorEnabled = on;
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setFileSearchEnabled(bool on) {
    if (!m_settings || m_settings->settings().fileSearchEnabled == on)
        return;
    m_settings->settings().fileSearchEnabled = on;
    persistSettings();
    emit settingsChanged();
    if (!on) {
        m_fileScanGen->fetch_add(1, std::memory_order_relaxed);
        m_fileIndex = FileIndexSnapshot{};
        m_filesScanning = false;
        if (m_preview)
            m_preview->clearAll();
        emit filesChanged();
        recomputeFilter(true);
        return;
    }
    if (m_mode == Mode::Live)
        rescanFiles();
    recomputeFilter(true);
}

void Backend::setFilePreviewEnabled(bool on) {
    if (!m_settings || m_settings->settings().filePreviewEnabled == on)
        return;
    m_settings->settings().filePreviewEnabled = on;
    if (m_preview) {
        m_preview->setEnabled(on);
        if (!on)
            m_preview->clearAll();
    }
    saveAndNotifySettings(false, false);
    syncPreviewSelection();
}

void Backend::toggleFilePreview() {
    setFilePreviewEnabled(!filePreviewEnabled());
}

QVariantMap Backend::preview() const {
    return m_preview ? m_preview->preview() : QVariantMap{};
}

QQuickImageProvider *Backend::createFilePreviewImageProvider() {
    return m_preview ? m_preview->createImageProvider() : nullptr;
}

void Backend::setFilePreviewPaneAvailable(bool available) {
    if (m_previewPaneAvailable == available)
        return;
    m_previewPaneAvailable = available;
    if (m_preview)
        m_preview->setPaneAvailable(available);
    if (available)
        syncPreviewSelection();
}

void Backend::setFilePreviewDebounceMsForTest(int ms) {
    if (m_preview)
        m_preview->setDebounceMsForTest(ms);
}

void Backend::setFilePreviewWorkerDelayMsForTest(int ms) {
    if (m_preview)
        m_preview->setWorkerDelayMsForTest(ms);
}

int Backend::filePreviewCacheImageBytesForTest() const {
    return m_preview ? m_preview->cacheImageBytesForTest() : 0;
}

int Backend::filePreviewCacheTextCharsForTest() const {
    return m_preview ? m_preview->cacheTextCharsForTest() : 0;
}

int Backend::filePreviewCacheEntriesForTest() const {
    return m_preview ? m_preview->cacheEntryCountForTest() : 0;
}

int Backend::filePreviewWorkerRunsForTest() const {
    return m_preview ? m_preview->workerRunCountForTest() : 0;
}

void Backend::syncPreviewSelection() {
    if (!m_preview)
        return;
    const bool enabled = filePreviewEnabled();
    if (!enabled) {
        m_preview->setEnabled(false);
        m_preview->clearSelection();
        return;
    }
    m_preview->setEnabled(true);
    if (!m_panelVisible || (!m_fileMode && !m_clipboardMode)) {
        m_preview->clearSelection();
        return;
    }
    const Entry *entry = nullptr;
    if (!m_filtered.isEmpty() && m_selected >= 0 && m_selected < m_filtered.size())
        entry = entryAt(m_filtered.at(m_selected));

    if (m_fileMode) {
        if (!entry || entry->kind != QLatin1String("FILE") || entry->canonicalPath.isEmpty()) {
            m_preview->clearSelection(QStringLiteral("file"),
                                      QStringLiteral("Select a file to preview"));
            return;
        }
        m_preview->selectFile(entry->canonicalPath, entry->title, entry->isDirectory);
        return;
    }

    if (!entry || entry->kind != QLatin1String("CLIP") ||
        entry->id == QLatin1String("launcher:enable-clipboard") || entry->historyIndex < 0) {
        const bool clipboardEnabled = m_settings && m_settings->settings().clipboardEnabled;
        QString message;
        if (!clipboardEnabled)
            message = QStringLiteral("Enable clipboard history to preview entries");
        else if (m_clipboardLoading)
            message = QStringLiteral("Loading clipboard history…");
        else if (m_clipboardItems.isEmpty())
            message = QStringLiteral("No clipboard entries to preview");
        else
            message = QStringLiteral("Select a clipboard entry to preview");
        m_preview->clearSelection(QStringLiteral("clipboard"), message);
        return;
    }
    if (!entry->canonicalPath.isEmpty()) {
        m_preview->selectClipboardImage(entry->id, entry->canonicalPath, entry->title,
                                        entry->historyIndex);
    } else {
        m_preview->selectClipboardText(entry->id, entry->rawText, entry->title,
                                       static_cast<int>(entry->rawText.size()),
                                       entry->historyIndex);
    }
}

void Backend::setFilePrefix(const QString &prefix) {
    applyPrefixSetting(LauncherSettings::PrefixSource::Files, prefix);
}

void Backend::setIncludeFilesInGlobalSearch(bool on) {
    if (!m_settings || m_settings->settings().includeFilesInGlobalSearch == on)
        return;
    m_settings->settings().includeFilesInGlobalSearch = on;
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setClipboardEnabled(bool on) {
    if (!m_settings || m_settings->settings().clipboardEnabled == on)
        return;
    m_settings->settings().clipboardEnabled = on;
    clearClipboardMemory();
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setClipboardPrefix(const QString &prefix) {
    applyPrefixSetting(LauncherSettings::PrefixSource::Clipboard, prefix);
}

void Backend::setEmojiEnabled(bool on) {
    if (!m_settings || m_settings->settings().emojiEnabled == on)
        return;
    m_settings->settings().emojiEnabled = on;
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setEmojiPrefix(const QString &prefix) {
    applyPrefixSetting(LauncherSettings::PrefixSource::Emoji, prefix);
}

void Backend::setGoogleSearchEnabled(bool on) {
    if (!m_settings || m_settings->settings().googleSearchEnabled == on)
        return;
    m_settings->settings().googleSearchEnabled = on;
    if (!on) {
        if (m_googleClient)
            m_googleClient->cancel();
        m_googleSuggestions.clear();
        m_googleSuggestionsQuery.clear();
    }
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setGoogleSearchPrefix(const QString &prefix) {
    applyPrefixSetting(LauncherSettings::PrefixSource::Google, prefix);
}

void Backend::setPrefixError(const QString &error) {
    if (m_prefixError == error)
        return;
    m_prefixError = error;
    emit prefixErrorChanged();
}

bool Backend::applyPrefixSetting(LauncherSettings::PrefixSource source, const QString &prefix) {
    if (!m_settings)
        return false;
    LauncherSettings &s = m_settings->settings();
    const QString norm = LauncherSettings::normalizePrefixFor(source, prefix);
    if (LauncherSettings::prefixValue(s, source) == norm) {
        setPrefixError({});
        return true;
    }
    LauncherSettings::PrefixSource owner;
    if (LauncherSettings::findPrefixOwner(s, norm, source, &owner)) {
        setPrefixError(QStringLiteral("Prefix \"%1\" is already used by %2")
                           .arg(norm, LauncherSettings::prefixLabel(owner)));
        return false;
    }
    LauncherSettings::setPrefixValue(s, source, norm);
    setPrefixError({});
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
    return true;
}

void Backend::setGoogleSuggestionsEnabled(bool on) {
    if (!m_settings || m_settings->settings().googleSuggestionsEnabled == on)
        return;
    m_settings->settings().googleSuggestionsEnabled = on;
    if (m_googleClient)
        m_googleClient->cancel();
    m_googleSuggestions.clear();
    m_googleSuggestionsQuery.clear();
    saveAndNotifySettings(false, false);
    recomputeFilter(true);
}

void Backend::setAdaptiveRankingEnabled(bool on) {
    if (!m_settings || m_settings->settings().adaptiveRankingEnabled == on)
        return;
    m_settings->settings().adaptiveRankingEnabled = on;
    saveAndNotifySettings(false, false);
    emit usageChanged();
    recomputeFilter(true);
}

QString Backend::fileSearchRootError(const QString &path) const {
    if (!m_settings)
        return QStringLiteral("Settings unavailable");
    const QString p = expandUserPath(path);
    if (p.isEmpty())
        return QStringLiteral("Enter a folder path");
    if (!QDir::isAbsolutePath(p))
        return QStringLiteral("Folder must be an absolute path or start with ~/");
    const QString cleanPath = QDir::cleanPath(p);
    const QFileInfo fi(cleanPath);
    if (!fi.exists())
        return QStringLiteral("Folder does not exist");
    if (!fi.isDir())
        return QStringLiteral("Path is not a folder");
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty())
        return QStringLiteral("Folder cannot be resolved");
    const QStringList list = m_settings->settings().fileSearchRootsConfigured
        ? m_settings->settings().fileSearchRoots
        : FileIndex::defaultRoots();
    if (list.contains(canon))
        return QStringLiteral("Folder is already listed");
    if (list.size() >= 10)
        return QStringLiteral("Maximum of 10 file search roots reached");
    return {};
}

bool Backend::addFileSearchRoot(const QString &path) {
    if (!m_settings || !fileSearchRootError(path).isEmpty())
        return false;
    const QFileInfo fi(expandUserPath(path));
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty())
        return false;

    QStringList list = m_settings->settings().fileSearchRootsConfigured
        ? m_settings->settings().fileSearchRoots
        : FileIndex::defaultRoots();
    if (list.contains(canon) || list.size() >= 10)
        return false;
    const QStringList oldRoots = m_settings->settings().fileSearchRoots;
    const bool oldConfigured = m_settings->settings().fileSearchRootsConfigured;
    list.push_back(canon);
    m_settings->settings().fileSearchRoots = list;
    m_settings->settings().fileSearchRootsConfigured = true;
    if (m_mode == Mode::Live && !persistSettings()) {
        m_settings->settings().fileSearchRoots = oldRoots;
        m_settings->settings().fileSearchRootsConfigured = oldConfigured;
        emit settingsChanged();
        return false;
    }
    if (m_mode == Mode::Sample) {
        emit settingsChanged();
        emit filesChanged();
        recomputeFilter(true);
        return true;
    }
    emit settingsChanged();
    rescanFiles();
    emit filesChanged();
    return true;
}

void Backend::removeFileSearchRoot(const QString &path) {
    if (!m_settings)
        return;
    QStringList list = m_settings->settings().fileSearchRootsConfigured
        ? m_settings->settings().fileSearchRoots
        : FileIndex::defaultRoots();
    if (list.removeAll(path) == 0)
        return;
    m_settings->settings().fileSearchRoots = list;
    m_settings->settings().fileSearchRootsConfigured = true;
    saveAndNotifySettings(false, false);
    if (m_mode == Mode::Live)
        rescanFiles();
    emit filesChanged();
}

void Backend::rescanFilesSync() {
    if (!m_settings || !m_settings->settings().fileSearchEnabled)
        return;
    const quint64 gen = m_fileScanGen->fetch_add(1, std::memory_order_relaxed) + 1;
    const QStringList roots = effectiveFileRoots();
    FileIndexSnapshot snap = FileIndex::build(roots, FileIndex::kDefaultMaxEntries, m_fileScanGen.get(), gen);
    applyFileIndexResult(std::move(snap), gen);
}

void Backend::rescanFiles() {
    if (!m_settings || !m_settings->settings().fileSearchEnabled)
        return;
    if (m_mode == Mode::Sample) {
        emit filesChanged();
        return;
    }
    if (m_syncBookmarksForTest) {
        rescanFilesSync();
        return;
    }

    const auto scanToken = m_fileScanGen;
    const quint64 gen = scanToken->fetch_add(1, std::memory_order_relaxed) + 1;
    const QStringList roots = effectiveFileRoots();
    m_filesScanning = true;
    emit filesChanged();

    QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, gen, roots, scanToken]() {
        if (!self)
            return;
        FileIndexSnapshot snap = FileIndex::build(roots, FileIndex::kDefaultMaxEntries, scanToken.get(), gen);
        QMetaObject::invokeMethod(QCoreApplication::instance(), [self, snap = std::move(snap), gen]() mutable {
            if (!self)
                return;
            self->applyFileIndexResult(std::move(snap), gen);
        }, Qt::QueuedConnection);
    });
}

void Backend::resetUsageHistory() {
    if (m_usage) {
        m_usage->reset();
        if (m_emojiCategory == QLatin1String("Frequent")) {
            m_emojiCategory = QStringLiteral("Smileys");
            emit emojiCategoryChanged();
        }
        emit usageChanged();
    }
    m_lastStatus = QStringLiteral("Usage ranking cleared");
    emit statusChanged();
    recomputeFilter(true);
}

void Backend::enterFileMode() {
    if (!m_settings)
        return;
    const QString prefix = LauncherSettings::normalizePrefix(m_settings->settings().filePrefix, QStringLiteral("f"));
    closeSettings();
    closeActions();
    m_userMovedSelection = false;
    setQuery(prefix + QLatin1Char(' '));
}

void Backend::enterClipboardMode() {
    if (!m_settings)
        return;
    const QString prefix = LauncherSettings::normalizePrefix(m_settings->settings().clipboardPrefix, QStringLiteral("cb"));
    closeSettings();
    closeActions();
    m_userMovedSelection = false;
    setQuery(prefix + QLatin1Char(' '));
}

QVariantList Backend::emojiCategories() const {
    QVariantList out;
    const auto &catalog = EmojiCatalog::all();
    for (const EmojiCategory &cat : EmojiCatalog::categories()) {
        int count = 0;
        for (const EmojiEntry &em : catalog) {
            if (QLatin1String(em.category) == QLatin1String(cat.id))
                ++count;
        }
        out.push_back(QVariantMap{
            {QStringLiteral("id"), QString::fromUtf8(cat.id)},
            {QStringLiteral("title"), QString::fromUtf8(cat.title)},
            {QStringLiteral("icon"), QString::fromUtf8(cat.icon)},
            {QStringLiteral("count"), count},
        });
    }
    return out;
}

QString Backend::emojiCategoryTitle() const {
    if (m_emojiCategory == QLatin1String("Frequent"))
        return QStringLiteral("Frequently used");
    return EmojiCatalog::categoryTitle(m_emojiCategory);
}

void Backend::setEmojiCategory(const QString &category) {
    const QString id = normalizedEmojiCategory(category);
    if (id.isEmpty() || m_emojiCategory == id)
        return;
    m_emojiCategory = id;
    emit emojiCategoryChanged();
}

int Backend::emojiCategoryStartIndex(const QString &category) const {
    const QString id = normalizedEmojiCategory(category);
    for (const QVariant &v : m_emojiSections) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("id")).toString() == id)
            return map.value(QStringLiteral("startIndex")).toInt();
    }
    return -1;
}

void Backend::moveEmojiRow(int rowDelta) {
    if (m_actionsOpen || m_filtered.isEmpty() || m_emojiSections.isEmpty() || rowDelta == 0)
        return;
    const int cols = emojiGridColumns();
    struct RowSpan {
        int start;
        int count;
        QString id;
    };
    QVector<RowSpan> rows;
    rows.reserve(m_emojiSections.size() * 6);
    int curRow = -1;
    int curCol = 0;
    for (const QVariant &v : m_emojiSections) {
        const QVariantMap m = v.toMap();
        const int secStart = m.value(QStringLiteral("startIndex")).toInt();
        const int secCount = m.value(QStringLiteral("count")).toInt();
        const QString secId = m.value(QStringLiteral("id")).toString();
        for (int off = 0; off < secCount; off += cols) {
            const int len = std::min(cols, secCount - off);
            const int rowStart = secStart + off;
            if (m_selected >= rowStart && m_selected < rowStart + len) {
                curRow = static_cast<int>(rows.size());
                curCol = m_selected - rowStart;
            }
            rows.push_back({rowStart, len, secId});
        }
    }
    if (curRow < 0 || rows.isEmpty())
        return;
    const int nRows = static_cast<int>(rows.size());
    const int targetRow = std::clamp(curRow + rowDelta, 0, nRows - 1);
    const RowSpan &target = rows.at(targetRow);
    const int targetIdx = target.start + std::min(curCol, target.count - 1);
    setSelectedIndex(targetIdx);
    setEmojiCategory(target.id);
}

void Backend::selectEmojiCategory(const QString &category) {
    const QString id = normalizedEmojiCategory(category);
    if (id.isEmpty())
        return;
    const QString prevCategory = m_emojiCategory;
    if (!m_emojiMode) {
        m_emojiCategory = id;
        if (m_emojiCategory != prevCategory)
            emit emojiCategoryChanged();
        return;
    }
    const QString prefix = m_settings
        ? LauncherSettings::normalizePrefix(m_settings->settings().emojiPrefix, QStringLiteral("em"))
        : QStringLiteral("em");
    const QString base = prefix + QLatin1Char(' ');
    if (m_query != base) {
        setQuery(base);
    } else if (m_emojiSections.isEmpty()) {
        recomputeFilter(true);
    }
    const int startIdx = emojiCategoryStartIndex(id);
    if (startIdx >= 0 && startIdx < m_filtered.size()) {
        m_emojiCategory = id;
        m_userMovedSelection = true;
        if (m_selected != startIdx) {
            m_selected = startIdx;
            emit selectionChanged();
            recomputeActions();
        }
    }
    if (m_emojiCategory != prevCategory)
        emit emojiCategoryChanged();
    emit emojiCategoryJumpRequested(m_emojiCategory);
}

QVariantList Backend::frequentEmojis() const {
    QVariantList out;
    if (!m_usage || (m_settings && !m_settings->settings().adaptiveRankingEnabled))
        return out;

    struct Ranked {
        int score;
        int catalogIndex;
        QString id;
    };
    const auto &catalog = EmojiCatalog::all();
    QVector<Ranked> ranked;
    for (int i = 0; i < catalog.size(); ++i) {
        const QString id = EmojiCatalog::stableId(catalog.at(i).emoji);
        const int sc = m_usage->scoreBoost(id);
        if (sc > 0)
            ranked.push_back({sc, i, id});
    }
    if (ranked.isEmpty())
        return out;

    std::sort(ranked.begin(), ranked.end(), [](const Ranked &a, const Ranked &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.catalogIndex < b.catalogIndex;
    });

    const int keep = std::min(6, static_cast<int>(ranked.size()));
    out.reserve(keep);
    for (int i = 0; i < keep; ++i) {
        const EmojiEntry &em = catalog.at(ranked.at(i).catalogIndex);
        out.push_back(QVariantMap{
            {QStringLiteral("id"), ranked.at(i).id},
            {QStringLiteral("icon"), QString::fromUtf8(em.emoji)},
            {QStringLiteral("label"), QString::fromUtf8(em.label)},
        });
    }
    return out;
}

void Backend::enterEmojiMode() {
    if (!m_settings)
        return;
    const QString prefix = LauncherSettings::normalizePrefix(m_settings->settings().emojiPrefix, QStringLiteral("em"));
    closeSettings();
    closeActions();
    m_userMovedSelection = false;
    setQuery(prefix + QLatin1Char(' '));
}

void Backend::enterGoogleMode() {
    if (!m_settings || !m_settings->settings().googleSearchEnabled)
        return;
    const QString prefix = LauncherSettings::normalizePrefix(m_settings->settings().googleSearchPrefix, QStringLiteral("gg"));
    closeSettings();
    closeActions();
    m_userMovedSelection = false;
    setQuery(prefix + QLatin1Char(' '));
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

    persistSettings();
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

QString Backend::customBookmarkPathError(const QString &path) const {
    if (!m_settings)
        return QStringLiteral("Settings unavailable");
    const QString p = expandUserPath(path);
    if (p.isEmpty())
        return QStringLiteral("Enter a bookmark path");
    if (!QDir::isAbsolutePath(p))
        return QStringLiteral("Path must be absolute or start with ~/");
    const QString cleanPath = QDir::cleanPath(p);
    if (!QFileInfo::exists(cleanPath))
        return QStringLiteral("Path does not exist");
    const QStringList list = m_settings->settings().customBookmarkPaths;
    if (list.contains(cleanPath))
        return QStringLiteral("Path is already listed");
    if (list.size() >= 20)
        return QStringLiteral("Maximum of 20 custom bookmark paths reached");
    return {};
}

bool Backend::addCustomBookmarkPath(const QString &path) {
    if (!m_settings || !customBookmarkPathError(path).isEmpty())
        return false;
    const QString p = QDir::cleanPath(expandUserPath(path));
    QStringList list = m_settings->settings().customBookmarkPaths;
    if (list.contains(p) || list.size() >= 20)
        return false;
    const QStringList oldList = m_settings->settings().customBookmarkPaths;
    list.push_back(p);
    m_settings->settings().customBookmarkPaths = list;
    if (m_mode == Mode::Live && !persistSettings()) {
        m_settings->settings().customBookmarkPaths = oldList;
        emit settingsChanged();
        return false;
    }
    if (m_mode == Mode::Sample) {
        emit settingsChanged();
        recomputeFilter(true);
        return true;
    }
    emit settingsChanged();
    rescanBookmarks();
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
    const bool onboardingDone = m_settings->settings().hasCompletedOnboarding;
    m_settings->reset();
    m_settings->settings().hasCompletedOnboarding = onboardingDone;
    if (m_googleClient)
        m_googleClient->cancel();
    m_googleMode = false;
    m_googleQuery.clear();
    m_googleSuggestionsQuery.clear();
    m_googleSuggestions.clear();
    if (m_mode == Mode::Live) {
        persistSettings();
        m_rawBookmarksByBrowser.clear();
        m_bookmarkCache.clear();
        rescanBookmarks();
        m_fileScanGen->fetch_add(1, std::memory_order_relaxed);
        m_fileIndex = FileIndexSnapshot{};
        m_filesScanning = false;
        emit filesChanged();
        rescanFiles();
        rebuildEntries(true);
    } else {
        for (BrowserBookmarkSource &src : m_bookmarkSources)
            src.enabled = !m_settings->settings().disabledBrowsers.contains(src.id);
        rebuildBookmarkSourcesVariant();
        m_entries = sampleEntries();
        emit bookmarksChanged();
        emit filesChanged();
        recomputeFilter(true);
    }
    if (m_preview) {
        m_preview->clearAll();
        m_preview->setEnabled(m_settings->settings().filePreviewEnabled);
    }
    syncPreviewSelection();
    setPrefixError({});
    emit settingsChanged();
    emit themeSettingChanged(m_settings->settings().themeId);
    emit appearanceSettingChanged(m_settings->settings().appearanceMode);
    emit surfaceSettingChanged(m_settings->settings().surfaceMode);
    emit cornerRadiusSettingChanged(m_settings->settings().cornerRadiusOverride);
    emit closeOnBlurChanged(m_settings->settings().closeOnBlur);
    m_lastStatus = QStringLiteral("Settings reset to defaults");
    emit statusChanged();
}

void Backend::resetAppearance() {
    if (!m_settings)
        return;
    LauncherSettings &s = m_settings->settings();
    s.themeId = QStringLiteral("tinyspot");
    s.appearanceMode = QStringLiteral("dark");
    s.surfaceMode = QStringLiteral("frosted");
    s.cornerRadiusOverride = -1;
    s.compactRows = false;
    s.showIcons = true;
    s.showSectionHeaders = true;
    s.showFooterStrip = true;
    const bool saved = persistSettings();
    if (m_mode == Mode::Live) {
        rebuildEntries(true);
    } else if (m_mode == Mode::Sample) {
        m_entries = sampleEntries();
        recomputeFilter(true);
    }
    emit settingsChanged();
    emit themeSettingChanged(s.themeId);
    emit appearanceSettingChanged(s.appearanceMode);
    emit surfaceSettingChanged(s.surfaceMode);
    emit cornerRadiusSettingChanged(s.cornerRadiusOverride);
    m_lastStatus = saved ? QStringLiteral("Appearance reset to defaults")
                         : QStringLiteral("Appearance reset, but settings could not be saved");
    emit statusChanged();
}

void Backend::setReducedMotion(bool on) {
    if (m_reducedMotion == on)
        return;
    m_reducedMotion = on;
    emit reducedMotionChanged();
}

void Backend::openOnboarding() {
    if (m_actionsOpen)
        closeActions();
    if (m_desktop)
        m_desktop->refresh();
    if (m_onboardingOpen)
        return;
    m_onboardingOpen = true;
    emit onboardingOpenChanged();
}

void Backend::completeOnboarding() {
    bool changed = false;
    if (m_settings && !m_settings->settings().hasCompletedOnboarding) {
        m_settings->settings().hasCompletedOnboarding = true;
        changed = true;
        if (m_mode == Mode::Live)
            persistSettings();
    }
    if (!m_onboardingOpen) {
        if (changed)
            emit settingsChanged();
        return;
    }
    m_onboardingOpen = false;
    if (changed)
        emit settingsChanged();
    emit onboardingOpenChanged();
}

void Backend::finishOnboarding() {
    completeOnboarding();
}

void Backend::dismissOnboarding() {
    completeOnboarding();
}

void Backend::noteShortcutActivated() {
    if (m_onboardingOpen)
        emit onboardingShortcutTriggered();
}

void Backend::openSettings() {
    if (m_settingsOpen || m_onboardingOpen)
        return;
    if (m_actionsOpen)
        closeActions();
    setPrefixError({});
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
    m_controls->refreshStayAwake();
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
        if (w.windowClass.compare(QStringLiteral("tinyspot"), Qt::CaseInsensitive) == 0)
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
                               !app.execRaw.isEmpty() ? app.execRaw : app.id,
                               QStringLiteral("Enter"),
                               {},
                               {}});
        }

        // Track used Alt+<key> shortcuts so native desktop actions and manage
        // actions never collide.
        QSet<QChar> usedAltKeys;
        for (const ItemAction &existing : actions) {
            if (existing.shortcut.startsWith(QLatin1String("Alt+")) && existing.shortcut.size() == 5)
                usedAltKeys.insert(existing.shortcut.at(4).toUpper());
        }
        auto pickShortcut = [&](const QString &label, std::initializer_list<char> preferred) -> QString {
            for (char ch : preferred) {
                const QChar key = QChar(QLatin1Char(ch)).toUpper();
                if (!usedAltKeys.contains(key)) {
                    usedAltKeys.insert(key);
                    return QStringLiteral("Alt+%1").arg(key);
                }
            }
            for (QChar ch : label.toUpper()) {
                if (ch >= QLatin1Char('A') && ch <= QLatin1Char('Z') && !usedAltKeys.contains(ch)) {
                    usedAltKeys.insert(ch);
                    return QStringLiteral("Alt+%1").arg(ch);
                }
            }
            return {};
        };

        // Add native [Desktop Action ...] entries (e.g. New Window, Incognito).
        for (const DesktopAppAction &da : app.actions) {
            const QString lowerName = da.name.toLower();
            const bool isPlainNewWin = !matches.isEmpty()
                                       && (lowerName == QLatin1String("new window")
                                           || lowerName == QLatin1String("open a new window"));
            if (isPlainNewWin)
                continue;
            const QString sc = (lowerName.contains(QLatin1String("incognito"))
                                || lowerName.contains(QLatin1String("private")))
                ? pickShortcut(da.name, {'I', 'P', 'W'})
                : (lowerName.contains(QLatin1String("window"))
                   ? pickShortcut(da.name, {'N', 'W', 'D'})
                   : pickShortcut(da.name, {}));
            const QString detail = (lowerName.contains(QLatin1String("incognito"))
                                    || lowerName.contains(QLatin1String("private")))
                ? QStringLiteral("Private browsing session")
                : (lowerName.contains(QLatin1String("window"))
                   ? QStringLiteral("Open a fresh window")
                   : QStringLiteral("Application action"));
            actions.push_back({QStringLiteral("desktop-action:%1").arg(da.id),
                               da.name,
                               detail,
                               sc,
                               {},
                               {}});
        }

        if (!app.desktopFile.isEmpty()) {
            actions.push_back({QStringLiteral("copy-desktop-path"),
                               QStringLiteral("Copy Desktop Entry Path"),
                               app.desktopFile,
                               pickShortcut(QStringLiteral("Copy"), {'C'}),
                               {},
                               app.desktopFile});
        }
        if (!app.execRaw.isEmpty()) {
            actions.push_back({QStringLiteral("copy-exec"),
                               QStringLiteral("Copy Exec Command"),
                               app.execRaw,
                               pickShortcut(QStringLiteral("Exec"), {'E'}),
                               {},
                               app.execRaw});
        }
        if (!app.desktopFile.isEmpty()) {
            const QString desktopDir = QFileInfo(app.desktopFile).absolutePath();
            actions.push_back({QStringLiteral("reveal"),
                               QStringLiteral("Reveal in File Manager"),
                               QStringLiteral("Open containing directory"),
                               pickShortcut(QStringLiteral("Reveal"), {'R'}),
                               {},
                               desktopDir});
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

    // 4. Explicit allowlisted Omarchy controls (hidden when binary is unavailable).
    if (allowSystem) {
        if (nl.available) {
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

        for (const OmarchyCommandSpec &cmd : m_controls->commands()) {
            if (!cmd.available)
                continue;
            QString subtitle = cmd.subtitle;
            if (cmd.id == QLatin1String("omarchy:toggle-idle") && m_controls->stayAwakeKnown()) {
                subtitle = m_controls->stayAwakeEnabled()
                    ? QStringLiteral("currently staying awake · prevent sleep/idle")
                    : QStringLiteral("currently allowing idle · normal sleep");
            }
            Entry ce;
            ce.id = cmd.id;
            ce.kind = QStringLiteral("OMARCHY");
            ce.badge = QStringLiteral("SYS");
            ce.title = cmd.title;
            ce.subtitle = subtitle;
            ce.verb = cmd.verb;
            ce.keywords = cmd.keywords;
            ce.sourcePriority = 92;
            ce.iconGlyph = cmd.iconGlyph;
            ce.iconName = cmd.iconName;
            if (cmd.requiresConfirmation) {
                ce.actions = {
                    {QStringLiteral("run-omarchy"), QStringLiteral("Confirm %1").arg(cmd.title),
                     subtitle, QStringLiteral("Enter"), cmd.id, {}},
                    {QStringLiteral("cancel-action"), QStringLiteral("Cancel"),
                     QStringLiteral("Return without running"), QStringLiteral("Esc"), {}, {}},
                };
            } else {
                ce.actions = {
                    {QStringLiteral("run-omarchy"), cmd.title, subtitle, QStringLiteral("Enter"), cmd.id, {}},
                };
            }
            entries.push_back(std::move(ce));
        }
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
                {QStringLiteral("rescan-files"), QStringLiteral("Rescan file index"), QStringLiteral("Rebuild local filename index"), QStringLiteral("Alt+F"), {}, {}},
                {QStringLiteral("reset-ranking"), QStringLiteral("Reset local ranking"), QStringLiteral("Clear learned usage weights"), QStringLiteral("Alt+U"), {}, {}},
            },
        });
    }

    const QString prevId = preserveSelection ? selectedEntryId() : QString();
    m_entries = std::move(entries);
    recomputeFilter(preserveSelection, prevId);
}

bool Backend::registerWorktree(const QString &path, const QString &name, QString *errorOut) {
    const QVector<WorktreeEntry> prev = m_worktrees->entries();
    if (!m_worktrees->upsertWorktree(path, name, {}, errorOut))
        return false;
    if (m_mode == Mode::Live) {
        QString saveErr;
        if (!m_worktrees->save(&saveErr)) {
            m_worktrees->restoreEntries(prev);
            if (errorOut)
                *errorOut = saveErr.isEmpty() ? QStringLiteral("Failed to save worktree config") : saveErr;
            return false;
        }
        rebuildEntries(true);
    }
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

int Backend::scoreFuzzy(const QString &textLower, const QString &tok) {
    if (tok.size() < 2 || tok.size() > textLower.size())
        return 0;
    qsizetype ti = 0;
    int score = 0;
    int consecutive = 0;
    qsizetype lastMatch = -2;
    for (qsizetype i = 0; i < textLower.size() && ti < tok.size(); ++i) {
        if (textLower.at(i) == tok.at(ti)) {
            ++ti;
            int bonus = 8;
            if (i == 0 || !textLower.at(i - 1).isLetterOrNumber())
                bonus += 14; // word start bonus
            if (i == lastMatch + 1) {
                ++consecutive;
                bonus += std::min(16, consecutive * 6);
            } else {
                consecutive = 0;
            }
            score += bonus;
            lastMatch = i;
        }
    }
    if (ti != tok.size())
        return 0;
    return std::min(68, score); // stay below exact/prefix/substring matches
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
            else if (const int fz = scoreFuzzy(t, tok); fz > 0)
                total += fz;
            else
                return 0;
        }
    }
    return total;
}

int Backend::scoreEntry(const Entry &e, const QString &queryLower) const {
    const int base = scoreText(e.title, e.subtitle, e.keywords, queryLower);
    if (base <= 0)
        return 0;
    // Live-context boost breaks close ties without overpowering a strong exact title match.
    const int ctxBoost = std::clamp(e.sourcePriority, 0, 500);
    int usageBoost = 0;
    if (m_usage && (!m_settings || m_settings->settings().adaptiveRankingEnabled) &&
        e.kind != QLatin1String("CALC") && e.kind != QLatin1String("CLIP")) {
        usageBoost = m_usage->scoreBoost(e.id, queryLower);
    }
    return base * 10 + ctxBoost + usageBoost * 3;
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
    if (m_emojiMode && !m_emojiSections.isEmpty()) {
        for (const QVariant &v : m_emojiSections) {
            const QVariantMap m = v.toMap();
            const int start = m.value(QStringLiteral("startIndex")).toInt();
            const int count = m.value(QStringLiteral("count")).toInt();
            if (m_selected >= start && m_selected < start + count) {
                setEmojiCategory(m.value(QStringLiteral("id")).toString());
                break;
            }
        }
    }
    emit selectionChanged();
    recomputeActions();
    syncPreviewSelection();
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

QString Backend::selectedEntryIconName() const {
    if (m_filtered.isEmpty() || m_selected < 0 || m_selected >= m_filtered.size())
        return {};
    const Entry *e = entryAt(m_filtered.at(m_selected));
    return e ? entryIconName(*e) : QString();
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
    if (m_fileMode) {
        if (m_filesScanning)
            return QStringLiteral("Indexing files…");
        if (m_fileIndex.count() == 0)
            return QStringLiteral("No files indexed yet");
        return QStringLiteral("No matching files");
    }
    if (m_clipboardMode) {
        if (!m_settings || !m_settings->settings().clipboardEnabled)
            return QStringLiteral("Clipboard history is turned off");
        if (m_clipboardLoading)
            return QStringLiteral("Loading clipboard history…");
        return QStringLiteral("No matching clipboard entries");
    }
    if (m_emojiMode)
        return QStringLiteral("No matching emojis");
    if (m_googleMode)
        return QStringLiteral("Type to search Google");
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
    if (!on)
        cancelPendingFileDrag();
    if (m_preview) {
        m_preview->setVisible(on);
        if (on)
            syncPreviewSelection();
    }
    if (m_lockPollTimer) {
        if (on) {
            m_lockPollTimer->start();
            pollLockState();
        } else {
            m_lockPollTimer->stop();
        }
    }
    emit panelVisibleChanged();
}

void Backend::pollLockState() {
    if (m_mode != Mode::Live || !m_hyprland || !m_hyprland->available())
        return;
    m_hyprland->refreshLockState();
}

void Backend::setStatusBanner(const QString &msg) {
    const QString clean = msg.simplified();
    if (m_statusBanner == clean)
        return;
    m_statusBanner = clean;
    emit statusChanged();
}

QString Backend::statsLine() const {
    QString line = QStringLiteral(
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
    if (m_preview) {
        const QVector<quint64> latencies = m_preview->previewLatencySamplesUs();
        const QVector<quint64> cached = m_preview->cachedPreviewLatencySamplesUs();
        quint64 maxLatency = 0;
        for (quint64 sample : latencies)
            maxLatency = std::max(maxLatency, sample);
        quint64 maxCached = 0;
        for (quint64 sample : cached)
            maxCached = std::max(maxCached, sample);
        line += QStringLiteral(
                    " previews=%1 preview_med_us=%2 preview_p95_us=%3 preview_max_us=%4 "
                    "preview_cache_med_us=%5 preview_cache_p95_us=%6 preview_cache_max_us=%7 "
                    "preview_workers=%8")
                    .arg(static_cast<int>(latencies.size()))
                    .arg(percentileUs(latencies, 50))
                    .arg(percentileUs(latencies, 95))
                    .arg(maxLatency)
                    .arg(percentileUs(cached, 50))
                    .arg(percentileUs(cached, 95))
                    .arg(maxCached)
                    .arg(m_preview->workerRunCountForTest());
    }
    return line;
}

void Backend::recomputeFilter(bool preserveSelection,
                              const QString &prevIdOverride,
                              bool allowGoogleRequest) {
    const QString prevId = prevIdOverride.isEmpty() ? selectedEntryId() : prevIdOverride;
    const QString rawTrimmed = m_query.trimmed();
    const QString q = rawTrimmed.toLower();

    QString bookmarkSubQuery;
    QString fileSubQuery;
    QString clipSubQuery;
    QString emojiSubQuery;
    QString googleSubQuery;

    const QString fPrefix = m_settings
        ? LauncherSettings::normalizePrefix(m_settings->settings().filePrefix, QStringLiteral("f"))
        : QStringLiteral("f");
    const QString cbPrefix = m_settings
        ? LauncherSettings::normalizePrefix(m_settings->settings().clipboardPrefix, QStringLiteral("cb"))
        : QStringLiteral("cb");
    const QString emPrefix = m_settings
        ? LauncherSettings::normalizePrefix(m_settings->settings().emojiPrefix, QStringLiteral("em"))
        : QStringLiteral("em");
    const QString gPrefix = m_settings
        ? LauncherSettings::normalizePrefix(m_settings->settings().googleSearchPrefix, QStringLiteral("gg"))
        : QStringLiteral("gg");

    const bool bmMode = (m_mode == Mode::Live) && extractBookmarkQuery(m_query, &bookmarkSubQuery);
    const bool fMode = !bmMode && m_settings &&
                       (m_mode == Mode::Live || m_fileIndex.count() > 0) &&
                       extractPrefixQuery(m_query, fPrefix, &fileSubQuery);
    const bool cbMode = !bmMode && !fMode && m_settings &&
                        (m_mode == Mode::Live || !m_clipboardPathOverride.isEmpty()) &&
                        extractPrefixQuery(m_query, cbPrefix, &clipSubQuery);
    const bool emMode = !bmMode && !fMode && !cbMode &&
                        extractPrefixQuery(m_query, emPrefix, &emojiSubQuery);
    const bool gmMode = !bmMode && !fMode && !cbMode && !emMode && m_settings &&
                        extractPrefixQueryPreserveCase(m_query, gPrefix, &googleSubQuery);

    if (m_clipboardMode && !cbMode)
        clearClipboardMemory();

    if (!gmMode) {
        if (m_googleClient && (m_googleMode || !m_googleSuggestions.isEmpty() ||
                               !m_googleSuggestionsQuery.isEmpty())) {
            m_googleClient->cancel();
        }
        m_googleQuery.clear();
        m_googleSuggestions.clear();
        m_googleSuggestionsQuery.clear();
    }

    m_bookmarkMode = bmMode;
    m_fileMode = fMode;
    m_clipboardMode = cbMode;
    m_emojiMode = emMode;
    m_googleMode = gmMode;
    m_emojiSearchActive = emMode && !emojiSubQuery.isEmpty();
    m_transientEntries.clear();
    m_emojiSections.clear();

    if (gmMode) {
        m_googleQuery = googleSubQuery;
        const bool enabled = m_settings && m_settings->settings().googleSearchEnabled;
        const bool suggestionsOn = enabled && m_settings && m_settings->settings().googleSuggestionsEnabled;
        if (!enabled || googleSubQuery.isEmpty() || !suggestionsOn) {
            if (m_googleClient)
                m_googleClient->cancel();
            m_googleSuggestions.clear();
            m_googleSuggestionsQuery.clear();
        } else if (m_googleSuggestionsQuery != googleSubQuery) {
            m_googleSuggestions.clear();
            if (allowGoogleRequest) {
                m_googleSuggestionsQuery = googleSubQuery;
                if (m_googleClient)
                    m_googleClient->request(googleSubQuery);
            } else {
                m_googleSuggestionsQuery.clear();
            }
        }
    }

    struct Scored {
        int index;
        int score;
    };
    QVector<Scored> matches;

    const int baseCount = static_cast<int>(m_entries.size());
    const int transBase = baseCount + static_cast<int>(m_bookmarkEntries.size());

    auto addDisabledSourceRow = [&](const QString &id, const QString &kind, const QString &badge,
                                    const QString &title, const QString &subtitle,
                                    const QString &glyph) {
        Entry prompt;
        prompt.id = id;
        prompt.kind = kind;
        prompt.badge = badge;
        prompt.title = title;
        prompt.subtitle = subtitle;
        prompt.verb = QStringLiteral("Settings");
        prompt.iconGlyph = glyph;
        prompt.sourcePriority = 500;
        prompt.actions = {
            {QStringLiteral("open-settings"), QStringLiteral("Open Settings"),
             subtitle, QStringLiteral("Enter"), {}, {}},
        };
        const int idx = static_cast<int>(m_transientEntries.size());
        m_transientEntries.push_back(std::move(prompt));
        matches.push_back({transBase + idx, 5000});
    };

    if (bmMode) {
        if (!m_settings || !m_settings->settings().bookmarksEnabled) {
            addDisabledSourceRow(QStringLiteral("launcher:disabled-bookmarks"),
                                 QStringLiteral("BOOKMARK"), QStringLiteral("BM"),
                                 QStringLiteral("Bookmark search is off"),
                                 QStringLiteral("Enable browser bookmarks in Settings"),
                                 QStringLiteral("\U000F00C0"));
        } else {
            matches.reserve(m_bookmarkEntries.size());
            for (int i = 0; i < m_bookmarkEntries.size(); ++i) {
                const Entry &e = m_bookmarkEntries.at(i);
                const int sc = bookmarkSubQuery.isEmpty()
                    ? (1000 - std::min(i, 999))
                    : scoreEntry(e, bookmarkSubQuery);
                if (sc > 0)
                    matches.push_back({baseCount + i, sc});
            }
        }
    } else if (fMode) {
        if (!m_settings || !m_settings->settings().fileSearchEnabled) {
            addDisabledSourceRow(QStringLiteral("launcher:disabled-files"),
                                 QStringLiteral("FILE"), QStringLiteral("FILE"),
                                 QStringLiteral("File search is off"),
                                 QStringLiteral("Enable file search and indexed folders in Settings"),
                                 QStringLiteral("\U000F09EE"));
        } else {
            const QVector<FileHit> hits = FileIndex::search(m_fileIndex, fileSubQuery, 60);
            m_transientEntries.reserve(hits.size());
            matches.reserve(hits.size());
            for (int i = 0; i < hits.size(); ++i) {
                m_transientEntries.push_back(makeFileEntry(hits.at(i)));
                matches.push_back({transBase + i, 1000 + hits.at(i).score});
            }
        }
    } else if (cbMode) {
        if (!m_settings || !m_settings->settings().clipboardEnabled) {
            Entry optIn;
            optIn.id = QStringLiteral("launcher:enable-clipboard");
            optIn.kind = QStringLiteral("CLIP");
            optIn.badge = QStringLiteral("CLIP");
            optIn.title = QStringLiteral("Clipboard history is off");
            optIn.subtitle = QStringLiteral("Enable opt-in reading from Omarchy history in Settings");
            optIn.verb = QStringLiteral("Settings");
            optIn.iconGlyph = QStringLiteral("\U000F0147");
            optIn.actions = {
                {QStringLiteral("open-settings"), QStringLiteral("Open Settings"),
                 QStringLiteral("Enable opt-in clipboard history"), QStringLiteral("Enter"), {}, {}},
            };
            m_transientEntries.push_back(std::move(optIn));
            matches.push_back({transBase, 5000});
        } else {
            ensureClipboardLoaded();
            m_transientEntries.reserve(m_clipboardItems.size());
            for (int i = 0; i < m_clipboardItems.size(); ++i) {
                const ClipboardItem &it = m_clipboardItems.at(i);
                const QString hay = (it.type == QLatin1String("text")) ? it.text : it.imagePath;
                if (!clipSubQuery.isEmpty() && !hay.toLower().contains(clipSubQuery))
                    continue;
                const int idx = static_cast<int>(m_transientEntries.size());
                m_transientEntries.push_back(makeClipboardEntry(it));
                matches.push_back({transBase + idx, 10000 - i});
            }
        }
    } else if (emMode) {
        m_emojiSections.clear();
        if (!m_settings || !m_settings->settings().emojiEnabled) {
            addDisabledSourceRow(QStringLiteral("launcher:disabled-emoji"),
                                 QStringLiteral("EMOJI"), QStringLiteral("EM"),
                                 QStringLiteral("Emoji picker is off"),
                                 QStringLiteral("Enable the emoji picker in Settings"),
                                 QString());
        } else {
            const auto &catalog = EmojiCatalog::all();
            const bool boostUsage = m_usage && (!m_settings || m_settings->settings().adaptiveRankingEnabled);
            const bool browsing = emojiSubQuery.isEmpty();

            auto appendEmojiEntry = [&](const EmojiEntry &em, int score) {
                const QString id = EmojiCatalog::stableId(em.emoji);
                const QString glyph = QString::fromUtf8(em.emoji);
                const QString label = QString::fromUtf8(em.label);

                Entry ee;
                ee.id = id;
                ee.kind = QStringLiteral("EMOJI");
                ee.badge = QStringLiteral("EM");
                ee.title = label;
                ee.subtitle = QString::fromUtf8(em.category);
                ee.verb = QStringLiteral("Copy");
                ee.iconGlyph = glyph;
                ee.rawText = glyph;
                ee.actions = {
                    {QStringLiteral("copy-emoji"), QStringLiteral("Copy emoji"),
                     glyph, QStringLiteral("Enter"), {}, {}},
                    {QStringLiteral("copy-emoji-label"), QStringLiteral("Copy emoji & label"),
                     QStringLiteral("%1 %2").arg(glyph, label), QStringLiteral("Alt+L"), {}, {}},
                    {QStringLiteral("copy-label"), QStringLiteral("Copy label"),
                     label, QStringLiteral("Alt+N"), {}, {}},
                };
                const int idx = static_cast<int>(m_transientEntries.size());
                m_transientEntries.push_back(std::move(ee));
                matches.push_back({transBase + idx, score});
            };

            int runningStart = 0;
            const auto &cats = EmojiCatalog::categories();
            const int catalogCap = std::max(512, static_cast<int>(catalog.size()));
            m_transientEntries.reserve(catalog.size() + 32);
            matches.reserve(catalog.size() + 32);

            if (browsing) {
                const QVariantList freq = frequentEmojis();
                int freqCount = 0;
                for (const QVariant &v : freq) {
                    const QString favId = v.toMap().value(QStringLiteral("id")).toString();
                    for (int i = 0; i < catalog.size(); ++i) {
                        if (EmojiCatalog::stableId(catalog.at(i).emoji) == favId) {
                            appendEmojiEntry(catalog.at(i), 100000 - runningStart - freqCount);
                            ++freqCount;
                            break;
                        }
                    }
                }
                if (freqCount > 0) {
                    m_emojiSections.push_back(QVariantMap{
                        {QStringLiteral("id"), QStringLiteral("Frequent")},
                        {QStringLiteral("title"), QStringLiteral("Frequently used")},
                        {QStringLiteral("startIndex"), runningStart},
                        {QStringLiteral("count"), freqCount},
                    });
                    runningStart += freqCount;
                }
                for (const EmojiCategory &cat : cats) {
                    const QString catId = QString::fromUtf8(cat.id);
                    const QVector<int> hits = EmojiCatalog::search(QString(), catalogCap, catId);
                    if (hits.isEmpty())
                        continue;
                    for (int rank = 0; rank < hits.size(); ++rank) {
                        appendEmojiEntry(catalog.at(hits.at(rank)), 100000 - runningStart - rank);
                    }
                    m_emojiSections.push_back(QVariantMap{
                        {QStringLiteral("id"), catId},
                        {QStringLiteral("title"), QString::fromUtf8(cat.title)},
                        {QStringLiteral("startIndex"), runningStart},
                        {QStringLiteral("count"), static_cast<int>(hits.size())},
                    });
                    runningStart += static_cast<int>(hits.size());
                }
            } else {
                const QVector<int> hits = EmojiCatalog::search(emojiSubQuery, catalogCap, QString());
                // Preserve category order across sections, and match score + usage inside each.
                for (const EmojiCategory &cat : cats) {
                    const QString catId = QString::fromUtf8(cat.id);
                    struct HitScore {
                        int catalogIndex;
                        int rankScore;
                    };
                    QVector<HitScore> catHits;
                    for (int rank = 0; rank < hits.size(); ++rank) {
                        const int cidx = hits.at(rank);
                        if (QLatin1String(catalog.at(cidx).category) != catId)
                            continue;
                        const QString id = EmojiCatalog::stableId(catalog.at(cidx).emoji);
                        const int usageBoost = boostUsage ? m_usage->scoreBoost(id, emojiSubQuery) : 0;
                        catHits.push_back({cidx, 10000 - rank + usageBoost * 20});
                    }
                    if (catHits.isEmpty())
                        continue;
                    std::stable_sort(catHits.begin(), catHits.end(),
                                     [](const HitScore &a, const HitScore &b) {
                                         return a.rankScore > b.rankScore;
                                     });
                    for (int i = 0; i < catHits.size(); ++i) {
                        appendEmojiEntry(catalog.at(catHits.at(i).catalogIndex),
                                         100000 - runningStart - i);
                    }
                    m_emojiSections.push_back(QVariantMap{
                        {QStringLiteral("id"), catId},
                        {QStringLiteral("title"), QString::fromUtf8(cat.title)},
                        {QStringLiteral("startIndex"), runningStart},
                        {QStringLiteral("count"), static_cast<int>(catHits.size())},
                    });
                    runningStart += static_cast<int>(catHits.size());
                }
            }

            if (!m_emojiSections.isEmpty()) {
                bool foundCurrent = false;
                for (const QVariant &v : m_emojiSections) {
                    if (v.toMap().value(QStringLiteral("id")).toString() == m_emojiCategory) {
                        foundCurrent = true;
                        break;
                    }
                }
                if (!foundCurrent) {
                    m_emojiCategory = m_emojiSections.first().toMap().value(QStringLiteral("id")).toString();
                    emit emojiCategoryChanged();
                }
            }
        }
    } else if (gmMode) {
        if (!m_settings || !m_settings->settings().googleSearchEnabled) {
            Entry optIn;
            optIn.id = QStringLiteral("google:enable");
            optIn.kind = QStringLiteral("GOOGLE");
            optIn.badge = QStringLiteral("GG");
            optIn.title = QStringLiteral("Google search is off");
            optIn.subtitle = QStringLiteral("Press Enter to enable opt-in Google search & suggestions");
            optIn.verb = QStringLiteral("Enable");
            optIn.iconGlyph = QStringLiteral("\U000F0349"); // nf-md-magnify
            optIn.sourcePriority = 520;
            optIn.actions = {
                {QStringLiteral("enable-google-search"), QStringLiteral("Enable Google search"),
                 QStringLiteral("Opt-in to Google search & suggestions"), QStringLiteral("Enter"), {}, {}},
                {QStringLiteral("open-settings"), QStringLiteral("Open Settings"),
                 QStringLiteral("Configure Google search in Settings"), QStringLiteral("Alt+S"), {}, {}},
            };
            m_transientEntries.push_back(std::move(optIn));
            matches.push_back({transBase, 5000});
        } else if (!googleSubQuery.isEmpty()) {
            auto googleEntry = [](const QString &searchText,
                                  const QString &title,
                                  const QString &subtitle,
                                  bool direct) {
                Entry ge;
                if (direct) {
                    ge.id = QStringLiteral("google:search");
                } else {
                    const QByteArray digest = QCryptographicHash::hash(
                        searchText.toUtf8(), QCryptographicHash::Sha1).toHex().left(12);
                    ge.id = QStringLiteral("google:s:%1").arg(QString::fromLatin1(digest));
                }
                ge.kind = QStringLiteral("GOOGLE");
                ge.badge = QStringLiteral("GG");
                ge.title = title;
                ge.subtitle = subtitle;
                ge.verb = QStringLiteral("Search");
                ge.keywords = QStringLiteral("%1 google search web").arg(searchText);
                ge.url = GoogleSearchClient::searchUrl(searchText).toString(QUrl::FullyEncoded);
                ge.iconGlyph = QStringLiteral("\U000F0349"); // nf-md-magnify
                ge.sourcePriority = 260;
                ge.actions = {
                    {QStringLiteral("open-google"),
                     direct ? QStringLiteral("Search on Google")
                            : QStringLiteral("Search Google for this suggestion"),
                     direct ? QStringLiteral("Open in default browser") : searchText,
                     QStringLiteral("Enter"), {}, {}},
                    {QStringLiteral("copy-url"), QStringLiteral("Copy search URL"),
                     ge.url, QStringLiteral("Alt+C"), {}, {}},
                };
                return ge;
            };

            const int directIdx = static_cast<int>(m_transientEntries.size());
            m_transientEntries.push_back(googleEntry(
                googleSubQuery,
                QStringLiteral("Search Google for \"%1\"").arg(googleSubQuery),
                QStringLiteral("Google search"),
                true));
            matches.push_back({transBase + directIdx, 200000});

            int rank = 0;
            for (const QString &suggestion : m_googleSuggestions) {
                if (rank >= GoogleSearchClient::kMaxSuggestions)
                    break;
                const int idx = static_cast<int>(m_transientEntries.size());
                m_transientEntries.push_back(googleEntry(
                    suggestion, suggestion, QStringLiteral("Google suggestion"), false));
                matches.push_back({transBase + idx, 100000 - rank});
                ++rank;
            }
        }
    } else {
        // 0. Instant pinned Calculator row (pure C++ recursive descent, <10 us).
        if (!m_settings || m_settings->settings().calculatorEnabled) {
            const CalcResult calc = Calculator::evaluate(m_query);
            if (calc.valid) {
                Entry ce;
                ce.id = QStringLiteral("calc:result");
                ce.kind = QStringLiteral("CALC");
                ce.badge = QStringLiteral("CALC");
                ce.title = calc.formatted;
                ce.subtitle = calc.detail;
                ce.verb = calc.isError ? QString() : QStringLiteral("Copy");
                ce.iconGlyph = QStringLiteral("\U000F00EC");
                ce.rawText = calc.formatted;
                if (!calc.isError) {
                    ce.actions = {
                        {QStringLiteral("copy-result"), QStringLiteral("Copy result"),
                         calc.formatted, QStringLiteral("Enter"), {}, {}},
                        {QStringLiteral("copy-expr"), QStringLiteral("Copy expression & result"),
                         QStringLiteral("%1 = %2").arg(calc.expression, calc.formatted), QStringLiteral("Alt+E"), {}, {}},
                        {QStringLiteral("use-result"), QStringLiteral("Use result in calculator"),
                         QStringLiteral("Continue calculating"), QStringLiteral("Alt+U"), {}, {}},
                    };
                }
                const int idx = static_cast<int>(m_transientEntries.size());
                m_transientEntries.push_back(std::move(ce));
                matches.push_back({transBase + idx, 100000});
            }
        }

        const bool includeBm = (m_mode == Mode::Live) &&
                               m_settings &&
                               m_settings->settings().bookmarksEnabled &&
                               m_settings->settings().includeBookmarksInGlobalSearch &&
                               !q.isEmpty();
        const bool includeFiles = (m_mode == Mode::Live) &&
                                  m_settings &&
                                  m_settings->settings().fileSearchEnabled &&
                                  m_settings->settings().includeFilesInGlobalSearch &&
                                  q.size() >= 2 &&
                                  m_fileIndex.count() > 0;

        matches.reserve(m_entries.size() + (includeBm ? 32 : 0) + (includeFiles ? 12 : 0));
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
        if (includeFiles) {
            const QVector<FileHit> hits = FileIndex::search(m_fileIndex, q, 12);
            for (const FileHit &h : hits) {
                const int idx = static_cast<int>(m_transientEntries.size());
                m_transientEntries.push_back(makeFileEntry(h));
                matches.push_back({transBase + idx, h.score * 6});
            }
        }
    }

    std::stable_sort(matches.begin(), matches.end(), [this, bmMode, fMode, cbMode, emMode, gmMode, &bookmarkSubQuery](const Scored &a, const Scored &b) {
        if (a.score != b.score)
            return a.score > b.score;
        if ((bmMode && bookmarkSubQuery.isEmpty()) || fMode || cbMode || emMode || gmMode)
            return a.index < b.index;
        const Entry *ea = entryAt(a.index);
        const Entry *eb = entryAt(b.index);
        if (m_mode == Mode::Live && ea && eb)
            return ea->id < eb->id;
        return a.index < b.index;
    });

    // Bound rendered list size so typing and scrolling remain instant.
    const int maxRows = emMode
        ? static_cast<int>(matches.size())
        : ((bmMode || fMode || cbMode || gmMode)
               ? 200
               : ((q.isEmpty() && m_settings)
                      ? std::max(5, m_settings->settings().maxVisibleResults)
                      : (m_mode == Mode::Live ? 60 : static_cast<int>(matches.size()))));
    if (matches.size() > maxRows)
        matches.resize(maxRows);

    m_filtered.clear();
    m_resultsVariant.clear();
    m_filtered.reserve(matches.size());
    m_resultsVariant.reserve(matches.size());
    const bool groupHeaders = (q.isEmpty() || bmMode || fMode || cbMode || emMode || gmMode);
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
            : (fMode
                   ? QStringLiteral("FILES · %1").arg(matches.size())
                   : (cbMode
                          ? QStringLiteral("CLIPBOARD · %1").arg(matches.size())
                          : (emMode
                                 ? QStringLiteral("EMOJIS · %1").arg(matches.size())
                                 : (gmMode
                                        ? QStringLiteral("GOOGLE · %1").arg(matches.size())
                                        : groupDisplayLabel(e.kind)))));
        const bool showGroup = groupHeaders && (group != prevGroup);
        if (groupHeaders)
            prevGroup = group;
        const QString wsLabel = e.workspaceId > 0
            ? QStringLiteral("ws %1").arg(e.workspaceId)
            : (e.kind == QStringLiteral("BOOKMARK")
                   ? e.browserId
                   : (e.kind == QStringLiteral("CALC")
                          ? QStringLiteral("calc")
                          : (e.kind == QStringLiteral("GOOGLE") ? QStringLiteral("google") : QString())));
        const QString detail = compactDetail(e);
        const bool isFile = e.kind == QStringLiteral("FILE");
        const bool isClipEntry = e.kind == QStringLiteral("CLIP") &&
                                 e.id.startsWith(QStringLiteral("clip:"));
        QString typeLabel;
        QString detailWithoutIcons = detail;
        QString accessibleDetail = detail;
        if (isFile) {
            const FileVisual visual = fileVisualFor(e.title, e.isDirectory);
            typeLabel = visual.typeLabel;
            accessibleDetail = detail.isEmpty() ? typeLabel
                                                : typeLabel + QStringLiteral(" · ") + detail;
            detailWithoutIcons = detail.isEmpty()
                    ? visual.shortLabel
                    : visual.shortLabel + QStringLiteral(" · ") + detail;
        } else if (isClipEntry) {
            const bool isImage = !e.canonicalPath.isEmpty();
            typeLabel = isImage ? QStringLiteral("Clipboard image")
                                : QStringLiteral("Clipboard text");
            accessibleDetail = detail.isEmpty() ? typeLabel
                                                : typeLabel + QStringLiteral(" · ") + detail;
            detailWithoutIcons = isImage
                    ? QStringLiteral("image · %1").arg(detail)
                    : QStringLiteral("%1 chars · %2").arg(e.rawText.size()).arg(detail);
        } else {
            typeLabel = kindDisplayLabel(e.kind);
        }
        m_resultsVariant.push_back(QVariantMap{
            {QStringLiteral("id"), e.id},
            {QStringLiteral("kind"), e.kind},
            {QStringLiteral("badge"), e.badge},
            {QStringLiteral("kindLabel"), kindDisplayLabel(e.kind)},
            {QStringLiteral("typeLabel"), typeLabel},
            {QStringLiteral("icon"), entryIcon(e)},
            {QStringLiteral("iconName"), entryIconName(e)},
            {QStringLiteral("iconUrl"), e.iconUrl},
            {QStringLiteral("title"), e.title},
            {QStringLiteral("primaryTitle"), primaryTitle},
            {QStringLiteral("titleTag"), titleTag},
            {QStringLiteral("subtitle"), e.subtitle},
            {QStringLiteral("detail"), detail},
            {QStringLiteral("detailWithoutIcons"), detailWithoutIcons},
            {QStringLiteral("accessibleDetail"), accessibleDetail},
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

    if (emMode && !m_emojiSections.isEmpty()) {
        for (const QVariant &v : m_emojiSections) {
            const QVariantMap m = v.toMap();
            const int start = m.value(QStringLiteral("startIndex")).toInt();
            const int count = m.value(QStringLiteral("count")).toInt();
            if (m_selected >= start && m_selected < start + count) {
                const QString secId = m.value(QStringLiteral("id")).toString();
                if (m_emojiCategory != secId) {
                    m_emojiCategory = secId;
                    emit emojiCategoryChanged();
                }
                break;
            }
        }
    }

    if (m_actionsOpen && selectedEntryId() != prevId) {
        closeActions();
        setStatusBanner(QStringLiteral("Selected item is no longer available — choose again"));
    }

    emit resultsChanged();
    emit selectionChanged();
    recomputeActions();
    syncPreviewSelection();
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
    QVector<int> primaryIdx;
    QVector<int> manageIdx;
    for (int i = 0; i < e.actions.size(); ++i) {
        const ItemAction &act = e.actions.at(i);
        if (scoreText(act.title, act.detail, act.id, q) > 0) {
            const bool isManage = (i != 0)
                                  && (act.id.startsWith(QLatin1String("copy-"))
                                      || act.id == QLatin1String("reveal")
                                      || act.id == QLatin1String("open-folder")
                                      || act.id.startsWith(QLatin1String("unlink-"))
                                      || act.id.startsWith(QLatin1String("delete"))
                                      || act.id.startsWith(QLatin1String("forget")));
            if (isManage)
                manageIdx.push_back(i);
            else
                primaryIdx.push_back(i);
        }
    }

    auto appendGroup = [&](const QVector<int> &indices, const QString &section) {
        for (int k = 0; k < indices.size(); ++k) {
            const int i = indices.at(k);
            const ItemAction &act = e.actions.at(i);
            m_filteredActions.push_back(i);
            m_actionsVariant.push_back(QVariantMap{
                {QStringLiteral("id"), act.id},
                {QStringLiteral("title"), act.title},
                {QStringLiteral("detail"), act.detail},
                {QStringLiteral("shortcut"), act.shortcut},
                {QStringLiteral("icon"), actionIcon(act.id)},
                {QStringLiteral("iconName"), actionIconName(act.id)},
                {QStringLiteral("isPrimary"), i == 0},
                {QStringLiteral("section"), section},
                {QStringLiteral("showSection"), k == 0},
            });
        }
    };
    appendGroup(primaryIdx, QStringLiteral("Primary"));
    appendGroup(manageIdx, QStringLiteral("Manage"));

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
        if (m_emojiMode && !m_emojiSections.isEmpty()) {
            for (const QVariant &v : m_emojiSections) {
                const QVariantMap m = v.toMap();
                const int start = m.value(QStringLiteral("startIndex")).toInt();
                const int count = m.value(QStringLiteral("count")).toInt();
                if (m_selected >= start && m_selected < start + count) {
                    setEmojiCategory(m.value(QStringLiteral("id")).toString());
                    break;
                }
            }
        }
        emit selectionChanged();
        recomputeActions();
        syncPreviewSelection();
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
    const QString normalized = normalizeInputText(text);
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

QString Backend::normalizedClipboardText() const {
    if (auto *cb = QGuiApplication::clipboard())
        return normalizeInputText(cb->text());
    return {};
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

bool Backend::launchDesktopAppActionById(const QString &appId, const QString &actionId, QString *errorOut) {
    for (const DesktopApp &app : m_apps) {
        if (app.id == appId) {
            m_lastLaunchedAppId = app.id;
            ++m_launchedAppCount;
            if (m_launchDisabledForTest)
                return true;
            return DesktopApps::launchAppAction(app, actionId, errorOut);
        }
    }
    if (errorOut)
        *errorOut = QStringLiteral("Application entry not found");
    return false;
}

bool Backend::openFolder(const QString &path, QString *errorOut) {
    if (path.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("Path unavailable");
        return false;
    }
    if (!QFileInfo::exists(path)) {
        if (errorOut)
            *errorOut = QStringLiteral("Path no longer exists");
        return false;
    }
    if (m_launchDisabledForTest)
        return true;
    const QString xdgOpen = QStandardPaths::findExecutable(QStringLiteral("xdg-open"));
    if (xdgOpen.isEmpty()) {
        if (errorOut)
            *errorOut = QStringLiteral("xdg-open is unavailable");
        return false;
    }
    if (!QProcess::startDetached(xdgOpen, {path}, QDir::homePath())) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to open path");
        return false;
    }
    return true;
}

bool Backend::executeAction(const Entry &entry, const ItemAction &action, bool isPrimary) {
    if (action.id == QStringLiteral("open-settings")) {
        openSettings();
        m_lastOutcome = QStringLiteral("launcher:settings:open");
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    // Calculator actions work in both Sample and Live modes.
    if (action.id == QStringLiteral("copy-result")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.rawText);
        m_lastStatus = QStringLiteral("Copied result");
        m_lastOutcome = QStringLiteral("calc:copy-result");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }
    if (action.id == QStringLiteral("copy-expr")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(action.detail);
        m_lastStatus = QStringLiteral("Copied calculation");
        m_lastOutcome = QStringLiteral("calc:copy-expr");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }
    if (action.id == QStringLiteral("use-result")) {
        closeActions();
        setQuery(QStringLiteral("= %1 ").arg(entry.rawText));
        m_lastOutcome = QStringLiteral("calc:use-result");
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    // Emoji picker actions work in both Sample and Live modes.
    if (action.id == QStringLiteral("copy-emoji")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.rawText);
        recordUsageIfEligible(entry);
        m_lastOutcome = QStringLiteral("%1:copy-emoji").arg(entry.id);
        closeActions();
        emit executed(m_lastOutcome);
        return true;
    }
    if (action.id == QStringLiteral("copy-emoji-label")) {
        const QString combined = QStringLiteral("%1 %2").arg(entry.rawText, entry.title);
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(combined);
        recordUsageIfEligible(entry);
        m_lastOutcome = QStringLiteral("%1:copy-emoji-label").arg(entry.id);
        closeActions();
        emit executed(m_lastOutcome);
        return true;
    }
    if (action.id == QStringLiteral("copy-label")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.title);
        recordUsageIfEligible(entry);
        m_lastOutcome = QStringLiteral("%1:copy-label").arg(entry.id);
        closeActions();
        emit executed(m_lastOutcome);
        return true;
    }

    // Clipboard history actions (never logged, never recorded in usage store).
    if (action.id == QStringLiteral("copy-clip")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.rawText);
        m_lastOutcome = QStringLiteral("clip:copy");
        clearClipboardMemory();
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }
    if (action.id == QStringLiteral("paste-clip")) {
        if (!m_launchDisabledForTest) {
            const QString exe = OmarchyControls::resolveOmarchyExecutable(QStringLiteral("omarchy-clipboard-paste-text"));
            if (entry.historyIndex < 0 || exe.isEmpty()) {
                const QString msg = QStringLiteral("Clipboard paste helper unavailable");
                setStatusBanner(msg);
                m_lastStatus = msg;
                m_lastOutcome = QStringLiteral("error:clip:paste");
                emit statusChanged();
                emit executed(m_lastOutcome);
                return false;
            }
            QTimer::singleShot(100, this, [exe, idx = entry.historyIndex]() {
                QProcess::startDetached(exe, {QStringLiteral("--history-index"), QString::number(idx)}, QDir::homePath());
            });
        }
        m_lastStatus = QStringLiteral("Pasting clipboard entry");
        m_lastOutcome = QStringLiteral("clip:paste");
        clearClipboardMemory();
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }
    if (action.id == QStringLiteral("open-clip")) {
        if (!m_launchDisabledForTest) {
            bool opened = false;
            if (entry.historyIndex >= 0) {
                const QString exe = OmarchyControls::resolveOmarchyExecutable(QStringLiteral("omarchy-clipboard-open"));
                if (!exe.isEmpty()) {
                    opened = QProcess::startDetached(
                        exe, {QStringLiteral("--history-index"), QString::number(entry.historyIndex)}, QDir::homePath());
                }
            }
            if (!opened) {
                QString err;
                if (!entry.canonicalPath.isEmpty())
                    opened = openFolder(entry.canonicalPath, &err);
                if (!opened) {
                    const QString msg = err.isEmpty() ? QStringLiteral("Clipboard open helper unavailable") : err;
                    setStatusBanner(msg);
                    m_lastStatus = msg;
                    m_lastOutcome = QStringLiteral("error:clip:open");
                    emit statusChanged();
                    emit executed(m_lastOutcome);
                    return false;
                }
            }
        }
        m_lastStatus = QStringLiteral("Opened clipboard entry");
        m_lastOutcome = QStringLiteral("clip:open");
        clearClipboardMemory();
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }
    if (action.id == QStringLiteral("clear-clip-view")) {
        clearClipboardMemory();
        closeActions();
        setQuery({});
        m_lastStatus = QStringLiteral("Cleared in-memory clipboard view");
        m_lastOutcome = QStringLiteral("clip:clear-view");
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    // Google search actions work in both Sample and Live modes.
    if (action.id == QStringLiteral("enable-google-search")) {
        closeActions();
        setGoogleSearchEnabled(true);
        m_lastStatus = QStringLiteral("Google search enabled");
        m_lastOutcome = QStringLiteral("google:enable");
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }
    if (action.id == QStringLiteral("open-google")) {
        if (!BookmarksImporter::isSafeHttpUrl(entry.url)) {
            const QString msg = QStringLiteral("Blocked invalid Google search URL");
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_lastOpenedUrl = entry.url;
        m_lastOpenedBrowserId.clear();
        if (!m_openUrlDisabledForTest) {
            QString err;
            if (!BookmarksImporter::openUrl(entry.url, {}, {}, &err)) {
                const QString msg = err.isEmpty() ? QStringLiteral("Failed to open Google search") : err;
                setStatusBanner(msg);
                m_lastStatus = msg;
                m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
                emit statusChanged();
                emit executed(m_lastOutcome);
                return false;
            }
        }
        m_hyprland->clearPreviousWindow();
        m_lastStatus = QStringLiteral("Opened Google search");
        m_lastOutcome = QStringLiteral("%1:open-google").arg(entry.id);
        setStatusBanner({});
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }
    if (entry.kind == QLatin1String("GOOGLE") && action.id == QStringLiteral("copy-url")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.url);
        m_lastStatus = QStringLiteral("Copied search URL");
        m_lastOutcome = QStringLiteral("%1:copy-url").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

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
        recordUsageIfEligible(entry);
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
        recordUsageIfEligible(entry);
        m_lastStatus = QStringLiteral("Launched · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner({});
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id.startsWith(QLatin1String("desktop-action:"))) {
        const QString desktopActionId = action.id.mid(15);
        QString err;
        if (!launchDesktopAppActionById(entry.appId, desktopActionId, &err)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Failed to run application action") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_hyprland->clearPreviousWindow();
        recordUsageIfEligible(entry);
        m_lastStatus = QStringLiteral("Launched · %1").arg(action.title);
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        setStatusBanner({});
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("copy-path")
        || action.id == QStringLiteral("copy-desktop-path")
        || action.id == QStringLiteral("copy-exec")) {
        const QString text = !action.targetPath.isEmpty() ? action.targetPath : entry.canonicalPath;
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(text);
        m_lastStatus = action.id == QStringLiteral("copy-exec")
            ? QStringLiteral("Copied command")
            : QStringLiteral("Copied path");
        m_lastOutcome = QStringLiteral("%1:%2").arg(entry.id, action.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("open-folder")) {
        const QString path = !action.targetPath.isEmpty() ? action.targetPath : entry.canonicalPath;
        QString err;
        if (!openFolder(path, &err)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Failed to open folder") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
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

    if (action.id == QStringLiteral("copy-filename")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(entry.title);
        m_lastStatus = QStringLiteral("Copied file name");
        m_lastOutcome = QStringLiteral("%1:copy-filename").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("open-file")) {
        const QString path = !action.targetPath.isEmpty() ? action.targetPath : entry.canonicalPath;
        if (path.isEmpty() || !QFileInfo::exists(path)) {
            const QString msg = QStringLiteral("File no longer exists");
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("stale:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        QString err;
        if (!openFolder(path, &err)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Failed to open file") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_hyprland->clearPreviousWindow();
        recordUsageIfEligible(entry);
        m_lastStatus = QStringLiteral("Opened · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:open-file").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("reveal")) {
        const QString dir = !action.targetPath.isEmpty() ? action.targetPath : QFileInfo(entry.canonicalPath).absolutePath();
        QString err;
        if (!openFolder(dir, &err)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Failed to reveal folder") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(entry.id);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        m_hyprland->clearPreviousWindow();
        recordUsageIfEligible(entry);
        m_lastStatus = QStringLiteral("Revealed · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:reveal").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("cancel-action")) {
        closeActions();
        setStatusBanner({});
        return false;
    }

    if (action.id == QStringLiteral("run-omarchy")) {
        const QString cmdId = !action.targetAddress.isEmpty() ? action.targetAddress : entry.id;
        const OmarchyCommandSpec *spec = m_controls->findCommand(cmdId);
        // Require explicit confirmation via the action drawer for destructive power actions.
        if (isPrimary && spec && spec->requiresConfirmation) {
            openActions();
            return false;
        }
        QString err;
        bool shouldDismiss = false;
        if (!m_controls->runAllowlistedCommand(cmdId, &err, &shouldDismiss)) {
            const QString msg = err.isEmpty() ? QStringLiteral("Command failed") : err;
            setStatusBanner(msg);
            m_lastStatus = msg;
            m_lastOutcome = QStringLiteral("error:%1").arg(cmdId);
            emit statusChanged();
            emit executed(m_lastOutcome);
            return false;
        }
        Q_UNUSED(shouldDismiss);
        m_hyprland->clearPreviousWindow();
        recordUsageIfEligible(entry);
        m_lastStatus = QStringLiteral("Ran · %1").arg(entry.title);
        m_lastOutcome = QStringLiteral("%1:run").arg(cmdId);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return true;
    }

    if (action.id == QStringLiteral("rescan-files")) {
        rescanFiles();
        m_lastStatus = QStringLiteral("Rescanning files…");
        m_lastOutcome = QStringLiteral("launcher:files:rescan");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("reset-ranking")) {
        resetUsageHistory();
        m_lastOutcome = QStringLiteral("launcher:ranking:reset");
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
    }

    if (action.id == QStringLiteral("toggle-night-light")) {
        m_controls->toggleNightLight();
        m_nightLightOn = m_controls->nightLight().enabled;
        recordUsageIfEligible(entry);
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
        recordUsageIfEligible(entry);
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
        return false;
    }

    if (action.id == QStringLiteral("copy-title-url")) {
        if (auto *cb = QGuiApplication::clipboard())
            cb->setText(QStringLiteral("%1 - %2").arg(entry.title, entry.url));
        m_lastStatus = QStringLiteral("Copied title & URL");
        m_lastOutcome = QStringLiteral("%1:copy-title-url").arg(entry.id);
        closeActions();
        emit statusChanged();
        emit executed(m_lastOutcome);
        return false;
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

void Backend::requestFileDrag(int index, const QString &id, quint64 generation) {
    const auto currentPath = [index, id, generation](const Backend &backend) -> QString {
        if (!backend.m_panelVisible || backend.m_actionsOpen || backend.m_settingsOpen ||
            backend.m_onboardingOpen || !backend.fileSearchEnabled() || generation != backend.m_queryGen ||
            index < 0 || index >= backend.m_filtered.size())
            return {};
        const Entry *entry = backend.entryAt(backend.m_filtered.at(index));
        if (!entry || entry->kind != QLatin1String("FILE") || entry->id != id ||
            !id.startsWith(QLatin1String("file:")) || !QDir::isAbsolutePath(entry->canonicalPath))
            return {};
        return entry->canonicalPath;
    };
    const QString path = currentPath(*this);
    if (path.isEmpty())
        return;

    // A stale index or a slow mount must never block pointer delivery.
    const quint64 token = ++m_fileDragToken;
    QPointer<Backend> self(this);
    QThreadPool::globalInstance()->start([self, path, token, currentPath]() {
        const bool exists = QFileInfo::exists(path);
        QMetaObject::invokeMethod(qApp, [self, path, token, currentPath, exists]() {
            if (!self || token != self->m_fileDragToken || currentPath(*self) != path)
                return;
            if (!exists) {
                self->setStatusBanner(QStringLiteral("File unavailable. Refresh the index and try again."));
                return;
            }
            emit self->fileDragRequested(QUrl::fromLocalFile(path));
        }, Qt::QueuedConnection);
    });
}

void Backend::activateIndex(int idx) {
    if (m_actionsOpen)
        setActionSelectedIndex(idx);
    else
        setSelectedIndex(idx);
    activate();
}

bool Backend::triggerActionShortcut(const QString &key) {
    if (!m_actionsOpen || m_settingsOpen || m_filtered.isEmpty() ||
        m_selected < 0 || m_selected >= m_filtered.size())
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
    clearSensitiveCaches();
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
    if (m_preview)
        m_preview->clearAll();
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
    m_lastStatus.clear();
    clearClipboardMemory();
    if (shouldClear) {
        if (m_googleClient)
            m_googleClient->cancel();
        m_googleSuggestions.clear();
        m_googleSuggestionsQuery.clear();
    } else if (m_googleSuggestions.isEmpty()) {
        // Allow retry on reopen when the previous lookup failed or returned nothing.
        m_googleSuggestionsQuery.clear();
    }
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

#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

struct ItemAction {
    QString id;
    QString title;
    QString detail;
    QString shortcut;
    QString targetAddress;
    QString targetPath;
};

struct Entry {
    QString id;
    QString kind;          // WORKTREE, WINDOW, TERMINAL, APP, BOOKMARK, OMARCHY, FILE, CALC, CLIP, LAUNCHER
    QString badge;         // WT, WIN, TERM, APP, BM, SYS, FILE, CALC, CLIP, CFG
    QString title;
    QString subtitle;
    QString verb;          // Focus, Launch, Open, Toggle, Switch
    QString keywords;
    QString appId;         // desktop entry id if applicable
    QString windowAddress; // normalized live Hyprland address ("0x...") if window-backed
    QString canonicalPath; // canonical worktree directory if worktree-backed
    int workspaceId = 0;
    bool stale = false;
    bool ambiguous = false;
    int sourcePriority = 0; // higher prefers live windows/worktrees over generic launches
    QVector<ItemAction> actions;
    QString iconUrl = {};  // resolved file:// app icon URL when available
    QString url = {};      // validated http/https URL when bookmark-backed
    QString browserId = {}; // primary source browser id when bookmark-backed
    QString iconGlyph = {}; // optional explicit Nerd Font glyph override
    QString rawText = {};   // transient in-memory text (calc result or clipboard entry; never persisted/logged)
    int historyIndex = -1;  // clipboard-history.json index when clipboard-backed
    bool isDirectory = false; // FILE entries backed by a directory
    QString iconName = {};  // optional dimensional result icon override (system actions)
};

struct DesktopAppAction {
    QString id;
    QString name;
    QString execRaw;
    QString program;
    QStringList args;
};

struct DesktopApp {
    QString id;          // desktop ID without ".desktop" (e.g. "chromium" or "sub.app")
    QString desktopFile; // absolute path to .desktop file
    QString name;
    QString genericName;
    QString comment;
    QStringList keywords;
    QString execRaw;
    QString program;
    QStringList args;
    QString icon;
    QString wmClass;
    QString workingPath;
    bool terminal = false;
    QString iconUrl = {}; // resolved file:// URL for icon theme lookup
    QVector<DesktopAppAction> actions;
};

struct HyprlandWindow {
    QString address; // normalized lowercase "0x..."
    QString windowClass;
    QString initialClass;
    QString title;
    QString initialTitle;
    int workspaceId = 0;
    QString workspaceName;
    int monitorId = -1;
    qint64 pid = 0;
    int focusHistoryId = 0;
    bool mapped = true;
    bool hidden = false;
    bool fullscreen = false;
    bool floating = false;
};

struct WorktreeEntry {
    QString canonicalPath; // primary key (persisted)
    QString name;          // display label, e.g. "Atlas" (persisted)
    QString repoName;      // optional repo label (persisted)
    QString branch;        // live branch read from .git/HEAD (not persisted)
    // Session-only live window links (never persisted across logins):
    QString editorAddress;
    QString terminalAddress;
};

struct NightLightState {
    bool available = false;
    bool enabled = false;
    int temperature = 0; // 0 when unknown/null
    QString error;
};

struct BookmarkEntry {
    QString id;             // stable id: "bookmark:<hash>"
    QString canonicalUrl;   // normalized URL used for cross-browser deduplication
    QString browserId;      // primary source browser id
    QString browserName;    // primary source browser short name
    QStringList browserIds;   // all source browser ids containing this bookmark
    QStringList browserNames; // all source browser short names
    QString title;
    QString url;
    QString displayUrl;     // host + path without scheme for clean row rendering
    QString folder;         // e.g. "Bookmarks bar / Dev"
    QString iconUrl;        // resolved file:// icon URL of primary source browser
    int visitCount = 0;     // Gecko visit_count when available
    qint64 lastActiveUs = 0; // Unix epoch microseconds (max of last_visit_date / date_added)
};

struct BrowserBookmarkSource {
    QString id;           // e.g. "brave", "brave-origin", "zen", "chromium:thorium"
    QString family;       // "chromium" or "gecko"
    QString displayName;  // "Brave Browser", "Brave Origin", "Zen Browser", ...
    QString shortName;    // "Brave", "Brave Origin", "Zen", ...
    QString iconUrl;      // resolved file:// browser icon URL from XDG DesktopApps
    QString desktopId;    // matched DesktopApp id if available
    QString executable;   // matched allowlisted/verified browser binary if available
    bool installed = false; // executable or profile dir present on the OS
    bool detected = false;  // at least one bookmarks file found
    bool enabled = true;    // opt-out: enabled unless listed in disabledBrowsers
    int profileCount = 0;
    int bookmarkCount = 0;
    QString lastError;
    QStringList filePaths;
};

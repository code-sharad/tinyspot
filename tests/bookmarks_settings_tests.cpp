#include "backend.h"
#include "bookmarks.h"
#include "icon_provider.h"
#include "hyprland.h"
#include "omarchy_controls.h"
#include "settings_store.h"
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <sqlite3.h>

namespace {

int g_qmlWarnings = 0;
QtMessageHandler g_prevHandler = nullptr;

void warningCounter(QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
        if (msg.contains(QLatin1String("QML"), Qt::CaseInsensitive) ||
            msg.contains(QLatin1String("qrc:/Main.qml"), Qt::CaseInsensitive) ||
            msg.contains(QLatin1String("qrc:/SettingsView.qml"), Qt::CaseInsensitive)) {
            ++g_qmlWarnings;
        }
    }
    if (g_prevHandler)
        g_prevHandler(type, ctx, msg);
}

void writeFile(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
    f.write(data);
    f.close();
}

void createSyntheticGeckoPlacesDb(const QString &dbPath) {
    QDir().mkpath(QFileInfo(dbPath).absolutePath());
    sqlite3 *db = nullptr;
    const QByteArray p = dbPath.toUtf8();
    QCOMPARE(sqlite3_open(p.constData(), &db), SQLITE_OK);

    const char *schemaSql =
        "CREATE TABLE moz_places (id INTEGER PRIMARY KEY, url TEXT, visit_count INTEGER, last_visit_date INTEGER);"
        "CREATE TABLE moz_bookmarks (id INTEGER PRIMARY KEY, type INTEGER, fk INTEGER, parent INTEGER, title TEXT, dateAdded INTEGER);"
        "INSERT INTO moz_bookmarks VALUES (1, 2, NULL, 0, '', 0);"
        "INSERT INTO moz_bookmarks VALUES (2, 2, NULL, 1, 'menu', 0);"
        "INSERT INTO moz_bookmarks VALUES (3, 2, NULL, 1, 'toolbar', 0);"
        "INSERT INTO moz_bookmarks VALUES (4, 2, NULL, 3, 'Dev', 0);"
        "INSERT INTO moz_places VALUES (10, 'https://doc.qt.io/qt-6/', 42, 1700000000000000);"
        "INSERT INTO moz_places VALUES (11, 'https://wiki.archlinux.org/', 5, 1690000000000000);"
        "INSERT INTO moz_places VALUES (12, 'javascript:alert(1)', 99, 1700000000000000);"
        "INSERT INTO moz_places VALUES (13, 'place:sort=8', 1, 1700000000000000);"
        "INSERT INTO moz_bookmarks VALUES (20, 1, 10, 4, 'Qt 6 Docs', 1700000000000000);"
        "INSERT INTO moz_bookmarks VALUES (21, 1, 11, 2, 'Arch Wiki', 1690000000000000);"
        "INSERT INTO moz_bookmarks VALUES (22, 1, 12, 3, 'Bad JS', 1700000000000000);"
        "INSERT INTO moz_bookmarks VALUES (23, 1, 13, 3, 'Bad Place', 1700000000000000);";

    char *errMsg = nullptr;
    const int rc = sqlite3_exec(db, schemaSql, nullptr, nullptr, &errMsg);
    if (errMsg) {
        qWarning("sqlite exec error: %s", errMsg);
        sqlite3_free(errMsg);
    }
    QCOMPARE(rc, SQLITE_OK);
    sqlite3_close(db);
}

QByteArray syntheticChromiumBookmarks(const QByteArray &titleA,
                                      const QByteArray &urlA,
                                      const QByteArray &titleB,
                                      const QByteArray &urlB) {
    QByteArray out =
        "{\n"
        "  \"version\": 1,\n"
        "  \"roots\": {\n"
        "    \"bookmark_bar\": {\n"
        "      \"type\": \"folder\",\n"
        "      \"name\": \"Bookmarks bar\",\n"
        "      \"children\": [\n"
        "        { \"type\": \"url\", \"name\": \"__TITLE_A__\", \"url\": \"__URL_A__\", \"date_added\": \"13340000000000000\" },\n"
        "        { \"type\": \"folder\", \"name\": \"Work\", \"children\": [\n"
        "          { \"type\": \"url\", \"name\": \"__TITLE_B__\", \"url\": \"__URL_B__\", \"date_added\": \"13350000000000000\" },\n"
        "          { \"type\": \"url\", \"name\": \"Unsafe JS\", \"url\": \"javascript:void(0)\" },\n"
        "          { \"type\": \"url\", \"name\": \"Chrome Settings\", \"url\": \"chrome://settings\" }\n"
        "        ]}\n"
        "      ]\n"
        "    },\n"
        "    \"other\": { \"type\": \"folder\", \"name\": \"Other\", \"children\": [] },\n"
        "    \"synced\": { \"type\": \"folder\", \"name\": \"Mobile\", \"children\": [] }\n"
        "  }\n"
        "}\n";
    out.replace("__TITLE_A__", titleA);
    out.replace("__URL_A__", urlA);
    out.replace("__TITLE_B__", titleB);
    out.replace("__URL_B__", urlB);
    return out;
}

} // namespace

class BookmarksSettingsTests : public QObject {
    Q_OBJECT

private slots:
    void settingsStoreOptOutMigrationAndSecurity() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgPath = dir.filePath(QStringLiteral("settings.json"));

        QCOMPARE(LauncherSettings::normalizeBookmarkPrefix(QStringLiteral("  K  ")), QStringLiteral("k"));
        QCOMPARE(LauncherSettings::normalizeBookmarkPrefix(QStringLiteral("   ")), QStringLiteral("br"));
        QCOMPARE(LauncherSettings::normalizeBookmarkPrefix(QStringLiteral("abcdefgh")), QStringLiteral("abcdef"));

        SettingsStore store(cfgPath);
        QString err;
        QVERIFY(store.load(&err));
        QVERIFY(store.settings().bookmarksEnabled);
        QCOMPARE(store.settings().bookmarkPrefix, QStringLiteral("br"));
        QVERIFY(store.settings().disabledBrowsers.isEmpty());

        LauncherSettings s = store.settings();
        s.bookmarkPrefix = QStringLiteral("k");
        s.disabledBrowsers = {QStringLiteral("firefox"), QStringLiteral("chromium")};
        s.customBookmarkPaths = {dir.path()};
        s.themeId = QStringLiteral("dark");
        s.appearanceMode = QStringLiteral("light");
        s.surfaceMode = QStringLiteral("solid");
        s.cornerRadiusOverride = 8;
        s.compactRows = true;
        s.showFooterStrip = false;
        s.maxVisibleResults = 25;
        s.closeOnBlur = true;
        store.setSettings(s);
        QVERIFY(store.save(&err));

        const auto perms = QFileInfo(cfgPath).permissions();
        QVERIFY((perms & QFileDevice::ReadGroup) == 0);
        QVERIFY((perms & QFileDevice::ReadOther) == 0);

        SettingsStore reloaded(cfgPath);
        QVERIFY(reloaded.load(&err));
        QCOMPARE(reloaded.settings().bookmarkPrefix, QStringLiteral("k"));
        QCOMPARE(reloaded.settings().disabledBrowsers, QStringList({QStringLiteral("firefox"), QStringLiteral("chromium")}));
        QCOMPARE(reloaded.settings().customBookmarkPaths, QStringList({dir.path()}));
        QCOMPARE(reloaded.settings().themeId, QStringLiteral("dark"));
        QCOMPARE(reloaded.settings().appearanceMode, QStringLiteral("light"));
        QCOMPARE(reloaded.settings().surfaceMode, QStringLiteral("solid"));
        QCOMPARE(reloaded.settings().cornerRadiusOverride, 8);
        QVERIFY(reloaded.settings().compactRows);
        QVERIFY(!reloaded.settings().showFooterStrip);
        QCOMPARE(reloaded.settings().maxVisibleResults, 25);
        QVERIFY(reloaded.settings().closeOnBlur);
        QVERIFY(LauncherSettings::defaults().showFooterStrip);

        // Migrate legacy v1 enabledBrowsers -> opt-out disabledBrowsers (so future browsers stay enabled!).
        writeFile(cfgPath,
                  "{\n"
                  "  \"version\": 1,\n"
                  "  \"enabledBrowsers\": [\"brave\", \"zen\"],\n"
                  "  \"themeId\": \"omarchy:../escape\",\n"
                  "  \"maxVisibleResults\": 9999\n"
                  "}\n");
        SettingsStore migrated(cfgPath);
        QVERIFY(migrated.load(&err));
        QCOMPARE(migrated.settings().themeId, QStringLiteral("tinyspot"));
        QCOMPARE(migrated.settings().appearanceMode, QStringLiteral("dark"));
        QCOMPARE(migrated.settings().surfaceMode, QStringLiteral("frosted"));
        QCOMPARE(migrated.settings().maxVisibleResults, 50);
        QVERIFY(!migrated.settings().disabledBrowsers.contains(QStringLiteral("brave")));
        QVERIFY(!migrated.settings().disabledBrowsers.contains(QStringLiteral("zen")));
        QVERIFY(migrated.settings().disabledBrowsers.contains(QStringLiteral("chrome")));
        // A brand-new browser ID not in legacy list must NOT be blocked!
        QVERIFY(!migrated.settings().disabledBrowsers.contains(QStringLiteral("chromium:thorium")));

        migrated.reset();
        QCOMPARE(migrated.settings().bookmarkPrefix, QStringLiteral("br"));
        QCOMPARE(migrated.settings().themeId, QStringLiteral("tinyspot"));
        QCOMPARE(migrated.settings().appearanceMode, QStringLiteral("dark"));
        QCOMPARE(migrated.settings().surfaceMode, QStringLiteral("frosted"));
        QVERIFY(migrated.settings().disabledBrowsers.isEmpty());

        // Invalid appearance/surface values normalize back to their defaults.
        writeFile(cfgPath,
                  "{\n"
                  "  \"version\": 2,\n"
                  "  \"appearanceMode\": \"neon\",\n"
                  "  \"surfaceMode\": \"acrylic\"\n"
                  "}\n");
        SettingsStore invalidModes(cfgPath);
        QVERIFY(invalidModes.load(&err));
        QCOMPARE(invalidModes.settings().appearanceMode, QStringLiteral("dark"));
        QCOMPARE(invalidModes.settings().surfaceMode, QStringLiteral("frosted"));

        // Built-in T3 Code Dark and TinySpot ids survive settings validation and atomic save/load.
        for (const QString &tid : {QStringLiteral("system"), QStringLiteral("dark"), QStringLiteral("light"),
                                   QStringLiteral("t3-dark"), QStringLiteral("tinyspot")}) {
            LauncherSettings themeSettings = LauncherSettings::defaults();
            themeSettings.themeId = tid;
            SettingsStore themeStore(dir.filePath(QStringLiteral("theme-settings.json")));
            themeStore.setSettings(themeSettings);
            QVERIFY(themeStore.save(&err));
            SettingsStore themeReloaded(dir.filePath(QStringLiteral("theme-settings.json")));
            QVERIFY(themeReloaded.load(&err));
            QCOMPARE(themeReloaded.settings().themeId, tid);
        }

        // Legacy ReUI ids fold into the TinySpot Dark/Light palettes.
        for (const auto &legacy : {qMakePair(QStringLiteral("reui"), QStringLiteral("light")),
                                   qMakePair(QStringLiteral("reui-dark"), QStringLiteral("dark"))}) {
            LauncherSettings legacySettings = LauncherSettings::defaults();
            legacySettings.themeId = legacy.first;
            SettingsStore legacyStore(dir.filePath(QStringLiteral("legacy-theme.json")));
            legacyStore.setSettings(legacySettings);
            QCOMPARE(legacyStore.settings().themeId, QStringLiteral("tinyspot"));
            QCOMPARE(legacyStore.settings().appearanceMode, legacy.second);
            QVERIFY(legacyStore.save(&err));
            SettingsStore legacyReloaded(dir.filePath(QStringLiteral("legacy-theme.json")));
            QVERIFY(legacyReloaded.load(&err));
            QCOMPARE(legacyReloaded.settings().themeId, QStringLiteral("tinyspot"));
            QCOMPARE(legacyReloaded.settings().appearanceMode, legacy.second);
        }
        SettingsStore legacyFile(dir.filePath(QStringLiteral("legacy-file.json")));
        writeFile(dir.filePath(QStringLiteral("legacy-file.json")),
                  "{\n  \"version\": 2,\n  \"themeId\": \"reui-dark\"\n}\n");
        QVERIFY(legacyFile.load(&err));
        QCOMPARE(legacyFile.settings().themeId, QStringLiteral("tinyspot"));
        QCOMPARE(legacyFile.settings().appearanceMode, QStringLiteral("dark"));
    }

    void appearanceSettingsResetIndependently() {
        Backend backend(QStringLiteral("software"));
        QCOMPARE(LauncherSettings::defaults().themeId, QStringLiteral("tinyspot"));
        QCOMPARE(LauncherSettings::defaults().appearanceMode, QStringLiteral("dark"));
        QCOMPARE(LauncherSettings::defaults().surfaceMode, QStringLiteral("frosted"));
        QCOMPARE(backend.themeId(), QStringLiteral("tinyspot"));
        QCOMPARE(backend.appearanceMode(), QStringLiteral("dark"));
        QCOMPARE(backend.surfaceMode(), QStringLiteral("frosted"));

        // Invalid values normalize instead of corrupting saved state.
        backend.setAppearanceMode(QStringLiteral("neon"));
        QCOMPARE(backend.appearanceMode(), QStringLiteral("dark"));
        backend.setSurfaceMode(QStringLiteral("acrylic"));
        QCOMPARE(backend.surfaceMode(), QStringLiteral("frosted"));

        backend.setThemeId(QStringLiteral("omarchy:catppuccin"));
        backend.setAppearanceMode(QStringLiteral("light"));
        backend.setSurfaceMode(QStringLiteral("solid"));
        backend.setCornerRadiusOverride(8);
        backend.setCompactRows(true);
        backend.setShowIcons(false);
        backend.setShowSectionHeaders(false);
        backend.setShowFooterStrip(false);
        backend.setShowApps(false);
        backend.setGoogleSearchEnabled(true);

        QSignalSpy themeSpy(&backend, &Backend::themeSettingChanged);
        QSignalSpy appearanceSpy(&backend, &Backend::appearanceSettingChanged);
        QSignalSpy surfaceSpy(&backend, &Backend::surfaceSettingChanged);
        QSignalSpy cornerSpy(&backend, &Backend::cornerRadiusSettingChanged);
        backend.resetAppearance();

        QCOMPARE(backend.themeId(), QStringLiteral("tinyspot"));
        QCOMPARE(backend.appearanceMode(), QStringLiteral("dark"));
        QCOMPARE(backend.surfaceMode(), QStringLiteral("frosted"));
        QCOMPARE(backend.cornerRadiusOverride(), -1);
        QVERIFY(!backend.compactRows());
        QVERIFY(backend.showIcons());
        QVERIFY(backend.showSectionHeaders());
        QVERIFY(backend.showFooterStrip());
        QCOMPARE(themeSpy.count(), 1);
        QCOMPARE(appearanceSpy.count(), 1);
        QCOMPARE(surfaceSpy.count(), 1);
        QCOMPARE(cornerSpy.count(), 1);
        // Non-appearance settings are untouched by Reset appearance.
        QVERIFY(!backend.showApps());
        QVERIFY(backend.googleSearchEnabled());
    }

    void chromiumAndGeckoParsingDedupAndFrecency() {
        QVERIFY(BookmarksImporter::isSafeHttpUrl(QStringLiteral("https://github.com/omacom/omarchy")));
        QVERIFY(BookmarksImporter::isSafeHttpUrl(QStringLiteral("http://localhost:3000/docs")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("javascript:alert(1)")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("data:text/html,<script>")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("file:///etc/passwd")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("chrome://settings")));

        QCOMPARE(BookmarksImporter::normalizeCanonicalUrl(QStringLiteral("https://www.GitHub.com/omacom/omarchy/")),
                 QStringLiteral("https://github.com/omacom/omarchy"));

        QVector<BookmarkEntry> chromium;
        QString err;
        QVERIFY(BookmarksImporter::parseChromiumBookmarksJson(
            syntheticChromiumBookmarks("GitHub", "https://github.com/", "Linear Docs", "https://linear.app/docs"),
            QStringLiteral("brave"), QStringLiteral("Brave"), &chromium, &err));
        QCOMPARE(chromium.size(), 2);
        QVERIFY(chromium.at(1).lastActiveUs > chromium.at(0).lastActiveUs);

        // Invalid JSON fails cleanly.
        QVector<BookmarkEntry> bad;
        QVERIFY(!BookmarksImporter::parseChromiumBookmarksJson(QByteArrayLiteral("{broken"), QStringLiteral("chrome"), QStringLiteral("Chrome"), &bad, &err));
        QVERIFY(!err.isEmpty());

        // Synthetic Firefox/Zen places.sqlite parsing via dynamic libsqlite3.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dbPath = dir.filePath(QStringLiteral("places.sqlite"));
        createSyntheticGeckoPlacesDb(dbPath);

        QVector<BookmarkEntry> gecko;
        err.clear();
        QVERIFY(BookmarksImporter::readGeckoPlacesSqlite(dbPath, QStringLiteral("zen"), QStringLiteral("Zen"), &gecko, &err));
        QCOMPARE(gecko.size(), 2);
        QCOMPARE(gecko.at(0).title, QStringLiteral("Qt 6 Docs"));
        QCOMPARE(gecko.at(0).visitCount, 42);
        QCOMPARE(gecko.at(0).folder, QStringLiteral("Toolbar / Dev"));

        // Cross-browser deduplication merges identical URLs and ranks by frecency.
        BookmarkEntry dup;
        dup.browserId = QStringLiteral("brave");
        dup.browserName = QStringLiteral("Brave");
        dup.title = QStringLiteral("Qt 6 Docs");
        dup.url = QStringLiteral("https://www.doc.qt.io/qt-6");
        dup.displayUrl = BookmarksImporter::formatDisplayUrl(dup.url);
        dup.visitCount = 1;
        QVector<BookmarkEntry> all = chromium;
        all.append(gecko);
        all.push_back(dup);

        const QVector<BookmarkEntry> merged = BookmarksImporter::mergeAndSort(all);
        QCOMPARE(merged.size(), 4);
        // Most visited (Qt 6 Docs, visitCount=42) comes first and carries both browsers!
        QCOMPARE(merged.at(0).title, QStringLiteral("Qt 6 Docs"));
        QCOMPARE(merged.at(0).visitCount, 42);
        QVERIFY(merged.at(0).browserIds.contains(QStringLiteral("zen")));
        QVERIFY(merged.at(0).browserIds.contains(QStringLiteral("brave")));
    }

    void multiBrowserAsyncScanToggleAndCustomPath() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString braveRoot = dir.filePath(QStringLiteral("brave"));
        const QString chromeRoot = dir.filePath(QStringLiteral("chrome"));
        const QString firefoxRoot = dir.filePath(QStringLiteral("firefox"));
        const QString zenRoot = dir.filePath(QStringLiteral("zen"));
        const QString customRoot = dir.filePath(QStringLiteral("thorium"));

        writeFile(braveRoot + QStringLiteral("/Default/Bookmarks"),
                  syntheticChromiumBookmarks("Brave Docs", "https://brave.com/docs", "Rust Book", "https://doc.rust-lang.org/"));
        writeFile(chromeRoot + QStringLiteral("/Profile 1/Bookmarks"),
                  syntheticChromiumBookmarks("Chrome Web Store", "https://chromewebstore.google.com/", "MDN", "https://developer.mozilla.org/"));
        writeFile(firefoxRoot + QStringLiteral("/profiles.ini"),
                  "[Profile0]\nName=default\nIsRelative=1\nPath=fx.default\n");
        createSyntheticGeckoPlacesDb(firefoxRoot + QStringLiteral("/fx.default/places.sqlite"));
        createSyntheticGeckoPlacesDb(zenRoot + QStringLiteral("/zen.default/places.sqlite"));
        writeFile(customRoot + QStringLiteral("/Default/Bookmarks"),
                  syntheticChromiumBookmarks("Custom Site", "https://custom.example.com/", "Custom Two", "https://two.example.com/"));

        QHash<QString, QStringList> roots;
        roots.insert(QStringLiteral("brave"), {braveRoot});
        roots.insert(QStringLiteral("chrome"), {chromeRoot});
        roots.insert(QStringLiteral("firefox"), {firefoxRoot});
        roots.insert(QStringLiteral("zen"), {zenRoot});

        Backend b(QStringLiteral("software"), Backend::Mode::Live);
        b.setSyncBookmarksForTest(true);
        b.setSettingsConfigPathForTest(dir.filePath(QStringLiteral("settings.json")));
        b.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        b.setOpenUrlDisabledForTest(true);
        b.setLaunchDisabledForTest(true);
        b.hyprland()->setTestMode(true);
        b.omarchyControls()->setStateForTest({true, false, 6500, {}});
        b.setDesktopApps({});
        b.setBookmarkSearchRootsForTest(roots);

        // 4 detected browsers; Firefox & Zen share the same 2 URLs -> deduplicated total = 6!
        QCOMPARE(b.bookmarkSources().size(), 4);
        QCOMPARE(b.bookmarkCount(), 6);
        QVERIFY(!b.bookmarkMode());

        // Bare "br" stays a normal search; "br " enters bookmark mode and ranks visited Qt 6 Docs first.
        b.setQuery(QStringLiteral("br"));
        QVERIFY(!b.bookmarkMode());
        b.setQuery(QStringLiteral("br "));
        QVERIFY(b.bookmarkMode());
        QCOMPARE(b.resultCount(), 6);
        QCOMPARE(b.selectedEntryTitle(), QStringLiteral("Qt 6 Docs"));

        // Alt+O opens in first source browser of merged Qt 6 Docs entry.
        b.openActions();
        QVERIFY(b.triggerActionShortcut(QStringLiteral("O")));
        QVERIFY(!b.lastOpenedBrowserId().isEmpty());

        // Typing "br rust" narrows to Rust Book from Brave.
        b.setQuery(QStringLiteral("br rust"));
        QCOMPARE(b.resultCount(), 1);
        QCOMPARE(b.selectedEntryTitle(), QStringLiteral("Rust Book"));
        b.activate();
        QCOMPARE(b.lastOpenedUrl(), QStringLiteral("https://doc.rust-lang.org/"));
        QCOMPARE(b.lastOpenedBrowserId(), QString());

        // Disable Firefox instantly in memory -> Qt 6 Docs remains via Zen (still 6 unique URLs!).
        b.setBrowserEnabled(QStringLiteral("firefox"), false);
        QCOMPARE(b.bookmarkCount(), 6);
        // Disable Zen too -> both Qt 6 Docs & Arch Wiki drop immediately (4 remain).
        b.setBrowserEnabled(QStringLiteral("zen"), false);
        QCOMPARE(b.bookmarkCount(), 4);

        // Re-enable Zen -> cached in memory, returns immediately to 6.
        b.setBrowserEnabled(QStringLiteral("zen"), true);
        QCOMPARE(b.bookmarkCount(), 6);

        // Custom bookmark path adds a new auto-detected browser entry.
        QVERIFY(b.addCustomBookmarkPath(customRoot));
        QCOMPARE(b.bookmarkCount(), 8);
        b.removeCustomBookmarkPath(customRoot);
        QCOMPARE(b.bookmarkCount(), 6);

        // Async background scan path works cleanly too.
        b.setSyncBookmarksForTest(false);
        b.rescanBookmarks();
        QTRY_VERIFY(!b.bookmarksScanning());
        QCOMPARE(b.bookmarkCount(), 6);
    }

    void themePresetsAndOmarchyDiscovery() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString themeDir = dir.filePath(QStringLiteral("themes"));
        writeFile(themeDir + QStringLiteral("/nord-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#2e3440\"\nforeground = \"#d8dee9\"\naccent = \"#88c0d0\"\n");

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSearchDirsForTest({themeDir});

        QCOMPARE(theme.availableThemes().size(), 6);
        QStringList availableIds;
        for (const QVariant &option : theme.availableThemes())
            availableIds.push_back(option.toMap().value(QStringLiteral("id")).toString());
        QVERIFY(!availableIds.contains(QStringLiteral("reui")));
        QVERIFY(!availableIds.contains(QStringLiteral("reui-dark")));
        QVERIFY(availableIds.contains(QStringLiteral("tinyspot")));

        theme.setThemeSelection(QStringLiteral("light"));
        QVERIFY(theme.light());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("light"));
        QVERIFY(!theme.reui());

        theme.setThemeSelection(QStringLiteral("dark"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("dark"));

        theme.setThemeSelection(QStringLiteral("reui"));
        QVERIFY(theme.light());
        QVERIFY(theme.reui());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QCOMPARE(theme.activeThemeName(), QStringLiteral("TinySpot Light"));
        QCOMPARE(theme.background().name(), QStringLiteral("#ffffff"));
        QCOMPARE(theme.background().alpha(), 219);
        QCOMPARE(theme.frame().name(), QStringLiteral("#f5f5f5"));
        QCOMPARE(theme.frame().alpha(), 219);
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#171717")));
        QCOMPARE(theme.accentForeground(), QColor(QStringLiteral("#fafafa")));
        QCOMPARE(theme.border(), QColor(QStringLiteral("#e5e5e5")));
        QCOMPARE(theme.selection(), QColor(0, 0, 0, 18));
        QCOMPARE(theme.selectionHover(), QColor(0, 0, 0, 9));
        QCOMPARE(theme.keycap().name(), QStringLiteral("#f5f5f5"));
        QCOMPARE(theme.keycap().alpha(), 195);
        QCOMPARE(theme.ring(), QColor(QStringLiteral("#a1a1a1")));

        theme.setThemeSelection(QStringLiteral("reui-dark"));
        QVERIFY(!theme.light());
        QVERIFY(theme.reui());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QCOMPARE(theme.activeThemeName(), QStringLiteral("TinySpot Dark"));
        QCOMPARE(theme.background().name(), QStringLiteral("#0a0a0a"));
        QCOMPARE(theme.background().alpha(), 214);
        QCOMPARE(theme.surface().name(), QStringLiteral("#171717"));
        QCOMPARE(theme.surface().alpha(), 173);
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#e5e5e5")));
        QCOMPARE(theme.accentForeground(), QColor(QStringLiteral("#171717")));
        QCOMPARE(theme.border(), QColor(255, 255, 255, 26));
        QCOMPARE(theme.selection(), QColor(255, 255, 255, 26));

        // T3 Code Dark: exact dark palette from T3 Code's theme tokens.
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        QVERIFY(!theme.light());
        QVERIFY(theme.reui());
        QVERIFY(theme.t3());
        QCOMPARE(theme.activeThemeName(), QStringLiteral("T3 Code Dark"));
        QCOMPARE(theme.background().name(), QStringLiteral("#0a0a0a"));
        QVERIFY(theme.background().alphaF() < 1.0);
        QVERIFY(theme.frame().alphaF() < 1.0);
        QCOMPARE(theme.surface().name(), QStringLiteral("#111111"));
        QVERIFY(theme.surface().alphaF() < 1.0);
        QCOMPARE(theme.frame().name(), QStringLiteral("#000000"));
        QCOMPARE(theme.foreground(), QColor(QStringLiteral("#f5f5f5")));
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#346bf1")));
        QCOMPARE(theme.ring(), QColor(QStringLiteral("#346bf1")));
        QCOMPARE(theme.border(), QColor(QStringLiteral("#191919")));
        QCOMPARE(theme.selection().name(), QStringLiteral("#ffffff"));
        QCOMPARE(theme.selection().alpha(), 26);
        QCOMPARE(theme.selectionHover().name(), QStringLiteral("#ffffff"));
        QCOMPARE(theme.selectionHover().alpha(), 14);

        theme.setThemeSelection(QStringLiteral("omarchy:nord-demo"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("omarchy:nord-demo"));
        QCOMPARE(theme.background().name(), QStringLiteral("#2e3440"));
        QVERIFY(theme.background().alphaF() < 1.0);
        QVERIFY(theme.surface().alphaF() < 1.0);
        QCOMPARE(theme.selection(), QColor(255, 255, 255, 26));
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#88c0d0")));
        QVERIFY(!theme.reui());
        QVERIFY(!theme.t3());

        theme.setThemeSelection(QStringLiteral("omarchy:../bad"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("system"));

        theme.setRadiusOverride(6);
        QCOMPARE(theme.radius(), 6);
        QCOMPARE(theme.radiusOverride(), 6);
    }

    void qmlSettingsViewLazyLoadsAndEscapeReturnsCleanly() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"));

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));

        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        // Verify SettingsView is truly lazy (not instantiated before opening).
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) == nullptr);

        // Open Settings via Ctrl+,
        QTest::keyClick(win, Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(backend.settingsOpen());
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) != nullptr);
        auto *settingsView = win->findChild<QQuickItem *>(QStringLiteral("settingsView"));
        auto *settingsSearch = win->findChild<QQuickItem *>(QStringLiteral("settingsSearchInput"));
        QVERIFY(settingsSearch != nullptr);
        QTRY_VERIFY(win->activeFocusItem() == settingsSearch);

        // Initial focus is visible on the Settings search field; Tab moves to the next control.
        QQuickItem *focusBeforeTab = win->activeFocusItem();
        QTest::keyClick(win, Qt::Key_Tab);
        QTRY_VERIFY(win->activeFocusItem() != nullptr);
        QVERIFY(win->activeFocusItem() != focusBeforeTab);
        QVERIFY(win->activeFocusItem() != settingsView);

        // First Escape closes Settings without dismissing launcher.
        int dismissed = 0;
        connect(&backend, &Backend::dismissRequested, this, [&]() { ++dismissed; });
        QTest::keyClick(win, Qt::Key_Escape);
        QVERIFY(!backend.settingsOpen());
        QCOMPARE(dismissed, 0);

        // Second Escape dismisses the palette.
        QTest::keyClick(win, Qt::Key_Escape);
        QCOMPARE(dismissed, 1);

        qInstallMessageHandler(g_prevHandler);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void qmlSettingsToggleSwitchesToggleOnceOnClick() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const bool hadCfg = qEnvironmentVariableIsSet("XDG_CONFIG_HOME");
        const QByteArray prevCfg = qgetenv("XDG_CONFIG_HOME");
        auto restore = qScopeGuard([&]() {
            if (hadCfg) qputenv("XDG_CONFIG_HOME", prevCfg); else qunsetenv("XDG_CONFIG_HOME");
        });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"));

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));

        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openSettings();
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) != nullptr);
        auto *settingsView = win->findChild<QQuickItem *>(QStringLiteral("settingsView"));
        auto *settingsSearch = win->findChild<QQuickItem *>(QStringLiteral("settingsSearchInput"));
        QVERIFY(settingsSearch != nullptr);
        QTRY_VERIFY(win->activeFocusItem() == settingsSearch);

        auto findSwitchByName = [&](const QString &name) -> QQuickItem * {
            QList<QQuickItem *> stack{settingsView};
            while (!stack.isEmpty()) {
                QQuickItem *item = stack.takeLast();
                if (!item || !item->isVisible())
                    continue;
                if (QString::fromLatin1(item->metaObject()->className()).contains(QLatin1String("ToggleSwitch")) &&
                    item->property("accessibleName").toString() == name) {
                    return item;
                }
                const auto children = item->childItems();
                for (QQuickItem *child : children)
                    stack.push_back(child);
            }
            return nullptr;
        };

        auto clickItemCenter = [&](QQuickItem *item) {
            const QPointF pt = item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0));
            QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, pt.toPoint());
        };

        // SettingRow toggle switch: click directly on the switch toggles ONCE each way.
        QQuickItem *bookmarksSwitch = findSwitchByName(QStringLiteral("Enable browser bookmarks"));
        QVERIFY(bookmarksSwitch != nullptr);
        QVERIFY(backend.bookmarksEnabled());
        clickItemCenter(bookmarksSwitch);
        QTRY_COMPARE(backend.bookmarksEnabled(), false);
        clickItemCenter(bookmarksSwitch);
        QTRY_COMPARE(backend.bookmarksEnabled(), true);

        // Clicking on the SettingRow body (left of the switch) also toggles ONCE.
        QQuickItem *rowLayout = bookmarksSwitch->parentItem();
        QVERIFY(rowLayout != nullptr);
        const QPointF rowLeft = rowLayout->mapToScene(QPointF(24.0, rowLayout->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, rowLeft.toPoint());
        QTRY_COMPARE(backend.bookmarksEnabled(), false);

        // Browser row toggle switch: click directly on the switch toggles ONCE each way.
        // Re-query the delegate item after each toggle because bookmarkSources is a QVariantList model.
        const QVariantList sources = backend.bookmarkSources();
        QVERIFY(!sources.isEmpty());
        const QVariantMap firstBrowser = sources.first().toMap();
        const QString browserId = firstBrowser.value(QStringLiteral("id")).toString();
        const QString browserName = firstBrowser.value(QStringLiteral("displayName")).toString();
        auto isBrowserEnabled = [&]() -> bool {
            for (const QVariant &v : backend.bookmarkSources()) {
                const QVariantMap m = v.toMap();
                if (m.value(QStringLiteral("id")).toString() == browserId)
                    return m.value(QStringLiteral("enabled")).toBool();
            }
            return false;
        };
        QQuickItem *browserSwitch = findSwitchByName(browserName);
        QVERIFY(browserSwitch != nullptr);
        const bool initialBrowser = isBrowserEnabled();
        const QPointF firstBrowserPt = browserSwitch->mapToScene(QPointF(browserSwitch->width() / 2.0, browserSwitch->height() / 2.0));
        clickItemCenter(browserSwitch);
        QTRY_COMPARE(isBrowserEnabled(), !initialBrowser);
        QTRY_VERIFY([&]() {
            browserSwitch = findSwitchByName(browserName);
            if (!browserSwitch || browserSwitch->width() <= 0 || browserSwitch->height() <= 0)
                return false;
            if (browserSwitch->property("checked").toBool() != !initialBrowser)
                return false;
            const QPointF pt = browserSwitch->mapToScene(QPointF(browserSwitch->width() / 2.0, browserSwitch->height() / 2.0));
            return qAbs(pt.x() - firstBrowserPt.x()) < 2.0 && qAbs(pt.y() - firstBrowserPt.y()) < 2.0;
        }());
        clickItemCenter(browserSwitch);
        QTRY_COMPARE(isBrowserEnabled(), initialBrowser);

        QCOMPARE(g_qmlWarnings, 0);
    }

    void qmlSettingsFocusNotStolenByQueuedFocusSearch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"));

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));

        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        // Simulate IPC `settings` sequence even if a queued focusSearch races with openSettings().
        backend.resetForOpen();
        backend.setPanelVisible(true);
        QMetaObject::invokeMethod(win, "focusSearch", Qt::QueuedConnection);
        backend.openSettings();

        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) != nullptr);
        auto *settingsView = win->findChild<QQuickItem *>(QStringLiteral("settingsView"));
        auto *settingsSearch = win->findChild<QQuickItem *>(QStringLiteral("settingsSearchInput"));
        QVERIFY(settingsSearch != nullptr);
        QTRY_VERIFY(win->activeFocusItem() == settingsSearch);

        // Let any queued invocations flush and confirm focus stays in Settings.
        QCoreApplication::processEvents();
        QVERIFY(win->activeFocusItem() == settingsSearch);

        // Calling focusSearch directly while Settings is open must be a no-op.
        QMetaObject::invokeMethod(win, "focusSearch");
        QCoreApplication::processEvents();
        QVERIFY(win->activeFocusItem() == settingsSearch);

        // Closing Settings returns focus to search input.
        QTest::keyClick(win, Qt::Key_Escape);
        QVERIFY(!backend.settingsOpen());
        QTRY_VERIFY(win->activeFocusItem() != nullptr);
        QVERIFY(win->activeFocusItem() != settingsView);
        QVERIFY(win->activeFocusItem() != settingsSearch);

        QCOMPARE(g_qmlWarnings, 0);
    }
};

QTEST_MAIN(BookmarksSettingsTests)
#include "bookmarks_settings_tests.moc"

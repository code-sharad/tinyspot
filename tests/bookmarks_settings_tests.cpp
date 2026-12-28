#include "backend.h"
#include "bookmarks.h"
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
        "CREATE TABLE moz_places (id INTEGER PRIMARY KEY, url TEXT);"
        "CREATE TABLE moz_bookmarks (id INTEGER PRIMARY KEY, type INTEGER, fk INTEGER, parent INTEGER, title TEXT);"
        "INSERT INTO moz_bookmarks VALUES (1, 2, NULL, 0, '');"
        "INSERT INTO moz_bookmarks VALUES (2, 2, NULL, 1, 'menu');"
        "INSERT INTO moz_bookmarks VALUES (3, 2, NULL, 1, 'toolbar');"
        "INSERT INTO moz_bookmarks VALUES (4, 2, NULL, 3, 'Dev');"
        "INSERT INTO moz_places VALUES (10, 'https://doc.qt.io/qt-6/');"
        "INSERT INTO moz_places VALUES (11, 'https://wiki.archlinux.org/');"
        "INSERT INTO moz_places VALUES (12, 'javascript:alert(1)');"
        "INSERT INTO moz_places VALUES (13, 'place:sort=8');"
        "INSERT INTO moz_bookmarks VALUES (20, 1, 10, 4, 'Qt 6 Docs');"
        "INSERT INTO moz_bookmarks VALUES (21, 1, 11, 2, 'Arch Wiki');"
        "INSERT INTO moz_bookmarks VALUES (22, 1, 12, 3, 'Bad JS');"
        "INSERT INTO moz_bookmarks VALUES (23, 1, 13, 3, 'Bad Place');";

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
        "        { \"type\": \"url\", \"name\": \"__TITLE_A__\", \"url\": \"__URL_A__\" },\n"
        "        { \"type\": \"folder\", \"name\": \"Work\", \"children\": [\n"
        "          { \"type\": \"url\", \"name\": \"__TITLE_B__\", \"url\": \"__URL_B__\" },\n"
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
    void settingsStoreRoundTripAndSecurity() {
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
        QCOMPARE(store.settings().enabledBrowsers.size(), 6);

        LauncherSettings s = store.settings();
        s.bookmarkPrefix = QStringLiteral("k");
        s.enabledBrowsers = {QStringLiteral("brave"), QStringLiteral("zen")};
        s.themeId = QStringLiteral("dark");
        s.cornerRadiusOverride = 8;
        s.compactRows = true;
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
        QCOMPARE(reloaded.settings().enabledBrowsers, QStringList({QStringLiteral("brave"), QStringLiteral("zen")}));
        QCOMPARE(reloaded.settings().themeId, QStringLiteral("dark"));
        QCOMPARE(reloaded.settings().cornerRadiusOverride, 8);
        QVERIFY(reloaded.settings().compactRows);
        QCOMPARE(reloaded.settings().maxVisibleResults, 25);
        QVERIFY(reloaded.settings().closeOnBlur);

        // Reject unsafe themeId and unknown browser IDs on load.
        writeFile(cfgPath, R"({
            "version": 1,
            "themeId": "omarchy:../escape",
            "enabledBrowsers": ["brave", "evil-browser", "brave"],
            "maxVisibleResults": 9999
        })");
        SettingsStore sanitized(cfgPath);
        QVERIFY(sanitized.load(&err));
        QCOMPARE(sanitized.settings().themeId, QStringLiteral("system"));
        QCOMPARE(sanitized.settings().enabledBrowsers, QStringList({QStringLiteral("brave")}));
        QCOMPARE(sanitized.settings().maxVisibleResults, 50);

        sanitized.reset();
        QCOMPARE(sanitized.settings().bookmarkPrefix, QStringLiteral("br"));
        QCOMPARE(sanitized.settings().themeId, QStringLiteral("system"));
    }

    void chromiumAndGeckoParsingAndUrlSafety() {
        QVERIFY(BookmarksImporter::isSafeHttpUrl(QStringLiteral("https://github.com/omacom/omarchy")));
        QVERIFY(BookmarksImporter::isSafeHttpUrl(QStringLiteral("http://localhost:3000/docs")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("javascript:alert(1)")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("data:text/html,<script>")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("file:///etc/passwd")));
        QVERIFY(!BookmarksImporter::isSafeHttpUrl(QStringLiteral("chrome://settings")));

        QVector<BookmarkEntry> chromium;
        QString err;
        QVERIFY(BookmarksImporter::parseChromiumBookmarksJson(
            syntheticChromiumBookmarks("GitHub", "https://github.com/", "Linear Docs", "https://linear.app/docs"),
            QStringLiteral("brave"), &chromium, &err));
        QCOMPARE(chromium.size(), 2);
        QCOMPARE(chromium.at(0).title, QStringLiteral("GitHub"));
        QCOMPARE(chromium.at(0).folder, QStringLiteral("Bookmarks bar"));
        QCOMPARE(chromium.at(1).title, QStringLiteral("Linear Docs"));
        QCOMPARE(chromium.at(1).folder, QStringLiteral("Bookmarks bar / Work"));

        // Invalid JSON fails cleanly.
        QVector<BookmarkEntry> bad;
        QVERIFY(!BookmarksImporter::parseChromiumBookmarksJson(QByteArrayLiteral("{broken"), QStringLiteral("chrome"), &bad, &err));
        QVERIFY(!err.isEmpty());

        // Synthetic Firefox/Zen places.sqlite parsing.
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString dbPath = dir.filePath(QStringLiteral("places.sqlite"));
        createSyntheticGeckoPlacesDb(dbPath);

        QVector<BookmarkEntry> gecko;
        err.clear();
        QVERIFY(BookmarksImporter::readGeckoPlacesSqlite(dbPath, QStringLiteral("zen"), &gecko, &err));
        QCOMPARE(gecko.size(), 2);
        QCOMPARE(gecko.at(0).title, QStringLiteral("Qt 6 Docs"));
        QCOMPARE(gecko.at(0).folder, QStringLiteral("Toolbar / Dev"));
        QCOMPARE(gecko.at(1).title, QStringLiteral("Arch Wiki"));
        QCOMPARE(gecko.at(1).folder, QStringLiteral("Menu"));
    }

    void multiBrowserScanAndBackendBookmarkMode() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());

        const QString braveRoot = dir.filePath(QStringLiteral("brave"));
        const QString chromeRoot = dir.filePath(QStringLiteral("chrome"));
        const QString firefoxRoot = dir.filePath(QStringLiteral("firefox"));
        const QString zenRoot = dir.filePath(QStringLiteral("zen"));

        writeFile(braveRoot + QStringLiteral("/Default/Bookmarks"),
                  syntheticChromiumBookmarks("Brave Docs", "https://brave.com/docs", "Rust Book", "https://doc.rust-lang.org/"));
        writeFile(chromeRoot + QStringLiteral("/Profile 1/Bookmarks"),
                  syntheticChromiumBookmarks("Chrome Web Store", "https://chromewebstore.google.com/", "MDN", "https://developer.mozilla.org/"));
        writeFile(firefoxRoot + QStringLiteral("/profiles.ini"),
                  "[Profile0]\nName=default\nIsRelative=1\nPath=fx.default\n");
        createSyntheticGeckoPlacesDb(firefoxRoot + QStringLiteral("/fx.default/places.sqlite"));
        createSyntheticGeckoPlacesDb(zenRoot + QStringLiteral("/zen.default/places.sqlite"));

        QHash<QString, QStringList> roots;
        roots.insert(QStringLiteral("brave"), {braveRoot});
        roots.insert(QStringLiteral("chrome"), {chromeRoot});
        roots.insert(QStringLiteral("firefox"), {firefoxRoot});
        roots.insert(QStringLiteral("zen"), {zenRoot});

        Backend b(QStringLiteral("software"), Backend::Mode::Live);
        b.setSettingsConfigPathForTest(dir.filePath(QStringLiteral("settings.json")));
        b.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        b.setOpenUrlDisabledForTest(true);
        b.setLaunchDisabledForTest(true);
        b.hyprland()->setTestMode(true);
        b.omarchyControls()->setStateForTest({true, false, 6500, {}});
        b.setDesktopApps({});
        b.setBookmarkSearchRootsForTest(roots);

        // All 4 detected browsers appear (uninstalled chromium/brave-origin are hidden), total 8 bookmarks.
        QCOMPARE(b.bookmarkCount(), 8);
        QCOMPARE(b.bookmarkSources().size(), 4);
        QVERIFY(!b.bookmarkMode());

        // Default empty query shows Settings (not flooded with bookmarks).
        b.resetForOpen();
        QCOMPARE(b.bookmarkMode(), false);
        QCOMPARE(b.selectedEntryId(), QStringLiteral("omarchy:night-light"));

        // Typing "br" enters bookmark mode and lists all imported bookmarks.
        b.setQuery(QStringLiteral("br"));
        QVERIFY(b.bookmarkMode());
        QCOMPARE(b.resultCount(), 8);

        // Typing "br rust" narrows to Rust Book from Brave.
        b.setQuery(QStringLiteral("br rust"));
        QVERIFY(b.bookmarkMode());
        QCOMPARE(b.resultCount(), 1);
        QCOMPARE(b.selectedEntryTitle(), QStringLiteral("Rust Book"));
        b.activate();
        QCOMPARE(b.lastOpenedUrl(), QStringLiteral("https://doc.rust-lang.org/"));
        QCOMPARE(b.lastOpenedBrowserId(), QString());

        // Changing prefix to "k" switches trigger immediately.
        b.setBookmarkPrefix(QStringLiteral("k"));
        b.setQuery(QStringLiteral("br"));
        QVERIFY(!b.bookmarkMode());
        b.setQuery(QStringLiteral("k qt"));
        QVERIFY(b.bookmarkMode());
        QCOMPARE(b.resultCount(), 2); // Firefox + Zen

        // Disable Firefox -> only Zen remains.
        b.setBrowserEnabled(QStringLiteral("firefox"), false);
        QCOMPARE(b.bookmarkCount(), 6);
        QCOMPARE(b.resultCount(), 1);
        QCOMPARE(b.selectedEntryKind(), QStringLiteral("BOOKMARK"));

        // Alt+O explicitly requests source browser ("zen").
        b.openActions();
        QVERIFY(b.triggerActionShortcut(QStringLiteral("O")));
        QCOMPARE(b.lastOpenedBrowserId(), QStringLiteral("zen"));
    }

    void themePresetsAndOmarchyDiscovery() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString themeDir = dir.filePath(QStringLiteral("themes"));
        writeFile(themeDir + QStringLiteral("/nord-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#2e3440\"\nforeground = \"#d8dee9\"\naccent = \"#88c0d0\"\n");

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSearchDirsForTest({themeDir});

        // system, dark, light, nord-demo
        QCOMPARE(theme.availableThemes().size(), 4);

        theme.setThemeSelection(QStringLiteral("light"));
        QVERIFY(theme.light());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("light"));

        theme.setThemeSelection(QStringLiteral("dark"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("dark"));

        theme.setThemeSelection(QStringLiteral("omarchy:nord-demo"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("omarchy:nord-demo"));
        QCOMPARE(theme.background(), QColor(QStringLiteral("#2e3440")));
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#88c0d0")));

        // Invalid selection falls back safely to system.
        theme.setThemeSelection(QStringLiteral("omarchy:../bad"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("system"));

        // Corner radius override works live.
        theme.setRadiusOverride(6);
        QCOMPARE(theme.radius(), 6);
        QCOMPARE(theme.radiusOverride(), 6);
    }

    void qmlSettingsViewLoadsAndEscapeReturnsCleanly() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        Backend backend(QStringLiteral("software"));

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));

        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        // Open Settings via Ctrl+,
        QTest::keyClick(win, Qt::Key_Comma, Qt::ControlModifier);
        QVERIFY(backend.settingsOpen());
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) != nullptr);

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
};

QTEST_MAIN(BookmarksSettingsTests)
#include "bookmarks_settings_tests.moc"

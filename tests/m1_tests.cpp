#include "backend.h"
#include "desktop_apps.h"
#include "hyprland.h"
#include "omarchy_controls.h"
#include "tray_icon.h"
#include "worktree_store.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

void writeTextFile(const QString &path, const QByteArray &data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    QVERIFY2(f.open(QIODevice::WriteOnly | QIODevice::Truncate), qPrintable(path));
    f.write(data);
    f.close();
}

DesktopApp makeApp(const QString &id,
                   const QString &name,
                   const QString &wmClass,
                   const QString &program) {
    DesktopApp a;
    a.id = id;
    a.name = name;
    a.wmClass = wmClass;
    a.program = program;
    a.execRaw = program;
    a.genericName = QStringLiteral("Application");
    return a;
}

HyprlandWindow makeWin(const QString &addr,
                       const QString &cls,
                       const QString &title,
                       int ws,
                       int focusHistoryId = 0) {
    HyprlandWindow w;
    w.address = addr;
    w.windowClass = cls;
    w.initialClass = cls;
    w.title = title;
    w.initialTitle = title;
    w.workspaceId = ws;
    w.workspaceName = QString::number(ws);
    w.focusHistoryId = focusHistoryId;
    w.mapped = true;
    return w;
}

void initGitHead(const QString &worktreeDir, const QByteArray &headContent) {
    writeTextFile(worktreeDir + QStringLiteral("/.git/HEAD"), headContent);
}

} // namespace

class M1Tests : public QObject {
    Q_OBJECT

private slots:
    void desktopEntryParsingAndExecSplitting() {
        QString prog;
        QStringList args;
        QVERIFY(DesktopApps::splitExecLine(
            QStringLiteral("\"/usr/bin/my app\" --flag=\"a b\" %U %%literal %f"), &prog, &args));
        QCOMPARE(prog, QStringLiteral("/usr/bin/my app"));
        QCOMPARE(args, QStringList({QStringLiteral("--flag=a b"), QStringLiteral("%literal")}));
        QVERIFY(!DesktopApps::splitExecLine(QStringLiteral("   %U %f  "), &prog, &args));

        DesktopApp app;
        const QString desktop = QStringLiteral(
            "[Desktop Entry]\n"
            "Type=Application\n"
            "Name=Chromium\n"
            "GenericName=Web Browser\n"
            "Comment=Access the Internet\n"
            "Keywords=web;browser;chrome;\n"
            "Exec=chromium --enable-features=Wayland %U\n"
            "StartupWMClass=chromium\n"
            "Terminal=false\n"
            "\n"
            "[Desktop Action new-window]\n"
            "Name=New Window\n"
            "Exec=chromium --new-window\n");
        QVERIFY(DesktopApps::parseDesktopEntry(QStringLiteral("/tmp/chromium.desktop"),
                                               QStringLiteral("chromium"),
                                               desktop,
                                               &app));
        QCOMPARE(app.name, QStringLiteral("Chromium"));
        QCOMPARE(app.program, QStringLiteral("chromium"));
        QCOMPARE(app.args, QStringList({QStringLiteral("--enable-features=Wayland")}));
        QCOMPARE(app.keywords.size(), 3);

        // Hidden / NoDisplay / Link / NotShowIn must be skipped.
        QVERIFY(!DesktopApps::parseDesktopEntry(QStringLiteral("/tmp/h.desktop"), QStringLiteral("h"),
                                                QStringLiteral("[Desktop Entry]\nType=Application\nName=H\nExec=h\nNoDisplay=true\n"), &app));
        QVERIFY(!DesktopApps::parseDesktopEntry(QStringLiteral("/tmp/h.desktop"), QStringLiteral("h"),
                                                QStringLiteral("[Desktop Entry]\nType=Application\nName=H\nExec=h\nHidden=true\n"), &app));
        QVERIFY(!DesktopApps::parseDesktopEntry(QStringLiteral("/tmp/h.desktop"), QStringLiteral("h"),
                                                QStringLiteral("[Desktop Entry]\nType=Link\nName=L\nURL=https://example.com\n"), &app));
        QVERIFY(!DesktopApps::parseDesktopEntry(QStringLiteral("/tmp/h.desktop"), QStringLiteral("h"),
                                                QStringLiteral("[Desktop Entry]\nType=Application\nName=N\nExec=n\nNotShowIn=Hyprland;\n"), &app));

        // Directory scan precedence + nested ID.
        QTemporaryDir userDir;
        QTemporaryDir sysDir;
        QVERIFY(userDir.isValid() && sysDir.isValid());
        writeTextFile(sysDir.filePath(QStringLiteral("demo.desktop")),
                      "[Desktop Entry]\nType=Application\nName=System Demo\nExec=sys-demo\n");
        writeTextFile(userDir.filePath(QStringLiteral("demo.desktop")),
                      "[Desktop Entry]\nType=Application\nName=User Demo\nExec=user-demo\n");
        writeTextFile(sysDir.filePath(QStringLiteral("sub/tool.desktop")),
                      "[Desktop Entry]\nType=Application\nName=Sub Tool\nExec=sub-tool\n");

        const auto scanned = DesktopApps::scanDirectories({userDir.path(), sysDir.path()});
        QCOMPARE(scanned.size(), 2);
        QCOMPARE(scanned.at(0).id, QStringLiteral("sub-tool"));
        QCOMPARE(scanned.at(1).id, QStringLiteral("demo"));
        QCOMPARE(scanned.at(1).name, QStringLiteral("User Demo"));

        // Reverse-DNS matching.
        DesktopApp ghostty = makeApp(QStringLiteral("com.mitchellh.ghostty"),
                                     QStringLiteral("Ghostty"),
                                     QString(),
                                     QStringLiteral("ghostty"));
        QVERIFY(DesktopApps::matchesWindowClass(ghostty, makeWin(QStringLiteral("0x1"), QStringLiteral("ghostty"), QStringLiteral("zsh"), 3)));
    }

    void hyprlandJsonParsingAndValidation() {
        QVERIFY(HyprlandAdapter::isValidAddress(QStringLiteral("0x55a1B2")));
        QCOMPARE(HyprlandAdapter::normalizeAddress(QStringLiteral(" 0x55A1B2 ")), QStringLiteral("0x55a1b2"));
        QVERIFY(!HyprlandAdapter::isValidAddress(QStringLiteral("55a1b2")));
        QVERIFY(!HyprlandAdapter::isValidAddress(QStringLiteral("0x123;rm -rf /")));
        QVERIFY(!HyprlandAdapter::isValidAddress(QStringLiteral("0x")));

        const QByteArray clientsJson = R"([
            {
                "address": "0xAAA1",
                "class": "Code",
                "initialClass": "Code",
                "title": "atlas-fix-login - Visual Studio Code",
                "initialTitle": "Visual Studio Code",
                "workspace": { "id": 4, "name": "4" },
                "monitor": 0,
                "pid": 1234,
                "focusHistoryID": 0,
                "mapped": true,
                "hidden": false,
                "fullscreen": 1,
                "floating": false
            },
            {
                "address": "0xBBB2",
                "class": "unmapped-app",
                "mapped": false
            }
        ])";
        QVector<HyprlandWindow> wins;
        QString err;
        QVERIFY(HyprlandAdapter::parseClientsJson(clientsJson, &wins, &err));
        QCOMPARE(wins.size(), 1);
        QCOMPARE(wins.at(0).address, QStringLiteral("0xaaa1"));
        QCOMPARE(wins.at(0).workspaceId, 4);
        QVERIFY(wins.at(0).fullscreen);

        QVERIFY(!HyprlandAdapter::parseClientsJson(QByteArrayLiteral("{not-an-array}"), &wins, &err));
        QVERIFY(!err.isEmpty());

        QCOMPARE(HyprlandAdapter::parseActiveWindowAddressJson(QByteArrayLiteral(R"({"address":"0xDEADBEEF"})")),
                 QStringLiteral("0xdeadbeef"));
        QCOMPARE(HyprlandAdapter::parseActiveWindowAddressJson(QByteArrayLiteral("{}")), QString());
    }

    void worktreeStoreBranchesAndSessionOnlyLinks() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString wtMain = dir.filePath(QStringLiteral("atlas"));
        const QString wtFix = dir.filePath(QStringLiteral("atlas-fix-login"));
        const QString wtDet = dir.filePath(QStringLiteral("atlas-detached"));
        const QString gitDirPtr = dir.filePath(QStringLiteral("git-worktrees/fix-login"));
        const QString cfgPath = dir.filePath(QStringLiteral("config/worktrees.json"));

        initGitHead(wtMain, "ref: refs/heads/main\n");
        writeTextFile(gitDirPtr + QStringLiteral("/HEAD"), "ref: refs/heads/fix-login\n");
        writeTextFile(wtFix + QStringLiteral("/.git"),
                      QByteArray("gitdir: ") + gitDirPtr.toUtf8() + "\n");
        initGitHead(wtDet, "abcdef1234567890abcdef1234567890abcdef12\n");

        QCOMPARE(WorktreeStore::detectGitBranch(wtMain), QStringLiteral("main"));
        QCOMPARE(WorktreeStore::detectGitBranch(wtFix), QStringLiteral("fix-login"));
        QCOMPARE(WorktreeStore::detectGitBranch(wtDet), QStringLiteral("detached@abcdef1"));

        WorktreeStore store(cfgPath);
        QString err;
        QVERIFY(store.upsertWorktree(wtFix, QStringLiteral("Atlas"), QStringLiteral("atlas"), &err));
        QVERIFY(store.upsertWorktree(wtMain, QStringLiteral("Atlas"), QStringLiteral("atlas"), &err));
        QVERIFY(!store.linkWindow(dir.filePath(QStringLiteral("unknown")), QStringLiteral("editor"), QStringLiteral("0x111"), &err));
        QVERIFY(!store.linkWindow(wtFix, QStringLiteral("browser"), QStringLiteral("0x111"), &err));
        QVERIFY(!store.linkWindow(wtFix, QStringLiteral("editor"), QStringLiteral("not-hex"), &err));
        QVERIFY(store.linkWindow(wtFix, QStringLiteral("editor"), QStringLiteral("0x101A"), &err));
        QVERIFY(store.linkWindow(wtFix, QStringLiteral("terminal"), QStringLiteral("0x201B"), &err));
        QVERIFY(store.save(&err));

        // Verify saved JSON omits live window addresses and has 0600 permissions.
        QFile f(cfgPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray raw = f.readAll();
        f.close();
        QVERIFY(!raw.contains("0x101a"));
        QVERIFY(!raw.contains("0x201b"));
        QVERIFY(!raw.contains("editorAddress"));
        QVERIFY(!raw.contains("terminalAddress"));
        const auto perms = QFileInfo(cfgPath).permissions();
        QVERIFY((perms & QFileDevice::ReadGroup) == 0);
        QVERIFY((perms & QFileDevice::ReadOther) == 0);

        // Reload ignores injected window addresses.
        WorktreeStore reloaded(cfgPath);
        QVERIFY(reloaded.load(&err));
        QCOMPARE(reloaded.entries().size(), 2);
        QVERIFY(reloaded.entries().at(0).editorAddress.isEmpty());
        QVERIFY(reloaded.entries().at(0).terminalAddress.isEmpty());
        QCOMPARE(reloaded.entries().at(0).branch, QStringLiteral("fix-login"));

        // Stale link pruning.
        const QStringList pruned = store.pruneStaleLinks({
            makeWin(QStringLiteral("0x201b"), QStringLiteral("ghostty"), QStringLiteral("term"), 4),
        });
        QCOMPARE(pruned.size(), 1);
        QVERIFY(pruned.at(0).contains(QStringLiteral("editor window closed")));
        QVERIFY(store.entries().at(0).editorAddress.isEmpty());
        QCOMPARE(store.entries().at(0).terminalAddress, QStringLiteral("0x201b"));
    }

    void omarchyNightLightParsingAndTestToggle() {
        const auto on = OmarchyControls::parseNightLightStatusJson(R"({"enabled":true,"temperature":4000})");
        QVERIFY(on.available);
        QVERIFY(on.enabled);
        QCOMPARE(on.temperature, 4000);

        const auto nullTemp = OmarchyControls::parseNightLightStatusJson(R"({"enabled":false,"temperature":null})");
        QVERIFY(nullTemp.available);
        QVERIFY(!nullTemp.enabled);
        QCOMPARE(nullTemp.temperature, 0);

        const auto bad = OmarchyControls::parseNightLightStatusJson(R"({"foo":"bar"})");
        QVERIFY(!bad.available);
        QVERIFY(!bad.error.isEmpty());

        OmarchyControls controls;
        controls.setStateForTest({true, false, 6500, {}});
        QSignalSpy spy(&controls, &OmarchyControls::nightLightChanged);
        controls.toggleNightLight();
        QCOMPARE(spy.count(), 1);
        QVERIFY(controls.nightLight().enabled);
        QCOMPARE(controls.nightLight().temperature, 4000);
    }

    void atlasTwoWorktreeBidirectionalSwitchAndStaleTarget() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString wtFix = dir.filePath(QStringLiteral("atlas-fix-login"));
        const QString wtMain = dir.filePath(QStringLiteral("atlas-main"));
        initGitHead(wtFix, "ref: refs/heads/fix-login\n");
        initGitHead(wtMain, "ref: refs/heads/main\n");

        Backend b(QStringLiteral("software"), Backend::Mode::Live);
        b.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        b.setLaunchDisabledForTest(true);
        b.hyprland()->setTestMode(true);
        b.omarchyControls()->setStateForTest({true, false, 6500, {}});
        b.setDesktopApps({
            makeApp(QStringLiteral("code"), QStringLiteral("VS Code"), QStringLiteral("Code"), QStringLiteral("code")),
            makeApp(QStringLiteral("ghostty"), QStringLiteral("Ghostty"), QStringLiteral("ghostty"), QStringLiteral("ghostty")),
            makeApp(QStringLiteral("chromium"), QStringLiteral("Chromium"), QStringLiteral("chromium"), QStringLiteral("chromium")),
        });
        b.hyprland()->setSnapshot({
                                      makeWin(QStringLiteral("0x101"), QStringLiteral("Code"), QStringLiteral("Atlas - fix-login"), 4, 1),
                                      makeWin(QStringLiteral("0x102"), QStringLiteral("Code"), QStringLiteral("Atlas - main"), 2, 2),
                                      makeWin(QStringLiteral("0x201"), QStringLiteral("ghostty"), QStringLiteral("zsh atlas-fix-login"), 4, 3),
                                      makeWin(QStringLiteral("0x202"), QStringLiteral("ghostty"), QStringLiteral("zsh atlas-main"), 2, 4),
                                      makeWin(QStringLiteral("0x301"), QStringLiteral("chromium"), QStringLiteral("Docs"), 1, 0),
                                  },
                                  QStringLiteral("0x301"));

        QString err;
        QVERIFY(b.registerWorktree(wtFix, QStringLiteral("Atlas"), &err));
        QVERIFY(b.registerWorktree(wtMain, QStringLiteral("Atlas"), &err));
        QVERIFY(b.linkWorktreeWindow(wtFix, QStringLiteral("editor"), QStringLiteral("0x101"), &err));
        QVERIFY(b.linkWorktreeWindow(wtFix, QStringLiteral("terminal"), QStringLiteral("0x201"), &err));
        QVERIFY(b.linkWorktreeWindow(wtMain, QStringLiteral("editor"), QStringLiteral("0x102"), &err));
        QVERIFY(b.linkWorktreeWindow(wtMain, QStringLiteral("terminal"), QStringLiteral("0x202"), &err));

        // Search "atl fix" -> focus fix-login editor.
        b.resetForOpen();
        b.setQuery(QStringLiteral("atl fix"));
        QVERIFY(b.resultCount() >= 1);
        QCOMPARE(b.selectedEntryTitle(), QStringLiteral("Atlas · fix-login"));
        b.activate();
        QCOMPARE(b.hyprland()->lastFocusedAddress(), QStringLiteral("0x101"));
        QCOMPARE(b.launchedAppCount(), 0);

        // Switch direction -> main editor.
        b.resetForOpen();
        b.setQuery(QStringLiteral("atlas main"));
        QCOMPARE(b.selectedEntryTitle(), QStringLiteral("Atlas · main"));
        b.activate();
        QCOMPARE(b.hyprland()->lastFocusedAddress(), QStringLiteral("0x102"));
        QCOMPARE(b.launchedAppCount(), 0);

        // Switch back -> fix-login linked terminal via Ctrl+K / Alt+T.
        b.resetForOpen();
        b.setQuery(QStringLiteral("atlas fix"));
        b.openActions();
        QVERIFY(b.triggerActionShortcut(QStringLiteral("T")));
        QCOMPARE(b.hyprland()->lastFocusedAddress(), QStringLiteral("0x201"));
        QCOMPARE(b.launchedAppCount(), 0);

        // Close fix-login editor window -> stale link pruned, banner explains it, no relaunch.
        b.hyprland()->setSnapshot({
                                      makeWin(QStringLiteral("0x102"), QStringLiteral("Code"), QStringLiteral("Atlas - main"), 2, 2),
                                      makeWin(QStringLiteral("0x201"), QStringLiteral("ghostty"), QStringLiteral("zsh atlas-fix-login"), 4, 3),
                                      makeWin(QStringLiteral("0x202"), QStringLiteral("ghostty"), QStringLiteral("zsh atlas-main"), 2, 4),
                                      makeWin(QStringLiteral("0x301"), QStringLiteral("chromium"), QStringLiteral("Docs"), 1, 0),
                                  },
                                  QStringLiteral("0x301"));
        QVERIFY(b.statusBanner().contains(QStringLiteral("editor window closed")));
        QCOMPARE(b.launchedAppCount(), 0);
        // Primary target for Atlas · fix-login gracefully falls back to its live terminal.
        b.resetForOpen();
        b.setQuery(QStringLiteral("atlas fix"));
        b.activate();
        QCOMPARE(b.hyprland()->lastFocusedAddress(), QStringLiteral("0x201"));
        QCOMPARE(b.launchedAppCount(), 0);
    }

    void focusVsLaunchAndAmbiguousTargetAndStaleRace() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend b(QStringLiteral("software"), Backend::Mode::Live);
        b.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        b.setLaunchDisabledForTest(true);
        b.hyprland()->setTestMode(true);
        b.omarchyControls()->setStateForTest({true, false, 6500, {}});
        b.setDesktopApps({
            makeApp(QStringLiteral("chromium"), QStringLiteral("Chromium"), QStringLiteral("chromium"), QStringLiteral("chromium")),
            makeApp(QStringLiteral("firefox"), QStringLiteral("Firefox"), QStringLiteral("firefox"), QStringLiteral("firefox")),
            makeApp(QStringLiteral("code"), QStringLiteral("VS Code"), QStringLiteral("Code"), QStringLiteral("code")),
        });
        b.hyprland()->setSnapshot({
                                      makeWin(QStringLiteral("0xaaa"), QStringLiteral("chromium"), QStringLiteral("GitHub"), 1),
                                      makeWin(QStringLiteral("0xbbb"), QStringLiteral("Code"), QStringLiteral("Window A"), 2),
                                      makeWin(QStringLiteral("0xccc"), QStringLiteral("Code"), QStringLiteral("Window B"), 3),
                                  },
                                  QStringLiteral("0xaaa"));

        // 0 windows -> Launch.
        b.resetForOpen();
        b.setQuery(QStringLiteral("firefox"));
        QCOMPARE(b.selectedEntryId(), QStringLiteral("app:firefox"));
        b.activate();
        QCOMPARE(b.launchedAppCount(), 1);
        QCOMPARE(b.lastLaunchedAppId(), QStringLiteral("firefox"));

        // 1 window -> Focus (0 extra launches), Alt+N -> explicit new window.
        b.resetForOpen();
        b.setQuery(QStringLiteral("chromium"));
        b.activate();
        QCOMPARE(b.hyprland()->lastFocusedAddress(), QStringLiteral("0xaaa"));
        QCOMPARE(b.launchedAppCount(), 1);
        b.resetForOpen();
        b.setQuery(QStringLiteral("chromium"));
        b.openActions();
        QVERIFY(b.triggerActionShortcut(QStringLiteral("N")));
        QCOMPARE(b.launchedAppCount(), 2);
        QCOMPARE(b.lastLaunchedAppId(), QStringLiteral("chromium"));

        // 2 windows -> Ambiguous APP opens action chooser instead of guessing or duplicating.
        b.resetForOpen();
        b.setQuery(QStringLiteral("vs code"));
        QCOMPARE(b.selectedEntryId(), QStringLiteral("app:code"));
        b.activate();
        QVERIFY(b.actionsOpen());
        QCOMPARE(b.launchedAppCount(), 2);
        QVERIFY(b.statusBanner().contains(QStringLiteral("Multiple open windows")));
    }

    void stableSelectionGenerationCancelAndOffline() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend b(QStringLiteral("software"), Backend::Mode::Live);
        b.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        b.setLaunchDisabledForTest(true);
        b.hyprland()->setTestMode(true);
        b.omarchyControls()->setStateForTest({false, false, 0, QStringLiteral("not found")});
        b.setDesktopApps({
            makeApp(QStringLiteral("alpha"), QStringLiteral("Alpha"), QStringLiteral("alpha"), QStringLiteral("alpha")),
            makeApp(QStringLiteral("beta"), QStringLiteral("Beta"), QStringLiteral("beta"), QStringLiteral("beta")),
        });
        b.hyprland()->setSnapshot({
                                      makeWin(QStringLiteral("0x111"), QStringLiteral("alpha"), QStringLiteral("Alpha Win"), 1),
                                      makeWin(QStringLiteral("0x222"), QStringLiteral("beta"), QStringLiteral("Beta Win"), 2),
                                  },
                                  QStringLiteral("0x111"));

        // Captures previous window on open and restores on Escape.
        b.resetForOpen();
        QCOMPARE(b.hyprland()->previousWindowAddress(), QStringLiteral("0x111"));
        b.pressEscape();
        QCOMPARE(b.hyprland()->lastFocusedAddress(), QStringLiteral("0x111"));

        // Stable selection across live window insertion:
        // Exact app name "beta" selects app:beta (which focuses 0x222 cleanly);
        // manually selecting window:0x222 keeps that exact identity even when another window opens on top.
        b.resetForOpen();
        b.setQuery(QStringLiteral("beta"));
        QCOMPARE(b.selectedEntryId(), QStringLiteral("app:beta"));
        b.setQuery(QStringLiteral("beta win"));
        const QString pickedId = b.selectedEntryId();
        QCOMPARE(pickedId, QStringLiteral("window:0x222"));
        b.hyprland()->setSnapshot({
                                      makeWin(QStringLiteral("0x333"), QStringLiteral("beta"), QStringLiteral("Beta Win Top"), 3),
                                      makeWin(QStringLiteral("0x111"), QStringLiteral("alpha"), QStringLiteral("Alpha Win"), 1),
                                      makeWin(QStringLiteral("0x222"), QStringLiteral("beta"), QStringLiteral("Beta Win"), 2),
                                  },
                                  QStringLiteral("0x333"));
        QCOMPARE(b.selectedEntryId(), pickedId);

        // Stale query generation rejection.
        const quint64 gen = b.queryGeneration();
        QVERIFY(!b.applyQueryIfCurrent(QStringLiteral("stale"), gen - 1));
        QCOMPARE(b.query(), QStringLiteral("beta win"));

        // Unavailable Hyprland reports clear empty message while keeping apps usable.
        b.hyprland()->setAvailable(false, QStringLiteral("socket missing"));
        b.setQuery(QStringLiteral("zzzz-missing"));
        QCOMPARE(b.emptyMessage(), QStringLiteral("Window search unavailable"));
        b.setQuery(QStringLiteral("alpha"));
        QVERIFY(b.resultCount() >= 1);

        // Stale-target activation race: target disappears between render and activate (never auto-launches).
        b.hyprland()->setAvailable(true);
        b.hyprland()->setSnapshot({makeWin(QStringLiteral("0x999"), QStringLiteral("alpha"), QStringLiteral("Ephemeral"), 1)},
                                  QStringLiteral("0x999"));
        b.setQuery(QStringLiteral("ephemeral"));
        QCOMPARE(b.selectedEntryId(), QStringLiteral("window:0x999"));
        // Verify focusing a vanished window address fails safely without launching an app.
        QVERIFY(!b.hyprland()->focusWindow(QStringLiteral("0xdead")));
        QCOMPARE(b.launchedAppCount(), 0);
    }

    void iconUrlResolution() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString iconDir = dir.path() + QStringLiteral("/icons/hicolor/48x48/apps");
        QVERIFY(QDir().mkpath(iconDir));
        const QString pngPath = iconDir + QStringLiteral("/demo-app.png");
        QFile f(pngPath);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("png");
        f.close();

        const QByteArray prevDataHome = qgetenv("XDG_DATA_HOME");
        qputenv("XDG_DATA_HOME", dir.path().toUtf8());

        QVector<DesktopApp> apps;
        DesktopApp themed;
        themed.id = QStringLiteral("demo-app");
        themed.icon = QStringLiteral("demo-app");
        apps.push_back(themed);

        DesktopApp absolute;
        absolute.id = QStringLiteral("abs-app");
        absolute.icon = pngPath;
        apps.push_back(absolute);

        DesktopApp missing;
        missing.id = QStringLiteral("missing-app");
        missing.icon = QStringLiteral("no-such-icon-xyz-9999");
        apps.push_back(missing);

        DesktopApps::resolveIconUrls(apps);

        if (prevDataHome.isEmpty())
            qunsetenv("XDG_DATA_HOME");
        else
            qputenv("XDG_DATA_HOME", prevDataHome);

        QCOMPARE(apps.at(0).iconUrl, QUrl::fromLocalFile(pngPath).toString());
        QCOMPARE(apps.at(1).iconUrl, QUrl::fromLocalFile(pngPath).toString());
        QVERIFY(apps.at(2).iconUrl.isEmpty());
    }

    void launchAppUsesHomeCwdWhenPathEmptyOrRelativeAndHonorsValidPath() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString homeDir = dir.filePath(QStringLiteral("home"));
        const QString notesDir = homeDir + QStringLiteral("/notes");
        const QString launcherCwd = dir.filePath(QStringLiteral("launcher-cwd"));
        const QString relativeSubdir = launcherCwd + QStringLiteral("/subdir");
        const QString explicitDir = dir.filePath(QStringLiteral("explicit-dir"));
        const QString binDir = dir.filePath(QStringLiteral("bin"));
        QVERIFY(QDir().mkpath(notesDir));
        QVERIFY(QDir().mkpath(relativeSubdir));
        QVERIFY(QDir().mkpath(explicitDir));
        QVERIFY(QDir().mkpath(binDir));

        const QString appScript = binDir + QStringLiteral("/capture-cwd.sh");
        writeTextFile(appScript,
                      "#!/usr/bin/env sh\n"
                      "printf '%s\\n' \"$PWD\" > \"$CAPTURE_OUT\"\n");
        QVERIFY(QFile::setPermissions(appScript,
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

        const QString termScript = binDir + QStringLiteral("/xdg-terminal-exec");
        writeTextFile(termScript,
                      "#!/usr/bin/env sh\n"
                      "printf '%s\\n' \"$PWD\" > \"$CAPTURE_TERM_OUT\"\n"
                      "printf '%s\\n' \"$@\" >> \"$CAPTURE_TERM_OUT\"\n");
        QVERIFY(QFile::setPermissions(termScript,
                                      QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));

        const QString prevCwd = QDir::currentPath();
        const bool hadHome = qEnvironmentVariableIsSet("HOME");
        const QByteArray prevHome = qgetenv("HOME");
        const bool hadPath = qEnvironmentVariableIsSet("PATH");
        const QByteArray prevPath = qgetenv("PATH");
        const bool hadCap = qEnvironmentVariableIsSet("CAPTURE_OUT");
        const QByteArray prevCap = qgetenv("CAPTURE_OUT");
        const bool hadTermCap = qEnvironmentVariableIsSet("CAPTURE_TERM_OUT");
        const QByteArray prevTermCap = qgetenv("CAPTURE_TERM_OUT");

        auto restore = qScopeGuard([&]() {
            QDir::setCurrent(prevCwd);
            if (hadHome) qputenv("HOME", prevHome); else qunsetenv("HOME");
            if (hadPath) qputenv("PATH", prevPath); else qunsetenv("PATH");
            if (hadCap) qputenv("CAPTURE_OUT", prevCap); else qunsetenv("CAPTURE_OUT");
            if (hadTermCap) qputenv("CAPTURE_TERM_OUT", prevTermCap); else qunsetenv("CAPTURE_TERM_OUT");
        });

        QVERIFY(QDir::setCurrent(launcherCwd));
        qputenv("HOME", homeDir.toUtf8());
        qputenv("PATH", (binDir + QLatin1Char(':') + QString::fromLocal8Bit(prevPath)).toUtf8());

        auto readTrimmed = [](const QString &path) -> QString {
            QFile f(path);
            if (!f.open(QIODevice::ReadOnly))
                return {};
            return QString::fromUtf8(f.readAll()).trimmed();
        };

        auto runAppAndRead = [&](const DesktopApp &app, const QString &outFile, bool isTerminal) -> QString {
            QFile::remove(outFile);
            qputenv(isTerminal ? "CAPTURE_TERM_OUT" : "CAPTURE_OUT", outFile.toUtf8());
            QString err;
            if (!DesktopApps::launchApp(app, &err)) {
                qWarning("launchApp failed: %s", qPrintable(err));
                return {};
            }
            const bool ready = QTest::qWaitFor([&]() {
                return QFileInfo::exists(outFile) && QFileInfo(outFile).size() > 0;
            }, 3000);
            if (!ready)
                return {};
            return readTrimmed(outFile);
        };

        // 1. Empty Path= launches in HOME, not the launcher daemon cwd.
        DesktopApp emptyPath = makeApp(QStringLiteral("empty"), QStringLiteral("Empty"), QStringLiteral("empty"), appScript);
        QCOMPARE(runAppAndRead(emptyPath, dir.filePath(QStringLiteral("out1")), false),
                 QFileInfo(homeDir).canonicalFilePath());

        // 2. Relative Path= must not resolve against the launcher daemon cwd.
        DesktopApp relPath = emptyPath;
        relPath.workingPath = QStringLiteral("subdir");
        QCOMPARE(runAppAndRead(relPath, dir.filePath(QStringLiteral("out2")), false),
                 QFileInfo(homeDir).canonicalFilePath());

        // 3. ~/ Path= expands against HOME.
        DesktopApp tildePath = emptyPath;
        tildePath.workingPath = QStringLiteral("~/notes");
        QCOMPARE(runAppAndRead(tildePath, dir.filePath(QStringLiteral("out3")), false),
                 QFileInfo(notesDir).canonicalFilePath());

        // 4. Missing absolute Path= falls back to HOME.
        DesktopApp missingPath = emptyPath;
        missingPath.workingPath = dir.filePath(QStringLiteral("does-not-exist"));
        QCOMPARE(runAppAndRead(missingPath, dir.filePath(QStringLiteral("out4")), false),
                 QFileInfo(homeDir).canonicalFilePath());

        // 5. Valid absolute Path= is honored.
        DesktopApp validPath = emptyPath;
        validPath.workingPath = explicitDir;
        QCOMPARE(runAppAndRead(validPath, dir.filePath(QStringLiteral("out5")), false),
                 QFileInfo(explicitDir).canonicalFilePath());

        // 6. Terminal=true entry without Path= launches terminal in HOME with program + args.
        DesktopApp termApp = makeApp(QStringLiteral("term"), QStringLiteral("Term"), QStringLiteral("term"), QStringLiteral("demo-cli"));
        termApp.terminal = true;
        termApp.args = {QStringLiteral("--flag")};
        const QString termOut = runAppAndRead(termApp, dir.filePath(QStringLiteral("out-term")), true);
        const QStringList lines = termOut.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        QVERIFY2(lines.size() == 3, qPrintable(termOut));
        QCOMPARE(lines.at(0), QFileInfo(homeDir).canonicalFilePath());
        QCOMPARE(lines.at(1), QStringLiteral("demo-cli"));
        QCOMPARE(lines.at(2), QStringLiteral("--flag"));
    }

    void trayIconMenuPixmapAndSignals() {
        const TrayIconPixmap px = TrayIcon::buildIconPixmap(24);
        QCOMPARE(px.width, 24);
        QCOMPARE(px.height, 24);
        QCOMPARE(px.data.size(), 24 * 24 * 4);
        bool hasVisiblePixel = false;
        for (int i = 0; i < px.data.size(); i += 4) {
            if (static_cast<unsigned char>(px.data.at(i)) > 0) {
                hasVisiblePixel = true;
                break;
            }
        }
        QVERIFY(hasVisiblePixel);

        TrayIcon tray;
        QCOMPARE(tray.toggleLabel(), QStringLiteral("Open Launcher"));
        const DbusMenuLayoutItem root = tray.buildMenuLayout(TrayIcon::RootId, -1);
        QCOMPARE(root.id, static_cast<int>(TrayIcon::RootId));
        QCOMPARE(root.children.size(), 6);
        QCOMPARE(tray.itemProperties(TrayIcon::SettingsId).value(QStringLiteral("label")).toString(),
                 QStringLiteral("Settings"));
        QCOMPARE(tray.itemProperties(TrayIcon::RefreshId).value(QStringLiteral("label")).toString(),
                 QStringLiteral("Refresh Index"));
        QCOMPARE(tray.itemProperties(TrayIcon::SeparatorId).value(QStringLiteral("type")).toString(),
                 QStringLiteral("separator"));
        QCOMPARE(tray.itemProperties(TrayIcon::RestartId).value(QStringLiteral("label")).toString(),
                 QStringLiteral("Restart"));
        QCOMPARE(tray.itemProperties(TrayIcon::QuitId).value(QStringLiteral("label")).toString(),
                 QStringLiteral("Quit"));

        const uint revBefore = tray.menuRevision();
        tray.setPanelVisible(true);
        QCOMPARE(tray.toggleLabel(), QStringLiteral("Hide Launcher"));
        QVERIFY(tray.menuRevision() > revBefore);

        QSignalSpy toggleSpy(&tray, &TrayIcon::toggleRequested);
        QSignalSpy settingsSpy(&tray, &TrayIcon::openSettingsRequested);
        QSignalSpy refreshSpy(&tray, &TrayIcon::refreshRequested);
        QSignalSpy restartSpy(&tray, &TrayIcon::restartRequested);
        QSignalSpy quitSpy(&tray, &TrayIcon::quitRequested);

        tray.triggerMenuItem(TrayIcon::ToggleId);
        tray.triggerMenuItem(TrayIcon::SettingsId);
        tray.triggerMenuItem(TrayIcon::RefreshId);
        tray.triggerMenuItem(TrayIcon::SeparatorId);
        tray.triggerMenuItem(TrayIcon::RestartId);
        tray.triggerMenuItem(TrayIcon::QuitId);

        QCOMPARE(toggleSpy.count(), 1);
        QCOMPARE(settingsSpy.count(), 1);
        QCOMPARE(refreshSpy.count(), 1);
        QCOMPARE(restartSpy.count(), 1);
        QCOMPARE(quitSpy.count(), 1);
    }
};

QTEST_MAIN(M1Tests)
#include "m1_tests.moc"

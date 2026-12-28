#include "backend.h"
#include "file_index.h"
#include "hyprland.h"
#include "omarchy_controls.h"
#include "theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMetaType>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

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

void collectTextValues(QQuickItem *item, QStringList *out) {
    if (!item)
        return;
    const QVariant value = item->property("text");
    if (value.isValid() && value.typeId() == QMetaType::QString && !value.toString().isEmpty())
        out->push_back(value.toString());
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        collectTextValues(child, out);
}

QStringList textValuesUnder(QObject *root) {
    QStringList out;
    auto *item = qobject_cast<QQuickItem *>(root);
    if (item)
        collectTextValues(item, &out);
    return out;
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

void configureLiveBackend(Backend &backend, const QString &dir, bool launchDisabled = true) {
    backend.hyprland()->setTestMode(true);
    backend.hyprland()->setSnapshot({}, {});
    backend.omarchyControls()->setStateForTest({false, false, 0, {}});
    backend.setLaunchDisabledForTest(launchDisabled);
    backend.setSyncBookmarksForTest(true);
    backend.setSettingsConfigPathForTest(dir + QStringLiteral("/settings.json"));
    backend.setWorktreeConfigPathForTest(dir + QStringLiteral("/worktrees.json"));
    backend.setUsageStatePathForTest(dir + QStringLiteral("/usage.json"));
    backend.setClipboardHistoryPathForTest(dir + QStringLiteral("/no-clipboard-history.json"));
}

OmarchyCommandSpec shutdownCommand() {
    OmarchyCommandSpec spec;
    spec.id = QStringLiteral("omarchy:shutdown");
    spec.title = QStringLiteral("Shut Down");
    spec.subtitle = QStringLiteral("Close apps and power off the computer");
    spec.verb = QStringLiteral("Confirm");
    spec.executableName = QStringLiteral("omarchy-system");
    spec.args = {QStringLiteral("shutdown")};
    spec.requiresConfirmation = true;
    spec.available = true;
    return spec;
}

} // namespace

class InteractionDesignTests : public QObject {
    Q_OBJECT

private slots:
    void heldEnterDoesNotConfirmDestructiveAction() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.omarchyControls()->setCommandsForTest({shutdownCommand()});

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        backend.setQuery(QStringLiteral("shutdown"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("omarchy:shutdown"));
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());

        QTest::keyClick(win, Qt::Key_Return);
        QTRY_VERIFY(backend.actionsOpen());
        auto *actionInput = win->findChild<QQuickItem *>(QStringLiteral("actionSearchInput"));
        QVERIFY(actionInput != nullptr);
        QTRY_VERIFY(actionInput->hasActiveFocus());

        // A held Enter repeats key presses without a release. None of the repeats
        // may activate the confirmation action.
        QKeyEvent repeatedReturn(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);
        QCoreApplication::sendEvent(win, &repeatedReturn);
        QCoreApplication::processEvents();
        QVERIFY(backend.actionsOpen());
        QVERIFY(backend.omarchyControls()->lastRunCommandId().isEmpty());

        // A fresh press after release is an explicit confirmation.
        QTest::keyClick(win, Qt::Key_Return);
        QCOMPARE(backend.omarchyControls()->lastRunCommandId(), QStringLiteral("omarchy:shutdown"));
        QCOMPARE(g_qmlWarnings, 0);
    }

    void destructiveConfirmationShowsConsequenceAndEscapeClearsBanner() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.omarchyControls()->setCommandsForTest({shutdownCommand()});

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.setQuery(QStringLiteral("shutdown"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("omarchy:shutdown"));
        backend.activate();
        QVERIFY(backend.actionsOpen());
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("actionMenuPopover")) != nullptr);
        auto *popover = win->findChild<QQuickItem *>(QStringLiteral("actionMenuPopover"));
        QTRY_VERIFY(popover->isVisible());
        QTRY_VERIFY(backend.actionCount() > 0);
        QTRY_VERIFY(textValuesUnder(popover).contains(QStringLiteral("Close apps and power off the computer")));

        auto *actionInput = win->findChild<QQuickItem *>(QStringLiteral("actionSearchInput"));
        QVERIFY(actionInput != nullptr);
        QTRY_VERIFY(actionInput->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!backend.actionsOpen());
        QVERIFY2(backend.statusBanner().isEmpty(), qPrintable(backend.statusBanner()));
        QVERIFY(backend.omarchyControls()->lastRunCommandId().isEmpty());
        QCOMPARE(g_qmlWarnings, 0);
    }

    void vanishingSelectedTargetClosesActionsAndExplains() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.hyprland()->setSnapshot(
            {makeWin(QStringLiteral("0x111"), QStringLiteral("alpha"), QStringLiteral("Alpha Win"), 1)},
            QStringLiteral("0x111"));

        DesktopApp alpha;
        alpha.id = QStringLiteral("alpha");
        alpha.name = QStringLiteral("Alpha");
        alpha.program = QStringLiteral("/bin/true");
        backend.setDesktopApps({alpha});

        backend.setQuery(QStringLiteral("alpha win"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("window:0x111"));
        backend.openActions();
        QVERIFY(backend.actionsOpen());

        // Background Hyprland refresh removes the selected window.
        backend.hyprland()->setSnapshot({}, {});
        QVERIFY(!backend.actionsOpen());
        QVERIFY2(backend.statusBanner().contains(QStringLiteral("no longer available")),
                 qPrintable(backend.statusBanner()));
    }

    void optionsPopoverDoesNotRunResultShortcuts() {
        Backend backend;
        backend.setQuery(QStringLiteral("chrome"));
        QVERIFY(!backend.triggerActionShortcut(QStringLiteral("I")));
        QVERIFY(backend.lastOutcome().isEmpty());

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend qmlBackend;
        qmlBackend.setQuery(QStringLiteral("chrome"));

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &qmlBackend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        auto *optionsButton = win->findChild<QQuickItem *>(QStringLiteral("optionsButton"));
        auto *optionsInput = win->findChild<QQuickItem *>(QStringLiteral("optionsSearchInput"));
        QVERIFY(optionsButton != nullptr);
        QVERIFY(optionsInput != nullptr);
        const QPointF center = optionsButton->mapToScene(
            QPointF(optionsButton->width() / 2.0, optionsButton->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        QTRY_VERIFY(win->property("optionsOpen").toBool());
        QTRY_VERIFY(optionsInput->hasActiveFocus());

        QTest::keyClick(win, Qt::Key_I, Qt::AltModifier);
        QCoreApplication::processEvents();
        QVERIFY(qmlBackend.lastOutcome().isEmpty());
        QVERIFY(win->property("optionsOpen").toBool());
        QVERIFY(!qmlBackend.actionsOpen());
        QCOMPARE(g_qmlWarnings, 0);
    }

    void settingsSaveFailureIsVisibleWhileSettingsStayOpen() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString blocked = dir.filePath(QStringLiteral("blocked-file"));
        writeFile(blocked, "not a directory");
        const QString invalidSettings = blocked + QStringLiteral("/settings.json");

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setSettingsConfigPathForTest(invalidSettings);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openSettings();
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsStatusNote")) != nullptr);
        auto *statusNote = win->findChild<QQuickItem *>(QStringLiteral("settingsStatusNote"));
        QTRY_VERIFY(!statusNote->isVisible());

        backend.setBookmarksEnabled(false);
        QVERIFY(!backend.settingsSaveError().isEmpty());
        QTRY_VERIFY(statusNote->isVisible());
        QCOMPARE(statusNote->property("message").toString(), backend.settingsSaveError());
        QVERIFY(statusNote->property("isError").toBool());
        QCOMPARE(g_qmlWarnings, 0);
    }

    void saveFailureRollsBackAddedRootsAndPaths() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString blocked = dir.filePath(QStringLiteral("blocked-file"));
        writeFile(blocked, "not a directory");
        const QString rootDir = dir.filePath(QStringLiteral("notes"));
        QVERIFY(QDir().mkpath(rootDir));

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setSettingsConfigPathForTest(blocked + QStringLiteral("/settings.json"));

        const QStringList rootsBefore = backend.effectiveFileRoots();
        const QStringList customBefore = backend.customBookmarkPaths();
        QVERIFY(!backend.addFileSearchRoot(rootDir));
        QVERIFY(!backend.settingsSaveError().isEmpty());
        QCOMPARE(backend.effectiveFileRoots(), rootsBefore);
        QVERIFY(!backend.addCustomBookmarkPath(rootDir));
        QCOMPARE(backend.customBookmarkPaths(), customBefore);
    }

    void failedOpenAndRevealActionsReportErrorsInsteadOfSuccess() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docs = dir.filePath(QStringLiteral("docs"));
        const QString note = docs + QStringLiteral("/note.txt");
        writeFile(note, "hello");

        // Make xdg-open unavailable while still using a real indexed file.
        const QString emptyBin = dir.filePath(QStringLiteral("empty-bin"));
        QVERIFY(QDir().mkpath(emptyBin));
        const bool hadPath = qEnvironmentVariableIsSet("PATH");
        const QByteArray prevPath = qgetenv("PATH");
        qputenv("PATH", emptyBin.toUtf8());
        auto restorePath = qScopeGuard([&]() {
            if (hadPath)
                qputenv("PATH", prevPath);
            else
                qunsetenv("PATH");
        });

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path(), false);
        backend.setFileIndexSnapshotForTest(FileIndex::build({dir.path()}));

        QSignalSpy dismissed(&backend, &Backend::dismissRequested);
        backend.setQuery(QStringLiteral("f note"));
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("file:%1").arg(note));
        backend.openActions();
        int openIdx = -1;
        const QVariantList openActions = backend.currentActions();
        for (int i = 0; i < openActions.size(); ++i) {
            if (openActions.at(i).toMap().value(QStringLiteral("id")).toString() == QStringLiteral("open-file"))
                openIdx = i;
        }
        QVERIFY(openIdx >= 0);
        backend.setActionSelectedIndex(openIdx);
        backend.activate();
        QVERIFY2(backend.lastOutcome().startsWith(QStringLiteral("error:")),
                 qPrintable(backend.lastOutcome()));
        QVERIFY(!backend.statusBanner().isEmpty());
        QCOMPARE(dismissed.count(), 0);

        // Revealing a file whose folder vanished must also fail, not claim success.
        backend.closeActions();
        QVERIFY(QDir(dir.path()).removeRecursively());
        backend.openActions();
        int revealIdx = -1;
        const QVariantList revealActions = backend.currentActions();
        for (int i = 0; i < revealActions.size(); ++i) {
            if (revealActions.at(i).toMap().value(QStringLiteral("id")).toString() == QStringLiteral("reveal"))
                revealIdx = i;
        }
        QVERIFY(revealIdx >= 0);
        backend.setActionSelectedIndex(revealIdx);
        backend.activate();
        QVERIFY2(backend.lastOutcome().startsWith(QStringLiteral("error:")),
                 qPrintable(backend.lastOutcome()));
        QVERIFY(!backend.statusBanner().isEmpty());
        QCOMPARE(dismissed.count(), 0);
    }
};

QTEST_MAIN(InteractionDesignTests)
#include "interaction_design_tests.moc"

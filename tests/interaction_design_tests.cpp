#include "backend.h"
#include "file_index.h"
#include "hyprland.h"
#include "icon_provider.h"
#include "omarchy_controls.h"
#include "theme.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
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

void collectVisualItems(QQuickItem *item, QVector<QQuickItem *> *out) {
    if (!item)
        return;
    out->push_back(item);
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        collectVisualItems(child, out);
}

QQuickItem *findDelegateByIndex(QQuickItem *root, const QString &objectName, int index) {
    QVector<QQuickItem *> items;
    collectVisualItems(root, &items);
    for (QQuickItem *item : items) {
        if (item->objectName() == objectName && item->property("index").toInt() == index)
            return item;
    }
    return nullptr;
}

QQuickItem *findSelectableOptionRow(QQuickItem *root, int excludeIndex) {
    QVector<QQuickItem *> items;
    collectVisualItems(root, &items);
    for (QQuickItem *item : items) {
        if (item->objectName() == QStringLiteral("optionRow") &&
            item->property("isSelectable").toBool() &&
            item->property("index").toInt() != excludeIndex) {
            return item;
        }
    }
    return nullptr;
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
    backend.hyprland()->setAvailable(true);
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
    void fileDragUsesPressedResultAndPreservesSearch() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString first = dir.filePath(QStringLiteral("dragtest-a.txt"));
        const QString second = dir.filePath(QStringLiteral("dragtest b #雪%.txt"));
        writeFile(first, "one");
        writeFile(second, "two");
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({dir.path()}));
        backend.setPanelVisible(true);

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        QMetaObject::invokeMethod(win, "focusSearch");
        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input);
        QSignalSpy drag(&backend, &Backend::fileDragRequested);
        QSignalSpy executed(&backend, &Backend::executed);
        QSignalSpy dismissed(&backend, &Backend::dismissRequested);
        backend.setQuery(QStringLiteral("f dragtest"));
        QTRY_COMPARE(backend.resultCount(), 2);
        const QString selected = backend.selectedEntryId();
        const QString path = selected == "file:" + first ? second : first;
        const QString id = "file:" + path;
        auto *list = win->findChild<QQuickItem *>(QStringLiteral("resultList"));
        QVERIFY(list);
        auto secondRow = [&]() -> QQuickItem * {
            QVector<QQuickItem *> items;
            collectVisualItems(list, &items);
            for (auto *item : items) {
                if (item->objectName() == QStringLiteral("resultRowSurface") &&
                    item->parentItem()->property("index").toInt() == 1)
                    return item;
            }
            return nullptr;
        };
        QTRY_VERIFY(secondRow());
        const QPoint pos = secondRow()->mapToScene(secondRow()->boundingRect().center()).toPoint();
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, pos);
        QTest::mouseMove(win, pos + QPoint(1, 1));
        QCOMPARE(drag.count(), 0);
        QTest::mouseMove(win, pos + QPoint(0, 32));
        QTRY_COMPARE(drag.count(), 1);
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, pos + QPoint(0, 32));
        QCOMPARE(drag.takeFirst().first().toUrl().toLocalFile(), path);
        QCOMPARE(backend.selectedEntryId(), selected);
        QCOMPARE(backend.query(), QStringLiteral("f dragtest"));
        QVERIFY(input->hasActiveFocus());
        QCOMPARE(executed.count(), 0);
        QCOMPARE(dismissed.count(), 0);

        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, pos);
        QCOMPARE(executed.count(), 1);
        QCOMPARE(backend.lastOutcome(), id + QStringLiteral(":open-file"));
        QCOMPARE(dismissed.count(), 1);

        const auto generation = backend.queryGeneration();
        backend.requestFileDrag(1, selected, generation);
        backend.requestFileDrag(1, id, generation);
        backend.cancelPendingFileDrag();
        backend.setQuery(QStringLiteral("dragtest"));
        backend.requestFileDrag(1, id, generation);
        const int index = backend.selectedEntryId() == "file:" + second ? 0 : 1;
        backend.requestFileDrag(index, "file:" + second, backend.queryGeneration());
        QTRY_COMPARE(drag.count(), 1);
        const QUrl url = drag.takeFirst().first().toUrl();
        QCOMPARE(QUrl::fromEncoded(url.toEncoded()).toLocalFile(), second);
        QVERIFY(QFile::remove(second));
        backend.requestFileDrag(index, "file:" + second, backend.queryGeneration());
        QTRY_VERIFY(backend.statusBanner().contains(QStringLiteral("unavailable")));
        QCOMPARE(drag.count(), 0);
    }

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
        installIconImageProvider(engine);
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
        installIconImageProvider(engine);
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
        installIconImageProvider(engine);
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

    void popoverHoverDoesNotStealKeyboardSelection() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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

        // Actions: hovering another row leaves keyboard selection unchanged.
        QTest::mouseMove(win, QPoint(5, 5));
        backend.setQuery(QStringLiteral("chrome"));
        QMetaObject::invokeMethod(win, "focusSearch");
        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(backend.actionsOpen());
        QTRY_VERIFY(backend.actionCount() >= 2);
        QCOMPARE(backend.actionSelectedIndex(), 0);
        auto *actionList = win->findChild<QQuickItem *>(QStringLiteral("actionList"));
        QVERIFY(actionList != nullptr);
        QQuickItem *actionRow = findDelegateByIndex(actionList, QStringLiteral("actionRow"), 1);
        QVERIFY(actionRow != nullptr);
        const QPointF actionPoint = actionRow->mapToScene(
            QPointF(actionRow->width() / 2.0, actionRow->height() / 2.0));
        QTest::mouseMove(win, actionPoint.toPoint());
        QCoreApplication::processEvents();
        QCOMPARE(backend.actionSelectedIndex(), 0);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!backend.actionsOpen());

        // Options: hovering a selectable row leaves optionsSelected unchanged.
        QTest::mouseMove(win, QPoint(5, 5));
        auto *optionsButton = win->findChild<QQuickItem *>(QStringLiteral("optionsButton"));
        QVERIFY(optionsButton != nullptr);
        const QPointF optionsPoint = optionsButton->mapToScene(
            QPointF(optionsButton->width() / 2.0, optionsButton->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, optionsPoint.toPoint());
        QTRY_VERIFY(win->property("optionsOpen").toBool());
        const int optionBefore = win->property("optionsSelected").toInt();
        QQuickItem *optionRow = findSelectableOptionRow(win->contentItem(), optionBefore);
        QVERIFY(optionRow != nullptr);
        const QPointF optionPoint = optionRow->mapToScene(
            QPointF(optionRow->width() / 2.0, optionRow->height() / 2.0));
        QTest::mouseMove(win, optionPoint.toPoint());
        QCoreApplication::processEvents();
        QCOMPARE(win->property("optionsSelected").toInt(), optionBefore);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("optionsOpen").toBool());

        // Emoji category popover: hovering another category keeps selection.
        QTest::mouseMove(win, QPoint(5, 5));
        backend.setQuery(QStringLiteral("em "));
        QTRY_VERIFY(backend.emojiMode());
        auto *categoryButton = win->findChild<QQuickItem *>(QStringLiteral("emojiCategoryButton"));
        QVERIFY(categoryButton != nullptr);
        QCOMPARE(categoryButton->height(), 30.0);
        QCOMPARE(categoryButton->property("radius").toReal(), 9.0);
        QCOMPARE(categoryButton->property("color").value<QColor>(), theme.uiControlSurface());
        auto *categoryGlyph = categoryButton->findChild<QQuickItem *>(QStringLiteral("emojiCategoryGlyph"));
        QVERIFY(categoryGlyph != nullptr);
        QCOMPARE(categoryGlyph->property("text").toString(), QStringLiteral("😊"));
        const QPointF categoryPoint = categoryButton->mapToScene(
            QPointF(categoryButton->width() / 2.0, categoryButton->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, categoryPoint.toPoint());
        QTRY_VERIFY(win->property("emojiMenuOpen").toBool());
        QCOMPARE(categoryButton->property("color").value<QColor>(), theme.uiControlHover());
        QTRY_VERIFY(win->property("emojiMenuSelected").toInt() == 0);
        QQuickItem *categoryRow = findDelegateByIndex(win->contentItem(), QStringLiteral("emojiCategoryRow"), 1);
        QVERIFY(categoryRow != nullptr);
        const QPointF catRowPoint = categoryRow->mapToScene(
            QPointF(categoryRow->width() / 2.0, categoryRow->height() / 2.0));
        QTest::mouseMove(win, catRowPoint.toPoint());
        QCoreApplication::processEvents();
        QCOMPARE(win->property("emojiMenuSelected").toInt(), 0);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void popoverKeyboardNavigationKeepsSelectionVisible() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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

        // Emoji categories: Down/Ctrl+P/Tab/Shift+Tab move selection and keep it in view.
        QTest::mouseMove(win, QPoint(5, 5));
        backend.setQuery(QStringLiteral("em "));
        QTRY_VERIFY(backend.emojiMode());
        auto *categoryButton = win->findChild<QQuickItem *>(QStringLiteral("emojiCategoryButton"));
        QVERIFY(categoryButton != nullptr);
        QCOMPARE(categoryButton->height(), 30.0);
        QCOMPARE(categoryButton->property("radius").toReal(), 9.0);
        QCOMPARE(categoryButton->property("color").value<QColor>(), theme.uiControlSurface());
        auto *categoryGlyph = categoryButton->findChild<QQuickItem *>(QStringLiteral("emojiCategoryGlyph"));
        QVERIFY(categoryGlyph != nullptr);
        QCOMPARE(categoryGlyph->property("text").toString(), QStringLiteral("😊"));
        const QPointF categoryPoint = categoryButton->mapToScene(
            QPointF(categoryButton->width() / 2.0, categoryButton->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, categoryPoint.toPoint());
        QTRY_VERIFY(win->property("emojiMenuOpen").toBool());
        QCOMPARE(categoryButton->property("color").value<QColor>(), theme.uiControlHover());
        auto *emojiMenuInput = win->findChild<QQuickItem *>(QStringLiteral("emojiMenuSearchInput"));
        QVERIFY(emojiMenuInput != nullptr);
        QTRY_VERIFY(emojiMenuInput->hasActiveFocus());
        auto *emojiMenuList = win->findChild<QQuickItem *>(QStringLiteral("emojiMenuList"));
        QVERIFY(emojiMenuList != nullptr);
        auto *popover = win->findChild<QQuickItem *>(QStringLiteral("emojiMenuPopover"));
        QVERIFY(popover != nullptr);
        QCOMPARE(popover->property("color").value<QColor>().alpha(), 255);
        auto *seventh = findDelegateByIndex(win->contentItem(), QStringLiteral("emojiCategoryRow"), 6);
        QVERIFY(seventh != nullptr);
        QCOMPARE(seventh->y() + seventh->height(), emojiMenuList->height());
        for (int i = 0; i < 7; ++i)
            QTest::keyClick(win, Qt::Key_Down);
        QTRY_COMPARE(win->property("emojiMenuSelected").toInt(), 7);
        QTRY_VERIFY(emojiMenuList->property("contentY").toReal() > 0.0);
        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(win->property("emojiMenuSelected").toInt(), 6);
        QTest::keyClick(win, Qt::Key_Tab);
        QTRY_COMPARE(win->property("emojiMenuSelected").toInt(), 7);
        QTest::keyClick(win, Qt::Key_Backtab);
        QTRY_COMPARE(win->property("emojiMenuSelected").toInt(), 6);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("emojiMenuOpen").toBool());

        // Options: Tab and Ctrl+P move through selectable rows.
        QTest::mouseMove(win, QPoint(5, 5));
        auto *optionsButton = win->findChild<QQuickItem *>(QStringLiteral("optionsButton"));
        QVERIFY(optionsButton != nullptr);
        const QPointF optionsPoint = optionsButton->mapToScene(
            QPointF(optionsButton->width() / 2.0, optionsButton->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, optionsPoint.toPoint());
        QTRY_VERIFY(win->property("optionsOpen").toBool());
        auto *optionsInput = win->findChild<QQuickItem *>(QStringLiteral("optionsSearchInput"));
        QTRY_VERIFY(optionsInput->hasActiveFocus());
        const int optionStart = win->property("optionsSelected").toInt();
        QTest::keyClick(win, Qt::Key_Tab);
        QTRY_VERIFY(win->property("optionsSelected").toInt() != optionStart);
        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(win->property("optionsSelected").toInt(), optionStart);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("optionsOpen").toBool());

        // Actions: Tab and Ctrl+P move through actions.
        backend.setQuery(QStringLiteral("chrome"));
        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(backend.actionsOpen());
        auto *actionInput = win->findChild<QQuickItem *>(QStringLiteral("actionSearchInput"));
        QTRY_VERIFY(actionInput->hasActiveFocus());
        QCOMPARE(backend.actionSelectedIndex(), 0);
        QTest::keyClick(win, Qt::Key_Tab);
        QTRY_COMPARE(backend.actionSelectedIndex(), 1);
        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier);
        QTRY_COMPARE(backend.actionSelectedIndex(), 0);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void searchEditingPreservesCaretSelectionAndEmojiNavigation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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

        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());

        // Paste replaces the active selection at the caret and normalizes newlines.
        backend.setQuery(QStringLiteral("atlas main"));
        QTRY_COMPARE(input->property("text").toString(), QStringLiteral("atlas main"));
        QVERIFY(QMetaObject::invokeMethod(input, "select", Q_ARG(int, 6), Q_ARG(int, 10)));
        QGuiApplication::clipboard()->setText(QStringLiteral("fix\nlogin"));
        QTest::keyClick(win, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(backend.query(), QStringLiteral("atlas fix login"));
        QTRY_COMPARE(input->property("cursorPosition").toInt(), 15);

        // Ctrl+Backspace deletes the word before the caret, not the end of the query.
        backend.setQuery(QStringLiteral("alpha beta gamma"));
        QTRY_COMPARE(input->property("text").toString(), QStringLiteral("alpha beta gamma"));
        input->setProperty("cursorPosition", 11);
        QTest::keyClick(win, Qt::Key_Backspace, Qt::ControlModifier);
        QTRY_COMPARE(backend.query(), QStringLiteral("alpha gamma"));
        QTRY_COMPARE(input->property("cursorPosition").toInt(), 6);

        // Emoji mode: Left/Right edit the caret inside the query and only move
        // the grid selection when the caret is already at the corresponding edge.
        backend.setQuery(QStringLiteral("em love"));
        QTRY_VERIFY(backend.emojiMode());
        QVERIFY(backend.resultCount() > 1);
        QTRY_COMPARE(input->property("text").toString(), QStringLiteral("love"));
        QVERIFY(QMetaObject::invokeMethod(input, "deselect"));
        const int gridBefore = backend.selectedIndex();
        input->setProperty("cursorPosition", 3);
        QVERIFY(QMetaObject::invokeMethod(input, "deselect"));
        QTest::keyClick(win, Qt::Key_Left);
        QCOMPARE(input->property("cursorPosition").toInt(), 2);
        QCOMPARE(backend.selectedIndex(), gridBefore);
        input->setProperty("cursorPosition", 0);
        QVERIFY(QMetaObject::invokeMethod(input, "deselect"));
        QTest::keyClick(win, Qt::Key_Left);
        QVERIFY(backend.selectedIndex() != gridBefore);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void modeChipAndSettingsFocusInitial() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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

        backend.setQuery(QStringLiteral("em rocket"));
        QTRY_VERIFY(backend.emojiMode());
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("modeChip")) == nullptr);

        // Keyboard access to the emoji category picker in emoji mode.
        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Down, Qt::AltModifier);
        QTRY_VERIFY(win->property("emojiMenuOpen").toBool());
        auto *emojiMenuInput = win->findChild<QQuickItem *>(QStringLiteral("emojiMenuSearchInput"));
        QVERIFY(emojiMenuInput != nullptr);
        QTRY_VERIFY(emojiMenuInput->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("emojiMenuOpen").toBool());

        backend.setQuery(QString());
        QTRY_VERIFY(!backend.emojiMode());
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("modeChip")) == nullptr);

        auto *optionsButton = win->findChild<QQuickItem *>(QStringLiteral("optionsButton"));
        QVERIFY(optionsButton != nullptr);
        QVERIFY(optionsButton->property("activeFocusOnTab").toBool());

        backend.openSettings();
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) != nullptr);
        QTRY_VERIFY(win->activeFocusItem() != nullptr);
        QTRY_COMPARE(win->activeFocusItem()->objectName(), QStringLiteral("settingsSearchInput"));
        QCOMPARE(g_qmlWarnings, 0);
    }

    void clipboardLoadsAsynchronouslyAndCancelsOnHide() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString clipPath = dir.filePath(QStringLiteral("clipboard-history.json"));
        writeFile(clipPath,
                  R"([{"type":"text","text":"hello clipboard world"},{"type":"text","text":"second entry"}])");

        Backend backend;
        backend.setClipboardHistoryPathForTest(clipPath);
        backend.setClipboardEnabled(true);
        backend.setQuery(QStringLiteral("cb hello"));
        QVERIFY(backend.clipboardMode());
        QVERIFY(backend.clipboardLoading());
        QCOMPARE(backend.resultCount(), 0);
        QVERIFY(backend.emptyMessage().contains(QStringLiteral("Loading")));
        QTRY_VERIFY(!backend.clipboardLoading());
        QTRY_COMPARE(backend.resultCount(), 1);
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("hello clipboard world"));

        // Hiding or locking clears pending requests so a late reply cannot repopulate state.
        backend.clearSensitiveCaches();
        backend.setQuery(QStringLiteral("cb hello"));
        QVERIFY(backend.clipboardLoading());
        backend.clearSensitiveCaches();
        QVERIFY(!backend.clipboardLoading());
        QVERIFY(!backend.clipboardMode());
        QTest::qWait(80);
        QCoreApplication::processEvents();
        QVERIFY(!backend.clipboardMode());
        QVERIFY(backend.query().isEmpty());
    }

    void disabledSourcePrefixesExplainAndOpenSettings() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileSearchEnabled(false);
        backend.setEmojiEnabled(false);
        backend.setBookmarksEnabled(false);
        QVERIFY(!backend.fileSearchEnabled());
        QVERIFY(!backend.emojiEnabled());
        QVERIFY(!backend.bookmarksEnabled());

        backend.setQuery(QStringLiteral("f report"));
        QVERIFY(backend.fileMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("File search is off"));
        backend.activate();
        QVERIFY(backend.settingsOpen());
        QVERIFY(!backend.fileSearchEnabled());
        backend.closeSettings();

        backend.setQuery(QStringLiteral("em rocket"));
        QVERIFY(backend.emojiMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Emoji picker is off"));
        backend.activate();
        QVERIFY(backend.settingsOpen());
        QVERIFY(!backend.emojiEnabled());
        backend.closeSettings();

        backend.setQuery(QStringLiteral("br qt"));
        QVERIFY(backend.bookmarkMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Bookmark search is off"));
        backend.activate();
        QVERIFY(backend.settingsOpen());
        QVERIFY(!backend.bookmarksEnabled());
    }

    void disabledSourcesKeepListAndCompactLayout() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileSearchEnabled(false);
        backend.setEmojiEnabled(false);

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

        auto *previewBar = win->findChild<QQuickItem *>(QStringLiteral("previewToggleBar"));
        auto *resultList = win->findChild<QQuickItem *>(QStringLiteral("resultList"));
        auto *emojiGrid = win->findChild<QQuickItem *>(QStringLiteral("emojiGrid"));
        auto *emojiCategoryBar = win->findChild<QQuickItem *>(QStringLiteral("emojiCategoryBar"));
        auto *emojiLabel = win->findChild<QQuickItem *>(QStringLiteral("emojiPreviewLabel"));
        QVERIFY(previewBar != nullptr);
        QVERIFY(resultList != nullptr);
        QVERIFY(emojiGrid != nullptr);
        QVERIFY(emojiCategoryBar != nullptr);
        QVERIFY(emojiLabel != nullptr);
        QVERIFY(!previewBar->isVisible());
        QVERIFY(!emojiGrid->isVisible());

        // A disabled file mode shows its normal list row and never expands the preview pane,
        // even on a display wide enough to fit the pane.
        win->setProperty("forcePreviewPane", true);
        backend.setQuery(QStringLiteral("f report"));
        QVERIFY(backend.fileMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("File search is off"));
        QTRY_VERIFY(resultList->isVisible());
        QTRY_VERIFY(!previewBar->isVisible());
        QVERIFY(!win->property("previewPaneVisible").toBool());
        QCOMPARE(win->width(), 750);
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);

        // Disabled emoji mode stays in the ordinary result list without the emoji grid,
        // category selector, or keyboard category picker.
        backend.setQuery(QStringLiteral("em rocket"));
        QVERIFY(backend.emojiMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Emoji picker is off"));
        QTRY_VERIFY(resultList->isVisible());
        QTRY_VERIFY(!emojiGrid->isVisible());
        QTRY_VERIFY(!emojiCategoryBar->isVisible());
        QTRY_VERIFY(!emojiLabel->isVisible());
        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Down, Qt::AltModifier);
        QCoreApplication::processEvents();
        QVERIFY(!win->property("emojiMenuOpen").toBool());

        QCOMPARE(g_qmlWarnings, 0);
    }

    void copyActionsKeepPaletteOpenWithVisibleFeedback() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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

        QSignalSpy dismissed(&backend, &Backend::dismissRequested);
        backend.setQuery(QStringLiteral("12*84"));
        QVERIFY(backend.resultCount() >= 1);
        QCOMPARE(backend.selectedEntryKind(), QStringLiteral("CALC"));
        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_COMPARE(backend.lastOutcome(), QStringLiteral("calc:copy-result"));
        QCOMPARE(dismissed.count(), 0);
        QTRY_COMPARE(win->property("hudMessage").toString(), QStringLiteral("Copied result"));
        auto *pill = win->findChild<QQuickItem *>(QStringLiteral("statusPill"));
        QVERIFY(pill != nullptr);
        QTRY_VERIFY(pill->isVisible());
        QCOMPARE(g_qmlWarnings, 0);
    }

    void settingsApplyNoteExpires() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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
        auto *statusNote = win->findChild<QQuickItem *>(QStringLiteral("settingsStatusNote"));
        QVERIFY(statusNote != nullptr);
        settingsView->setProperty("systemApplyNote", QStringLiteral("Defaults restored"));
        QTRY_VERIFY(statusNote->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!statusNote->isVisible(), 4000);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void emojiHoverTooltipAppearsAfterDelayAndCancels() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend;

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

        backend.setQuery(QStringLiteral("em "));
        QTRY_VERIFY(backend.emojiMode());
        auto *grid = win->findChild<QQuickItem *>(QStringLiteral("emojiGrid"));
        auto *tooltip = win->findChild<QQuickItem *>(QStringLiteral("emojiHoverTooltip"));
        auto *tooltipText = win->findChild<QQuickItem *>(QStringLiteral("emojiHoverTooltipText"));
        auto *timer = win->findChild<QObject *>(QStringLiteral("emojiTooltipTimer"));
        QVERIFY(grid != nullptr);
        QVERIFY(tooltip != nullptr);
        QVERIFY(tooltipText != nullptr);
        QVERIFY(timer != nullptr);
        QCOMPARE(timer->property("interval").toInt(), 500);
        QCOMPARE(tooltip->property("color").value<QColor>().alpha(), 255);
        QTRY_VERIFY(grid->isVisible() && grid->width() > 0 && grid->height() > 0);

        // Hover row 2, col 3 so the tooltip has room to sit above the tile.
        const qreal cellW = grid->width() / backend.emojiGridColumns();
        const QPointF cellCenter(cellW * 3.5, 20 + cellW * 1.5);
        const QPoint hoverPt = grid->mapToScene(cellCenter).toPoint();
        QTest::mouseMove(win, hoverPt);
        QTRY_VERIFY(grid->property("hoveredIndex").toInt() == backend.emojiGridColumns() + 3);
        QVERIFY(!tooltip->isVisible());

        // Tooltip appears after ~500 ms with the hovered emoji's label, above the tile.
        QTRY_VERIFY_WITH_TIMEOUT(tooltip->isVisible(), 1200);
        const QString expectedLabel =
            backend.results().at(backend.emojiGridColumns() + 3).toMap().value(QStringLiteral("title")).toString();
        QCOMPARE(tooltipText->property("text").toString(), expectedLabel);
        QVERIFY(tooltip->y() + tooltip->height() < hoverPt.y());

        // Scrolling hides the tooltip immediately.
        grid->setProperty("contentY", 24.0);
        QTRY_VERIFY(!tooltip->isVisible());

        // Hovering row 1 (near the header) flips the tooltip below the tile.
        grid->setProperty("contentY", 0.0);
        QTRY_VERIFY(grid->property("atYBeginning").toBool());
        const QPoint topRowPt = grid->mapToScene(QPointF(cellW * 1.5, 20 + cellW * 0.5)).toPoint();
        QTest::mouseMove(win, topRowPt);
        QTRY_VERIFY_WITH_TIMEOUT(tooltip->isVisible(), 1200);
        QVERIFY(tooltip->y() > topRowPt.y());

        // Moving away hides the tooltip immediately.
        QTest::mouseMove(win, QPoint(5, 5));
        QTRY_VERIFY(!tooltip->isVisible());
        QCOMPARE(g_qmlWarnings, 0);
    }
};

QTEST_MAIN(InteractionDesignTests)
#include "interaction_design_tests.moc"

#include "backend.h"
#include "icon_provider.h"
#include "settings_store.h"
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMetaType>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSet>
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

QStringList textValuesUnder(QObject *root) {
    QStringList out;
    if (!root)
        return out;
    const auto items = root->findChildren<QQuickItem *>();
    for (QQuickItem *item : items) {
        const QVariant value = item->property("text");
        if (value.isValid() && value.typeId() == QMetaType::QString && !value.toString().isEmpty())
            out.push_back(value.toString());
    }
    return out;
}

QStringList themeIds(const Theme &theme) {
    QStringList ids;
    const QVariantList options = theme.availableThemes();
    for (const QVariant &v : options)
        ids.push_back(v.toMap().value(QStringLiteral("id")).toString());
    return ids;
}

} // namespace

class PolishTests : public QObject {
    Q_OBJECT

private slots:
    void qmlAutoRadiusDiagnosticsAndSettingsPolish() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        theme.setRadiusForPreview(4);
        QCOMPARE(theme.radiusOverride(), -1);
        QCOMPARE(theme.radius(), 4);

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

        // Auto radius follows the effective Theme radius (Hyprland/preview), not a hard-coded 12.
        QCOMPARE(win->property("cardRadius").toInt(), 4);

        // Result scroll thumb follows the ListView's top margin instead of sitting 6px too high.
        win->setHeight(320);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("resultList")) != nullptr);
        auto *resultList = win->findChild<QQuickItem *>(QStringLiteral("resultList"));
        auto *scrollThumb = win->findChild<QQuickItem *>(QStringLiteral("resultScrollThumb"));
        QVERIFY(scrollThumb != nullptr);
        QTRY_VERIFY(resultList->property("contentHeight").toReal() > resultList->height() + 2.0);
        QTRY_VERIFY(scrollThumb->isVisible());
        QTRY_COMPARE(scrollThumb->y(), resultList->y() + 6.0);
        // The minimum-length result thumb must stay inside the viewport track
        // at the bottom of a long list instead of extending into the footer.
        win->setHeight(160);
        const qreal expectedListHeight = win->height() - win->property("headerExtent").toReal()
                - win->property("footerReservedHeight").toReal() - 4.0;
        QTRY_COMPARE(resultList->height(), expectedListHeight);
        const qreal resultListHeight = resultList->height();
        const qreal resultContentHeight = resultList->property("contentHeight").toReal();
        QVERIFY(resultListHeight / resultContentHeight * (resultListHeight - 12.0) < 28.0);
        const qreal resultMaxY = resultContentHeight - resultListHeight;
        QVERIFY(resultMaxY > 0.0);
        resultList->setProperty("contentY", resultMaxY);
        QTRY_VERIFY(qAbs(resultList->property("contentY").toReal() - resultMaxY) < 0.5);
        QTRY_COMPARE(scrollThumb->height(), 28.0);
        QVERIFY2(scrollThumb->y() + scrollThumb->height()
                         <= resultList->y() + resultListHeight - 6.0 + 0.01,
                 "result scroll thumb must not spill into the footer strip");
        QVERIFY(scrollThumb->y() >= resultList->y() + 6.0 - 0.01);
        resultList->setProperty("contentY", 0.0);
        win->setHeight(520);

        backend.openSettings();
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsView")) != nullptr);
        auto *settingsView = win->findChild<QQuickItem *>(QStringLiteral("settingsView"));
        QTRY_COMPARE(settingsView->property("cardRadius").toInt(), 4);

        // The settings scroll thumb maps its track the same way and never leaves the pane.
        settingsView->setProperty("activeTab", 4);
        auto *paneScroll = win->findChild<QQuickItem *>(QStringLiteral("settingsScrollPane"));
        auto *settingsThumb = win->findChild<QQuickItem *>(QStringLiteral("settingsScrollThumb"));
        QVERIFY(paneScroll != nullptr);
        QVERIFY(settingsThumb != nullptr);
        QTRY_VERIFY(paneScroll->property("contentHeight").toReal() > paneScroll->height() + 2.0);
        QTRY_VERIFY(settingsThumb->isVisible());
        const qreal paneMaxY = paneScroll->property("contentHeight").toReal() - paneScroll->height();
        paneScroll->setProperty("contentY", paneMaxY);
        QTRY_VERIFY(qAbs(paneScroll->property("contentY").toReal() - paneMaxY) < 0.5);
        QVERIFY(settingsThumb->y() >= paneScroll->y() + 4.0 - 0.01);
        QVERIFY2(settingsThumb->y() + settingsThumb->height()
                         <= paneScroll->y() + paneScroll->height() - 4.0 + 0.01,
                 "settings scroll thumb must stay inside the pane");
        paneScroll->setProperty("contentY", 0.0);
        settingsView->setProperty("activeTab", 0);

        auto hasDiagnosticRadius = [settingsView](int radius) {
            const QString needle = QStringLiteral("radius: %1px").arg(radius);
            const QStringList texts = textValuesUnder(settingsView);
            for (const QString &text : texts) {
                if (text.contains(needle))
                    return true;
            }
            return false;
        };
        QTRY_VERIFY(hasDiagnosticRadius(4));

        theme.setRadiusOverride(8);
        QTRY_COMPARE(win->property("cardRadius").toInt(), 8);
        QTRY_COMPARE(settingsView->property("cardRadius").toInt(), 8);
        QTRY_VERIFY(hasDiagnosticRadius(8));

        theme.setRadiusOverride(0);
        QTRY_COMPARE(win->property("cardRadius").toInt(), 0);
        QTRY_COMPARE(settingsView->property("cardRadius").toInt(), 0);
        QTRY_VERIFY(hasDiagnosticRadius(0));

        // Invalid bookmark prefix input must normalize back to the stored backend value.
        auto *prefixInput = win->findChild<QQuickItem *>(QStringLiteral("bookmarkPrefixInput"));
        QVERIFY(prefixInput != nullptr);
        prefixInput->forceActiveFocus();
        QTRY_VERIFY(prefixInput->hasActiveFocus());
        prefixInput->setProperty("text", QStringLiteral("??"));
        QVERIFY(QMetaObject::invokeMethod(prefixInput, "editingFinished"));
        QTRY_COMPARE(prefixInput->property("text").toString(), QStringLiteral("br"));
        QCOMPARE(backend.bookmarkPrefix(), QStringLiteral("br"));

        // Conflicting prefix is rejected and explained in the fixed status note.
        prefixInput->setProperty("text", QStringLiteral("f"));
        QVERIFY(QMetaObject::invokeMethod(prefixInput, "editingFinished"));
        QTRY_COMPARE(prefixInput->property("text").toString(), QStringLiteral("br"));
        QCOMPARE(backend.bookmarkPrefix(), QStringLiteral("br"));
        QVERIFY2(backend.prefixError().contains(QStringLiteral("Files")),
                 qPrintable(backend.prefixError()));

        auto *statusNote = win->findChild<QQuickItem *>(QStringLiteral("settingsStatusNote"));
        QVERIFY(statusNote != nullptr);
        QTRY_VERIFY(statusNote->isVisible());
        QTRY_VERIFY(statusNote->property("message").toString().contains(QStringLiteral("Files")));

        // Valid prefix change clears the error and updates the input.
        prefixInput->setProperty("text", QStringLiteral("k"));
        QVERIFY(QMetaObject::invokeMethod(prefixInput, "editingFinished"));
        QTRY_COMPARE(backend.bookmarkPrefix(), QStringLiteral("k"));
        QTRY_COMPARE(prefixInput->property("text").toString(), QStringLiteral("k"));
        QVERIFY(backend.prefixError().isEmpty());
        QTRY_VERIFY(!statusNote->isVisible());

        // Confirmation notes live in the fixed overlay instead of the bottom of the scroll pane.
        settingsView->setProperty("systemApplyNote", QStringLiteral("Defaults restored"));
        QTRY_COMPARE(statusNote->property("message").toString(), QStringLiteral("Defaults restored"));
        QVERIFY(statusNote->isVisible());

        qInstallMessageHandler(g_prevHandler);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void themeTomlParserAndWatcherCoverage() {
        const auto parsed = Theme::parseColorsToml(
            "mode = dark # trailing comment\n"
            "background = #eff1f5 # light gray\n"
            "foreground = \"#123456\" # quoted\n"
            "accent = '#abcdef'\n"
            "border = #abc\n"
            "muted = #111111#no-space-comment\n");
        QCOMPARE(parsed.value(QStringLiteral("mode")).toString(), QStringLiteral("dark"));
        QCOMPARE(parsed.value(QStringLiteral("background")).toString(), QStringLiteral("#eff1f5"));
        QCOMPARE(parsed.value(QStringLiteral("foreground")).toString(), QStringLiteral("#123456"));
        QCOMPARE(parsed.value(QStringLiteral("accent")).toString(), QStringLiteral("#abcdef"));
        QCOMPARE(parsed.value(QStringLiteral("border")).toString(), QStringLiteral("#abc"));
        QCOMPARE(parsed.value(QStringLiteral("muted")).toString(), QStringLiteral("#111111"));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString themesDir = dir.filePath(QStringLiteral("themes"));
        const QString nordColors = themesDir + QStringLiteral("/nord/colors.toml");
        writeFile(nordColors,
                  "mode = \"dark\"\nbackground = #2e3440 # base\nforeground = #d8dee9\naccent = #88c0d0\n");

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSearchDirsForTest({themesDir});
        QVERIFY(themeIds(theme).contains(QStringLiteral("omarchy:nord")));

        theme.setThemeSelection(QStringLiteral("omarchy:nord"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("omarchy:nord"));
        QCOMPARE(theme.background().name(), QStringLiteral("#2e3440"));

        // Installed theme file edits reload live instead of only following the system theme.
        writeFile(nordColors,
                  "mode = \"dark\"\nbackground = #112233 # updated\nforeground = #d8dee9\naccent = #88c0d0\n");
        QTRY_COMPARE_WITH_TIMEOUT(theme.background().name(), QStringLiteral("#112233"), 2000);

        // Theme directory additions refresh the available theme list live.
        writeFile(themesDir + QStringLiteral("/solarized/colors.toml"),
                  "mode = \"light\"\nbackground = #fdf6e3\nforeground = #657b83\naccent = #268bd2\n");
        QTRY_VERIFY_WITH_TIMEOUT(themeIds(theme).contains(QStringLiteral("omarchy:solarized")), 2000);
    }

    void prefixCollisionValidationAndPersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cfgPath = dir.filePath(QStringLiteral("settings.json"));
        writeFile(cfgPath,
                  "{\n"
                  "  \"version\": 2,\n"
                  "  \"bookmarkPrefix\": \"f\",\n"
                  "  \"filePrefix\": \"f\",\n"
                  "  \"clipboardPrefix\": \"cb\",\n"
                  "  \"emojiPrefix\": \"em\",\n"
                  "  \"googleSearchPrefix\": \"gg\"\n"
                  "}\n");

        SettingsStore store(cfgPath);
        QVERIFY(store.load());
        QCOMPARE(store.settings().bookmarkPrefix, QStringLiteral("f"));
        QCOMPARE(store.settings().filePrefix, QStringLiteral("f2"));
        QCOMPARE(store.settings().clipboardPrefix, QStringLiteral("cb"));
        QCOMPARE(store.settings().emojiPrefix, QStringLiteral("em"));
        QCOMPARE(store.settings().googleSearchPrefix, QStringLiteral("gg"));
        const QSet<QString> loadedPrefixes = {
            store.settings().bookmarkPrefix,
            store.settings().filePrefix,
            store.settings().clipboardPrefix,
            store.settings().emojiPrefix,
            store.settings().googleSearchPrefix,
        };
        QCOMPARE(loadedPrefixes.size(), 5);

        LauncherSettings duplicate = LauncherSettings::defaults();
        duplicate.bookmarkPrefix = QStringLiteral("em");
        duplicate.emojiPrefix = QStringLiteral("em");
        store.setSettings(duplicate);
        QCOMPARE(store.settings().bookmarkPrefix, QStringLiteral("em"));
        QVERIFY(store.settings().emojiPrefix != QStringLiteral("em"));
        QCOMPARE(store.settings().filePrefix, QStringLiteral("f"));

        Backend backend(QStringLiteral("software"));
        QSignalSpy errorSpy(&backend, &Backend::prefixErrorChanged);
        backend.setBookmarkPrefix(QStringLiteral("f"));
        QCOMPARE(backend.bookmarkPrefix(), QStringLiteral("br"));
        QVERIFY(backend.prefixError().contains(QStringLiteral("Files")));
        QVERIFY(errorSpy.count() >= 1);

        backend.setBookmarkPrefix(QStringLiteral("k"));
        QCOMPARE(backend.bookmarkPrefix(), QStringLiteral("k"));
        QVERIFY(backend.prefixError().isEmpty());

        backend.setEmojiPrefix(QStringLiteral("k"));
        QCOMPARE(backend.emojiPrefix(), QStringLiteral("em"));
        QVERIFY(backend.prefixError().contains(QStringLiteral("Bookmarks")));

        backend.setFilePrefix(QStringLiteral("em"));
        QCOMPARE(backend.filePrefix(), QStringLiteral("f"));
        QVERIFY(backend.prefixError().contains(QStringLiteral("Emoji")));

        backend.setFilePrefix(QStringLiteral("fi"));
        QCOMPARE(backend.filePrefix(), QStringLiteral("fi"));
        QVERIFY(backend.prefixError().isEmpty());
        backend.setBookmarkPrefix(QStringLiteral("f"));
        QCOMPARE(backend.bookmarkPrefix(), QStringLiteral("f"));
        QVERIFY(backend.prefixError().isEmpty());
    }

    void pathValidationMessagesAndLimits() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Backend backend(QStringLiteral("software"));

        QVERIFY(backend.customBookmarkPathError(QStringLiteral("relative/path"))
                    .contains(QStringLiteral("absolute")));
        QVERIFY(backend.customBookmarkPathError(dir.filePath(QStringLiteral("missing")))
                    .contains(QStringLiteral("does not exist")));
        const QString customDir = dir.filePath(QStringLiteral("bookmark-source"));
        QVERIFY(QDir().mkpath(customDir));
        QVERIFY(backend.customBookmarkPathError(customDir).isEmpty());
        QVERIFY(backend.addCustomBookmarkPath(customDir));
        QVERIFY(backend.customBookmarkPathError(customDir).contains(QStringLiteral("already listed")));

        for (int i = 1; i < 20; ++i) {
            const QString p = dir.filePath(QStringLiteral("bookmark-%1").arg(i));
            QVERIFY(QDir().mkpath(p));
            QCOMPARE(backend.customBookmarkPathError(p), QString());
            QVERIFY(backend.addCustomBookmarkPath(p));
        }
        const QString extraBookmark = dir.filePath(QStringLiteral("bookmark-extra"));
        QVERIFY(QDir().mkpath(extraBookmark));
        QVERIFY(backend.customBookmarkPathError(extraBookmark)
                    .contains(QStringLiteral("Maximum of 20")));
        QVERIFY(!backend.addCustomBookmarkPath(extraBookmark));

        QVERIFY(backend.fileSearchRootError(QStringLiteral("relative/folder"))
                    .contains(QStringLiteral("absolute")));
        QVERIFY(backend.fileSearchRootError(dir.filePath(QStringLiteral("missing-folder")))
                    .contains(QStringLiteral("does not exist")));
        const QString plainFile = dir.filePath(QStringLiteral("not-a-folder"));
        writeFile(plainFile, "x");
        QVERIFY(backend.fileSearchRootError(plainFile).contains(QStringLiteral("not a folder")));

        // Fill up to the 10-root limit regardless of which default dirs exist on this machine.
        const int initialRootCount = backend.effectiveFileRoots().size();
        QVERIFY(initialRootCount <= 10);
        for (int i = 0; i < 10 - initialRootCount; ++i) {
            const QString root = dir.filePath(QStringLiteral("root-%1").arg(i));
            QVERIFY(QDir().mkpath(root));
            QCOMPARE(backend.fileSearchRootError(root), QString());
            QVERIFY(backend.addFileSearchRoot(root));
        }
        QCOMPARE(backend.effectiveFileRoots().size(), 10);
        const QString duplicateRoot = backend.effectiveFileRoots().constFirst();
        QVERIFY(backend.fileSearchRootError(duplicateRoot).contains(QStringLiteral("already listed")));
        const QString extraRoot = dir.filePath(QStringLiteral("root-extra"));
        QVERIFY(QDir().mkpath(extraRoot));
        QVERIFY(backend.fileSearchRootError(extraRoot).contains(QStringLiteral("Maximum of 10")));
        QVERIFY(!backend.addFileSearchRoot(extraRoot));
    }

    void sampleModeHonorsDisplaySettings() {
        Backend backend(QStringLiteral("software"));
        QCOMPARE(backend.resultCount(), 8);

        backend.setShowWindows(false);
        QTRY_COMPARE(backend.resultCount(), 6);
        for (const QVariant &row : backend.results()) {
            const QString kind = row.toMap().value(QStringLiteral("kind")).toString();
            QVERIFY(kind != QStringLiteral("WINDOW"));
            QVERIFY(kind != QStringLiteral("TERMINAL"));
        }

        backend.setShowSystemControls(false);
        QTRY_COMPARE(backend.resultCount(), 4);

        backend.setShowWindows(true);
        QTRY_COMPARE(backend.resultCount(), 6);
        backend.setShowSystemControls(true);
        QTRY_COMPARE(backend.resultCount(), 8);

        backend.setMaxVisibleResults(5);
        QTRY_COMPARE(backend.resultCount(), 5);
        backend.resetSettings();
        QTRY_COMPARE(backend.resultCount(), 8);
        QVERIFY(backend.showWindows());
        QVERIFY(backend.showSystemControls());
        QCOMPARE(backend.maxVisibleResults(), 12);
    }

    void adaptiveRankingToggleRefreshesUsageDependents() {
        Backend backend(QStringLiteral("software"));
        QSignalSpy usageSpy(&backend, &Backend::usageChanged);
        backend.setAdaptiveRankingEnabled(false);
        QCOMPARE(usageSpy.count(), 1);
        QVERIFY(backend.frequentEmojis().isEmpty());
        backend.setAdaptiveRankingEnabled(true);
        QCOMPARE(usageSpy.count(), 2);
    }
};

QTEST_MAIN(PolishTests)
#include "polish_tests.moc"

#include "backend.h"
#include "desktop_integration.h"
#include "hyprland.h"
#include "icon_provider.h"
#include "omarchy_controls.h"
#include "settings_store.h"
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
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
            msg.contains(QLatin1String("qrc:/SettingsView.qml"), Qt::CaseInsensitive) ||
            msg.contains(QLatin1String("qrc:/onboarding/"), Qt::CaseInsensitive)) {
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

QByteArray readFile(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return f.readAll();
}

void collectVisualItems(QQuickItem *item, QVector<QQuickItem *> *out) {
    if (!item)
        return;
    out->push_back(item);
    const auto children = item->childItems();
    for (QQuickItem *child : children)
        collectVisualItems(child, out);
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

QQuickItem *findVisualItem(QObject *root, const QString &name) {
    auto *win = qobject_cast<QQuickWindow *>(root);
    QQuickItem *start = win ? win->contentItem() : qobject_cast<QQuickItem *>(root);
    if (!start)
        return nullptr;
    QVector<QQuickItem *> items;
    collectVisualItems(start, &items);
    for (QQuickItem *item : items) {
        if (item->objectName() == name)
            return item;
    }
    return nullptr;
}

QVector<QQuickItem *> visualItemsNamed(QObject *root, const QString &name) {
    auto *win = qobject_cast<QQuickWindow *>(root);
    QQuickItem *start = win ? win->contentItem() : qobject_cast<QQuickItem *>(root);
    QVector<QQuickItem *> items;
    collectVisualItems(start, &items);
    QVector<QQuickItem *> out;
    for (QQuickItem *item : items) {
        if (item->objectName() == name)
            out.push_back(item);
    }
    return out;
}

QStringList textValuesUnder(QObject *root) {
    QStringList out;
    auto *win = qobject_cast<QQuickWindow *>(root);
    QQuickItem *start = win ? win->contentItem() : qobject_cast<QQuickItem *>(root);
    collectTextValues(start, &out);
    return out;
}

void clickItem(QQuickWindow *win, QQuickItem *item) {
    const QPointF p = item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0));
    QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, p.toPoint());
}

const QByteArray kBindings = R"(-- Personal bindings
o.rebind("ALT + SPACE", "TinySpot", "/opt/tinyspot-test/tinyspot toggle")
o.bind("SUPER + SHIFT + F", "Flea", "flea")
)";

const QByteArray kAutostart = R"(-- Extra autostart processes.
o.launch_on_start("waybar")
o.launch_on_start("/opt/tinyspot-test/tinyspot serve --start-hidden")
)";

void writeHyprConfig(const QString &dir) {
    writeFile(dir + QStringLiteral("/hypr/bindings.lua"), kBindings);
    writeFile(dir + QStringLiteral("/hypr/autostart.lua"), kAutostart);
}

void configureLiveBackend(Backend &backend, const QString &dir) {
    backend.hyprland()->setTestMode(true);
    backend.hyprland()->setSnapshot({}, {});
    backend.omarchyControls()->setStateForTest({false, false, 0, {}});
    backend.setLaunchDisabledForTest(true);
    backend.setSyncBookmarksForTest(true);
    backend.setSettingsConfigPathForTest(dir + QStringLiteral("/settings.json"));
    backend.setDesktopConfigDirForTest(dir + QStringLiteral("/hypr"));
    backend.desktopIntegration()->setBinaryPathForTest(QStringLiteral("/opt/tinyspot-test/tinyspot"));
    backend.setWorktreeConfigPathForTest(dir + QStringLiteral("/worktrees.json"));
    backend.setUsageStatePathForTest(dir + QStringLiteral("/usage.json"));
    backend.setClipboardHistoryPathForTest(dir + QStringLiteral("/no-clipboard-history.json"));
}

void loadMain(QQmlApplicationEngine &engine, Theme &theme, Backend &backend) {
    engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
    engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
    engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
}

} // namespace

class OnboardingTests : public QObject {
    Q_OBJECT

private slots:
    void settingsOnboardingDefaultsMigrationAndPersistence() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("settings.json"));

        SettingsStore store(path);
        QVERIFY(store.load());
        QVERIFY(!store.settings().hasCompletedOnboarding);
        store.settings().hasCompletedOnboarding = true;
        QVERIFY(store.save());

        SettingsStore reloaded(path);
        QVERIFY(reloaded.load());
        QVERIFY(reloaded.settings().hasCompletedOnboarding);

        const QJsonObject root = QJsonDocument::fromJson(readFile(path)).object();
        QVERIFY(root.value(QStringLiteral("hasCompletedOnboarding")).toBool());

        // 3rd-party/existing settings files without the key are treated as completed.
        const QString legacyPath = dir.filePath(QStringLiteral("legacy.json"));
        writeFile(legacyPath, R"({"version":2,"showApps":true})");
        SettingsStore legacy(legacyPath);
        QVERIFY(legacy.load());
        QVERIFY(legacy.settings().hasCompletedOnboarding);

        const QString freshPath = dir.filePath(QStringLiteral("fresh/settings.json"));
        SettingsStore fresh(freshPath);
        QVERIFY(fresh.load());
        QVERIFY(!fresh.settings().hasCompletedOnboarding);
    }

    void shortcutNormalizationAndKeyCapture() {
        bool ok = false;
        QCOMPARE(DesktopIntegration::normalizeCombo(QStringLiteral("alt+space"), &ok),
                 QStringLiteral("ALT + SPACE"));
        QVERIFY(ok);
        QCOMPARE(DesktopIntegration::displayCombo(QStringLiteral("ALT + SPACE")),
                 QStringLiteral("Alt + Space"));
        QCOMPARE(DesktopIntegration::normalizeCombo(QStringLiteral("super shift alt + 0"), &ok),
                 QStringLiteral("SUPER + SHIFT + ALT + 0"));
        QCOMPARE(DesktopIntegration::displayCombo(QStringLiteral("SUPER + SHIFT + K")),
                 QStringLiteral("Super + Shift + K"));
        QCOMPARE(DesktopIntegration::normalizeCombo(QStringLiteral("K"), &ok), QString());
        QVERIFY(!ok);

        QCOMPARE(DesktopIntegration::comboFromKeyEvent(Qt::Key_Space, Qt::AltModifier, QStringLiteral(" ")),
                 QStringLiteral("ALT + SPACE"));
        QCOMPARE(DesktopIntegration::comboFromKeyEvent(Qt::Key_K,
                                                        Qt::MetaModifier | Qt::ShiftModifier,
                                                        QStringLiteral("K")),
                 QStringLiteral("SUPER + SHIFT + K"));
        QCOMPARE(DesktopIntegration::comboFromKeyEvent(Qt::Key_A, Qt::NoModifier, QStringLiteral("a")),
                 QString());
        QCOMPARE(DesktopIntegration::comboFromKeyEvent(Qt::Key_Control, Qt::ControlModifier, QString()),
                 QString());
        DesktopIntegration helper;
        QVERIFY(helper.isModifierKey(Qt::Key_Shift));
        QVERIFY(!helper.isModifierKey(Qt::Key_Space));
    }

    void luaConfigParsingConflictAndEditing() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        DesktopIntegration integration;
        integration.setSkipHyprctlForTest(true);
        integration.setBinaryPathForTest(QStringLiteral("/opt/tinyspot-test/tinyspot"));
        integration.setConfigDirForTest(dir.path() + QStringLiteral("/hypr"));

        QVERIFY(integration.available());
        QCOMPARE(integration.shortcut(), QStringLiteral("ALT + SPACE"));
        QCOMPARE(integration.shortcutDisplay(), QStringLiteral("Alt + Space"));
        QVERIFY(integration.launchAtLogin());
        QVERIFY(integration.shortcutOwner(QStringLiteral("SUPER + SHIFT + F")) == QStringLiteral("Flea"));
        QVERIFY(integration.shortcutOwner(QStringLiteral("SUPER + SPACE")) == QStringLiteral("Omarchy menu"));
        QVERIFY(integration.shortcutOwner(QStringLiteral("ALT + SPACE")).isEmpty());

        // Another binding using the same combo is refused without touching the file.
        const QByteArray beforeConflict = readFile(dir.path() + QStringLiteral("/hypr/bindings.lua"));
        QVERIFY(!integration.applyShortcut(QStringLiteral("SUPER + SHIFT + F")));
        QVERIFY(integration.lastError().contains(QStringLiteral("Flea")));
        QCOMPARE(readFile(dir.path() + QStringLiteral("/hypr/bindings.lua")), beforeConflict);

        // Reserved Omarchy menu shortcut is refused.
        QVERIFY(!integration.applyShortcut(QStringLiteral("SUPER + SPACE")));
        QVERIFY(integration.lastError().contains(QStringLiteral("Omarchy menu")));
        QCOMPARE(readFile(dir.path() + QStringLiteral("/hypr/bindings.lua")), beforeConflict);

        // Updating TinySpot rewrites only the TinySpot line and keeps the command path.
        QVERIFY(integration.applyShortcut(QStringLiteral("ctrl + alt + k")));
        QCOMPARE(integration.shortcut(), QStringLiteral("CTRL + ALT + K"));
        QVERIFY(integration.lastError().isEmpty());
        const QString updated = QString::fromUtf8(readFile(dir.path() + QStringLiteral("/hypr/bindings.lua")));
        QVERIFY(updated.contains(QStringLiteral("o.rebind(\"CTRL + ALT + K\", \"TinySpot\", \"/opt/tinyspot-test/tinyspot toggle\")")));
        QVERIFY(updated.contains(QStringLiteral("o.bind(\"SUPER + SHIFT + F\", \"Flea\", \"flea\")")));
        QVERIFY(!updated.contains(QStringLiteral("ALT + SPACE")));

        // Launch at login toggling preserves unrelated lines and records an opt-out marker.
        QVERIFY(integration.setLaunchAtLogin(false));
        QVERIFY(!integration.launchAtLogin());
        const QString autostartOff = QString::fromUtf8(readFile(dir.path() + QStringLiteral("/hypr/autostart.lua")));
        QVERIFY(autostartOff.contains(QStringLiteral("launch_on_start(\"waybar\")")));
        QVERIFY(!DesktopIntegration::autostartEnabledInLua(autostartOff));
        QVERIFY(autostartOff.contains(QStringLiteral("TinySpot launch at login disabled")));
        const QByteArray offBytes = readFile(dir.path() + QStringLiteral("/hypr/autostart.lua"));
        QVERIFY(integration.setLaunchAtLogin(false));
        QCOMPARE(readFile(dir.path() + QStringLiteral("/hypr/autostart.lua")), offBytes);

        QVERIFY(integration.setLaunchAtLogin(true));
        QVERIFY(integration.launchAtLogin());
        const QString autostartOn = QString::fromUtf8(readFile(dir.path() + QStringLiteral("/hypr/autostart.lua")));
        QVERIFY(DesktopIntegration::autostartEnabledInLua(autostartOn));
        QVERIFY(autostartOn.contains(QStringLiteral("launch_on_start(\"waybar\")")));
        QVERIFY(!autostartOn.contains(QStringLiteral("TinySpot launch at login disabled")));

        // Appending a binding when none exists yet (e.g. installer skipped a conflict).
        const QString appendDir = dir.path() + QStringLiteral("/append");
        writeFile(appendDir + QStringLiteral("/bindings.lua"), "-- empty\n");
        writeFile(appendDir + QStringLiteral("/autostart.lua"), "-- empty\n");
        DesktopIntegration append;
        append.setSkipHyprctlForTest(true);
        append.setBinaryPathForTest(QStringLiteral("/opt/tiny spot/tinyspot"));
        append.setConfigDirForTest(appendDir);
        QVERIFY(append.available());
        QVERIFY(append.applyShortcut(QStringLiteral("ALT + SPACE")));
        const QString appended = QString::fromUtf8(readFile(appendDir + QStringLiteral("/bindings.lua")));
        QVERIFY(appended.contains(QStringLiteral("o.rebind(\"ALT + SPACE\", \"TinySpot\", \"/opt/tiny spot/tinyspot toggle\")")));
        QCOMPARE(append.shortcut(), QStringLiteral("ALT + SPACE"));

        QVERIFY(DesktopIntegration::hyprlandBindsContain(
            R"([{"key":"SPACE","modmask":8,"description":"TinySpot","arg":"293"}])",
            QStringLiteral("ALT + SPACE")));
        QVERIFY(!DesktopIntegration::hyprlandBindsContain(
            R"([{"key":"SPACE","modmask":64,"description":"Omarchy menu","arg":"40"}])",
            QStringLiteral("ALT + SPACE")));
        QVERIFY(!DesktopIntegration::hyprlandBindsContain(
            R"([{"key":"K","modmask":68,"description":"TinySpot","arg":"293"}])",
            QStringLiteral("CTRL + ALT + K")));
    }

    void backendLifecyclePersistsAndResetPreservesCompletion() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        const QString settingsPath = dir.path() + QStringLiteral("/settings.json");

        QVERIFY(!backend.hasCompletedOnboarding());
        QSignalSpy openSpy(&backend, &Backend::onboardingOpenChanged);
        QSignalSpy shortcutSpy(&backend, &Backend::onboardingShortcutTriggered);
        backend.openOnboarding();
        QVERIFY(backend.onboardingOpen());
        QCOMPARE(openSpy.count(), 1);
        backend.noteShortcutActivated();
        QCOMPARE(shortcutSpy.count(), 1);

        backend.finishOnboarding();
        QVERIFY(!backend.onboardingOpen());
        QVERIFY(backend.hasCompletedOnboarding());
        QCOMPARE(openSpy.count(), 2);
        backend.noteShortcutActivated();
        QCOMPARE(shortcutSpy.count(), 1);
        const QJsonObject saved = QJsonDocument::fromJson(readFile(settingsPath)).object();
        QVERIFY(saved.value(QStringLiteral("hasCompletedOnboarding")).toBool());

        backend.resetSettings();
        QVERIFY(backend.hasCompletedOnboarding());
        const QJsonObject afterReset = QJsonDocument::fromJson(readFile(settingsPath)).object();
        QVERIFY(afterReset.value(QStringLiteral("hasCompletedOnboarding")).toBool());

        // Manual replay after completion keeps the completion flag and dismisses normally.
        backend.openOnboarding();
        QVERIFY(backend.onboardingOpen());
        backend.dismissOnboarding();
        QVERIFY(!backend.onboardingOpen());
        QVERIFY(backend.hasCompletedOnboarding());
    }

    void settingsReplayKeepsSettingsOpen() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        writeFile(dir.path() + QStringLiteral("/settings.json"),
                  R"({"version":2,"hasCompletedOnboarding":true})");
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        QVERIFY(backend.hasCompletedOnboarding());

        backend.openSettings();
        QVERIFY(backend.settingsOpen());
        backend.openOnboarding();
        QVERIFY(backend.onboardingOpen());
        QVERIFY(backend.settingsOpen());
        backend.dismissOnboarding();
        QVERIFY(!backend.onboardingOpen());
        QVERIFY(backend.settingsOpen());
    }

    void onboardingFlowNavigationFeaturesShortcutAndFinish() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setReducedMotion(true);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        loadMain(engine, theme, backend);
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openOnboarding();
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingView")) != nullptr);
        auto *view = findVisualItem(win, QStringLiteral("onboardingView"));
        QTRY_VERIFY(view->isVisible());
        QTRY_COMPARE(win->width(), 680);
        QTRY_COMPARE(win->height(), 480);
        QCOMPARE(view->property("currentStep").toInt(), 0);
        QCOMPARE(view->property("primaryLabel").toString(), QStringLiteral("Next"));
        QVERIFY(textValuesUnder(view).contains(QStringLiteral("Welcome to TinySpot")));
        QVERIFY(textValuesUnder(view).contains(QStringLiteral("Everything you need, a shortcut away.")));
        auto *back = findVisualItem(win, QStringLiteral("onboardingBackButton"));
        QVERIFY(back != nullptr);
        QVERIFY(!back->isVisible());
        auto *dots = findVisualItem(win, QStringLiteral("onboardingStepDots"));
        QVERIFY(dots != nullptr);
        QCOMPARE(dots->property("stepCount").toInt(), 3);
        QCOMPARE(dots->property("currentIndex").toInt(), 0);

        // Enter on step 1 advances to the feature preferences step.
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_COMPARE(view->property("currentStep").toInt(), 1);
        QCOMPARE(view->property("primaryLabel").toString(), QStringLiteral("Skip"));
        QTRY_VERIFY(back->isVisible());
        QVERIFY(textValuesUnder(view).contains(QStringLiteral("Make It Yours")));
        QVERIFY(textValuesUnder(view).contains(QStringLiteral("Optional \u2014 you can always do this later in Settings.")));

        // Changing a preference turns Skip into Continue and still never blocks the user.
        auto *filesRow = findVisualItem(win, QStringLiteral("onboardingFeatureFiles"));
        QVERIFY(filesRow != nullptr);
        QTRY_VERIFY(filesRow->isVisible());
        clickItem(win, filesRow);
        QTRY_VERIFY(!backend.fileSearchEnabled());
        QTRY_COMPARE(view->property("primaryLabel").toString(), QStringLiteral("Continue"));
        QVERIFY(textValuesUnder(view).contains(QStringLiteral("Optional \u2014 you can always do this later in Settings.")));

        // Back returns to Welcome; the footer primary pill works by pointer, then
        // Enter advances from the reloaded step with the primary label intact.
        clickItem(win, back);
        QTRY_COMPARE(view->property("currentStep").toInt(), 0);
        QVERIFY(!back->isVisible());
        auto *primaryButton = findVisualItem(win, QStringLiteral("onboardingPrimaryButton"));
        QVERIFY(primaryButton != nullptr);
        clickItem(win, primaryButton);
        QTRY_COMPARE(view->property("currentStep").toInt(), 1);
        QCOMPARE(view->property("primaryLabel").toString(), QStringLiteral("Continue"));
        view->forceActiveFocus();
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_COMPARE(view->property("currentStep").toInt(), 2);
        QCOMPARE(view->property("primaryLabel").toString(), QStringLiteral("Get Started"));
        QVERIFY(textValuesUnder(view).contains(QStringLiteral("Try Your Shortcut")));
        auto *shortcutStep = findVisualItem(win, QStringLiteral("onboardingShortcutStep"));
        QVERIFY(shortcutStep != nullptr);
        auto *keysControl = findVisualItem(win, QStringLiteral("onboardingShortcutKeys"));
        QVERIFY(keysControl != nullptr);
        QTRY_VERIFY(keysControl->isVisible());
        QStringList keyTexts = textValuesUnder(keysControl);
        QVERIFY(keyTexts.contains(QStringLiteral("Alt")));
        QVERIFY(keyTexts.contains(QStringLiteral("Space")));

        // Launch at login reflects and edits the autostart Lua line.
        auto *loginCard = findVisualItem(win, QStringLiteral("onboardingLaunchAtLogin"));
        QVERIFY(loginCard != nullptr);
        QTRY_VERIFY(loginCard->isVisible());
        QVERIFY(backend.desktopIntegration()->launchAtLogin());
        clickItem(win, loginCard);
        QTRY_VERIFY(!backend.desktopIntegration()->launchAtLogin());
        const QString autostartPath = dir.path() + QStringLiteral("/hypr/autostart.lua");
        QTRY_VERIFY(QString::fromUtf8(readFile(autostartPath)).contains(QStringLiteral("TinySpot launch at login disabled")));
        clickItem(win, loginCard);
        QTRY_VERIFY(backend.desktopIntegration()->launchAtLogin());
        QVERIFY(!QString::fromUtf8(readFile(autostartPath)).contains(QStringLiteral("TinySpot launch at login disabled")));

        // Clicking a keycap enters recording; Ctrl+Shift+K replaces only TinySpot's binding.
        const auto keycaps = visualItemsNamed(win, QStringLiteral("onboardingKeycap"));
        QVERIFY(!keycaps.isEmpty());
        QQuickItem *altKeycap = nullptr;
        for (QQuickItem *cap : keycaps) {
            if (cap->property("label").toString() == QStringLiteral("Alt")) {
                altKeycap = cap;
                break;
            }
        }
        QVERIFY(altKeycap != nullptr);
        clickItem(win, altKeycap);
        QTRY_VERIFY(shortcutStep->property("recording").toBool());
        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_COMPARE(backend.desktopIntegration()->shortcut(), QStringLiteral("CTRL + SHIFT + K"));
        QTRY_VERIFY(!shortcutStep->property("recording").toBool());
        const QString bindingsPath = dir.path() + QStringLiteral("/hypr/bindings.lua");
        const QString bindings = QString::fromUtf8(readFile(bindingsPath));
        QVERIFY(bindings.contains(QStringLiteral("o.rebind(\"CTRL + SHIFT + K\", \"TinySpot\"")));
        QVERIFY(bindings.contains(QStringLiteral("o.bind(\"SUPER + SHIFT + F\", \"Flea\", \"flea\")")));
        keyTexts = textValuesUnder(keysControl);
        QVERIFY(keyTexts.contains(QStringLiteral("Ctrl")));
        QVERIFY(keyTexts.contains(QStringLiteral("Shift")));
        QVERIFY(keyTexts.contains(QStringLiteral("K")));

        // The global shortcut invocation confirms with a live keycap highlight and preview.
        backend.noteShortcutActivated();
        QTRY_VERIFY(shortcutStep->property("confirmed").toBool());
        QTRY_VERIFY(textValuesUnder(view).contains(QStringLiteral("Shortcut works! TinySpot will open whenever you press it.")));
        auto *preview = findVisualItem(win, QStringLiteral("onboardingShortcutPreview"));
        QVERIFY(preview != nullptr);
        QTRY_VERIFY(preview->isVisible());

        // Escape cancels recording first without dismissing onboarding.
        const auto refreshedKeycaps = visualItemsNamed(win, QStringLiteral("onboardingKeycap"));
        QVERIFY(!refreshedKeycaps.isEmpty());
        clickItem(win, refreshedKeycaps.constFirst());
        QTRY_VERIFY(shortcutStep->property("recording").toBool());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!shortcutStep->property("recording").toBool());
        QVERIFY(backend.onboardingOpen());
        QCOMPARE(view->property("currentStep").toInt(), 2);

        // Get Started marks onboarding complete, closes the overlay and opens the main palette.
        view->forceActiveFocus();
        QTest::keyClick(win, Qt::Key_Return);
        QTRY_VERIFY(!backend.onboardingOpen());
        QVERIFY(backend.hasCompletedOnboarding());
        QVERIFY(QJsonDocument::fromJson(readFile(dir.path() + QStringLiteral("/settings.json")))
                    .object()
                    .value(QStringLiteral("hasCompletedOnboarding"))
                    .toBool());
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingView")) == nullptr);
        QTRY_COMPARE(win->width(), 750);
        QTRY_COMPARE(win->height(), 475);
        QTRY_VERIFY(win->activeFocusItem() != nullptr);
        QTRY_COMPARE(win->activeFocusItem()->objectName(), QStringLiteral("searchInput"));
        QCOMPARE(g_qmlWarnings, 0);
    }

    void onboardingCloseButtonDismissesAndMarksComplete() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        loadMain(engine, theme, backend);
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openOnboarding();
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingView")) != nullptr);
        auto *onboardingView = findVisualItem(win, QStringLiteral("onboardingView"));
        QTRY_COMPARE(win->width(), 680);
        QTRY_COMPARE(win->height(), 480);
        QTRY_COMPARE(onboardingView->width(), 680.0);
        QTRY_COMPARE(onboardingView->height(), 480.0);
        auto *closeButton = findVisualItem(win, QStringLiteral("onboardingCloseButton"));
        QVERIFY(closeButton != nullptr);
        QTRY_VERIFY(closeButton->isVisible());
        QTRY_COMPARE(win->width(), 680);
        QTRY_COMPARE(win->height(), 480);
        clickItem(win, closeButton);
        QTRY_VERIFY(!backend.onboardingOpen());
        QVERIFY(backend.hasCompletedOnboarding());
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingView")) == nullptr);
        QTRY_COMPARE(win->width(), 750);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void settingsShowAgainReturnsToSettingsAndEscapeDismisses() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        writeFile(dir.path() + QStringLiteral("/settings.json"),
                  R"({"version":2,"hasCompletedOnboarding":true})");
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setReducedMotion(true);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        loadMain(engine, theme, backend);
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openSettings();
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("settingsView")) != nullptr);
        auto *settingsView = findVisualItem(win, QStringLiteral("settingsView"));
        QTRY_VERIFY(settingsView->isVisible());
        settingsView->setProperty("activeTab", 2);
        QCoreApplication::processEvents();
        auto *showAgain = findVisualItem(win, QStringLiteral("showWelcomeButton"));
        QVERIFY(showAgain != nullptr);
        QTRY_VERIFY(showAgain->isVisible());
        QVERIFY(textValuesUnder(settingsView).contains(QStringLiteral("Welcome Guide")));
        clickItem(win, showAgain);
        QTRY_VERIFY(backend.onboardingOpen());
        QVERIFY(backend.settingsOpen());
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingView")) != nullptr);
        QVERIFY(findVisualItem(win, QStringLiteral("onboardingView"))->isVisible());
        QTRY_VERIFY(!settingsView->isVisible());
        QTRY_COMPARE(win->width(), 680);
        QTRY_COMPARE(win->height(), 480);

        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!backend.onboardingOpen());
        QVERIFY(backend.settingsOpen());
        QVERIFY(backend.hasCompletedOnboarding());
        QTRY_VERIFY(settingsView->isVisible());
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingView")) == nullptr);
        QTRY_COMPARE(win->width(), 750);
        QTRY_COMPARE(win->height(), 475);
        QTRY_VERIFY(win->activeFocusItem() != nullptr);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void entranceAnimationDoesNotBlockInputAndHeldEnterDoesNotSkip() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        loadMain(engine, theme, backend);
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openOnboarding();
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingWelcomeStep")) != nullptr);
        auto *view = findVisualItem(win, QStringLiteral("onboardingView"));
        auto *welcome = findVisualItem(win, QStringLiteral("onboardingWelcomeStep"));
        QVERIFY(view != nullptr);
        QVERIFY(welcome != nullptr);
        QVERIFY(!welcome->property("reduceMotion").toBool());
        // The entrance animation is still in flight; Enter must not wait for it.
        QVERIFY(welcome->property("logoOpacity").toReal() < 1.0);

        QTest::keyClick(win, Qt::Key_Return);
        QTRY_COMPARE(view->property("currentStep").toInt(), 1);

        // Auto-repeat Return must not skip past the step the user just entered.
        QKeyEvent repeatPress(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);
        QKeyEvent repeatRelease(QEvent::KeyRelease, Qt::Key_Return, Qt::NoModifier, QString(), true);
        QCoreApplication::sendEvent(win, &repeatPress);
        QCoreApplication::sendEvent(win, &repeatRelease);
        QTest::qWait(30);
        QCOMPARE(view->property("currentStep").toInt(), 1);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void reducedMotionPreferenceDetection() {
        const bool hadEnv = qEnvironmentVariableIsSet("TINYSPOT_REDUCED_MOTION");
        const QByteArray prev = qgetenv("TINYSPOT_REDUCED_MOTION");
        auto restore = qScopeGuard([&]() {
            if (hadEnv)
                qputenv("TINYSPOT_REDUCED_MOTION", prev);
            else
                qunsetenv("TINYSPOT_REDUCED_MOTION");
        });
        qputenv("TINYSPOT_REDUCED_MOTION", "1");
        Backend enabled;
        QVERIFY(enabled.reducedMotion());
        qputenv("TINYSPOT_REDUCED_MOTION", "0");
        Backend disabled;
        QVERIFY(!disabled.reducedMotion());
    }

    void xdgAutostartFallbackUnitTests() {
        const QString spacedExe = QStringLiteral("/opt/Tiny Spot/bin/tinyspot%2");
        const QString entry = DesktopIntegration::desktopEntry(spacedExe);
        QVERIFY(entry.startsWith(QStringLiteral("[Desktop Entry]\n")));
        QVERIFY(entry.contains(QStringLiteral("Name=TinySpot\n")));
        QVERIFY(entry.contains(QStringLiteral("Exec=\"/opt/Tiny Spot/bin/tinyspot%%2\" serve --start-hidden\n")));
        QVERIFY(DesktopIntegration::autostartEnabledInDesktopEntry(entry));
        QVERIFY(!DesktopIntegration::autostartEnabledInDesktopEntry(entry + QStringLiteral("Hidden=true\n")));
        QVERIFY(!DesktopIntegration::autostartEnabledInDesktopEntry(
            entry + QStringLiteral("X-GNOME-Autostart-enabled = false\n")));
        QVERIFY(DesktopIntegration::autostartEnabledInDesktopEntry(
            entry + QStringLiteral("# Hidden=true\nComment=not Hidden=true\n")));
        QVERIFY(!DesktopIntegration::autostartEnabledInDesktopEntry(
            QStringLiteral("[Desktop Entry]\nName=TinySpot\n")));

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        DesktopIntegration integration;
        integration.setSkipHyprctlForTest(true);
        integration.setConfigDirForTest(dir.path() + QStringLiteral("/hypr"));
        const QString desktopPath = dir.path() + QStringLiteral("/autostart/tinyspot.desktop");

        QVERIFY(integration.usingXdgAutostart());
        QVERIFY(integration.autostartAvailable());
        QVERIFY(!integration.launchAtLogin());

        // Relative executable paths are rejected without creating a file.
        integration.setBinaryPathForTest(QStringLiteral("relative/tinyspot"));
        QVERIFY(!integration.setLaunchAtLogin(true));
        QVERIFY(!integration.lastError().isEmpty());
        QVERIFY(!QFileInfo::exists(desktopPath));
        QVERIFY(!integration.launchAtLogin());

        // Valid path writes an owner-only XDG desktop entry; disable removes it idempotently.
        integration.setBinaryPathForTest(spacedExe);
        QVERIFY(integration.setLaunchAtLogin(true));
        QVERIFY(integration.launchAtLogin());
        QVERIFY(QFileInfo::exists(desktopPath));
        QCOMPARE(QString::fromUtf8(readFile(desktopPath)), entry);
        const QFileDevice::Permissions perms = QFileInfo(desktopPath).permissions();
        QVERIFY(!(perms & QFileDevice::ReadGroup));
        QVERIFY(!(perms & QFileDevice::ReadOther));
        QVERIFY(!(perms & QFileDevice::WriteGroup));
        QVERIFY(!(perms & QFileDevice::WriteOther));

        integration.refresh();
        QVERIFY(integration.launchAtLogin());

        QVERIFY(integration.setLaunchAtLogin(false));
        QVERIFY(!integration.launchAtLogin());
        QVERIFY(!QFileInfo::exists(desktopPath));
        QVERIFY(integration.setLaunchAtLogin(false)); // idempotent

        // When autostart.lua exists, it is the single source of truth (never creates .desktop).
        writeFile(dir.path() + QStringLiteral("/hypr/autostart.lua"), kAutostart);
        integration.refresh();
        QVERIFY(!integration.usingXdgAutostart());
        QVERIFY(integration.launchAtLogin());
        QVERIFY(integration.setLaunchAtLogin(false));
        QVERIFY(integration.setLaunchAtLogin(true));
        QVERIFY(!QFileInfo::exists(desktopPath));
    }

    void settingsLaunchAtLoginFlow() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        writeFile(dir.path() + QStringLiteral("/settings.json"),
                  R"({"version":2,"hasCompletedOnboarding":true})");
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setReducedMotion(true);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        loadMain(engine, theme, backend);
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        QVERIFY(backend.desktopIntegration()->autostartAvailable());
        QVERIFY(!backend.desktopIntegration()->usingXdgAutostart());
        QVERIFY(backend.desktopIntegration()->launchAtLogin());

        backend.openSettings();
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("settingsView")) != nullptr);
        auto *settingsView = findVisualItem(win, QStringLiteral("settingsView"));
        QTRY_VERIFY(settingsView->isVisible());
        settingsView->setProperty("activeTab", 2);
        QCoreApplication::processEvents();

        auto *loginRow = findVisualItem(win, QStringLiteral("settingsLaunchAtLogin"));
        QVERIFY(loginRow != nullptr);
        QTRY_VERIFY(loginRow->isVisible());
        QVERIFY(loginRow->property("interactiveToggle").toBool());
        QVERIFY(loginRow->property("checked").toBool());

        // Single click disables launch at login and writes the opt-out marker.
        const QString autostartPath = dir.path() + QStringLiteral("/hypr/autostart.lua");
        const QString desktopPath = dir.path() + QStringLiteral("/autostart/tinyspot.desktop");
        clickItem(win, loginRow);
        QTRY_VERIFY(!backend.desktopIntegration()->launchAtLogin());
        QTRY_VERIFY(!loginRow->property("checked").toBool());
        QVERIFY(QString::fromUtf8(readFile(autostartPath))
                    .contains(QStringLiteral("TinySpot launch at login disabled")));
        QVERIFY(!QFileInfo::exists(desktopPath));

        // Keyboard Space toggles it back on once and clears the opt-out marker.
        loginRow->forceActiveFocus();
        QTRY_VERIFY(loginRow->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Space);
        QTRY_VERIFY(backend.desktopIntegration()->launchAtLogin());
        QTRY_VERIFY(loginRow->property("checked").toBool());
        QVERIFY(!QString::fromUtf8(readFile(autostartPath))
                     .contains(QStringLiteral("TinySpot launch at login disabled")));

        // Removing autostart.lua switches to the XDG .desktop fallback.
        QVERIFY(QFile::remove(autostartPath));
        backend.desktopIntegration()->refresh();
        QVERIFY(backend.desktopIntegration()->available());
        QVERIFY(backend.desktopIntegration()->autostartAvailable());
        QVERIFY(backend.desktopIntegration()->usingXdgAutostart());
        QVERIFY(!backend.desktopIntegration()->launchAtLogin());
        QTRY_VERIFY(loginRow->property("interactiveToggle").toBool());
        QVERIFY(loginRow->property("description").toString().contains(QStringLiteral("tinyspot.desktop")));

        // Invalid executable path surfaces an inline error without flipping state.
        backend.desktopIntegration()->setBinaryPathForTest(QStringLiteral("relative/tinyspot"));
        clickItem(win, loginRow);
        QVERIFY(!backend.desktopIntegration()->launchAtLogin());
        QTRY_VERIFY(!loginRow->property("checked").toBool());
        auto *errorItem = findVisualItem(win, QStringLiteral("settingsLaunchAtLoginError"));
        QVERIFY(errorItem != nullptr);
        QTRY_VERIFY(errorItem->isVisible());
        QVERIFY(errorItem->property("text").toString().contains(QStringLiteral("executable")));

        // Valid path creates tinyspot.desktop and clears the inline error.
        backend.desktopIntegration()->setBinaryPathForTest(QStringLiteral("/opt/tinyspot-test/tinyspot"));
        clickItem(win, loginRow);
        QTRY_VERIFY(backend.desktopIntegration()->launchAtLogin());
        QTRY_VERIFY(loginRow->property("checked").toBool());
        QTRY_VERIFY(!errorItem->isVisible());
        QVERIFY(QFileInfo::exists(desktopPath));

        // Toggling off removes tinyspot.desktop.
        clickItem(win, loginRow);
        QTRY_VERIFY(!backend.desktopIntegration()->launchAtLogin());
        QVERIFY(!QFileInfo::exists(desktopPath));

        // Restoring autostart.lua and switching back to General returns to Lua mode.
        writeFile(autostartPath, R"(o.launch_on_start("waybar")
)");
        settingsView->setProperty("activeTab", 0);
        QCoreApplication::processEvents();
        settingsView->setProperty("activeTab", 2);
        QTRY_VERIFY(!backend.desktopIntegration()->usingXdgAutostart());
        QTRY_VERIFY(!backend.desktopIntegration()->launchAtLogin());
        QTRY_VERIFY(loginRow->property("interactiveToggle").toBool());
        QCOMPARE(g_qmlWarnings, 0);
    }

    void reducedMotionAndImmediateInput() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        writeHyprConfig(dir.path());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setReducedMotion(true);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        loadMain(engine, theme, backend);
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));

        backend.openOnboarding();
        QTRY_VERIFY(findVisualItem(win, QStringLiteral("onboardingWelcomeStep")) != nullptr);
        auto *step = findVisualItem(win, QStringLiteral("onboardingWelcomeStep"));
        QTRY_VERIFY(step->isVisible());
        QTRY_VERIFY(step->property("reduceMotion").toBool());
        QTRY_COMPARE(step->property("logoOpacity").toReal(), 1.0);
        QTRY_COMPARE(step->property("logoScale").toReal(), 1.0);
        QTRY_COMPARE(step->property("titleOpacity").toReal(), 1.0);
        QCOMPARE(step->property("revealedTiles").toInt(), 8);
        QCOMPARE(g_qmlWarnings, 0);
    }
};

QTEST_MAIN(OnboardingTests)
#include "onboarding_tests.moc"

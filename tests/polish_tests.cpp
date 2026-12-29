#include "backend.h"
#include "icon_provider.h"
#include "settings_store.h"
#include "theme.h"

#include <QDir>
#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaType>
#include <QPointingDevice>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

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

double testLuminance(const QColor &color) {
    auto lin = [](double v) {
        return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(color.redF()) + 0.7152 * lin(color.greenF()) + 0.0722 * lin(color.blueF());
}

double testContrast(const QColor &a, const QColor &b) {
    const double l1 = testLuminance(a);
    const double l2 = testLuminance(b);
    return (std::max(l1, l2) + 0.05) / (std::min(l1, l2) + 0.05);
}

QColor testOpaque(const QColor &color) {
    QColor out = color;
    out.setAlpha(255);
    return out;
}

QColor testComposite(const QColor &top, const QColor &bottom) {
    const double ta = top.alphaF();
    const double ba = bottom.alphaF();
    const double outA = ta + ba * (1.0 - ta);
    if (outA <= 0.0001)
        return QColor(0, 0, 0, 0);
    auto mix = [&](float t, float b) {
        return static_cast<float>((double(t) * ta + double(b) * ba * (1.0 - ta)) / outA);
    };
    QColor out;
    out.setRgbF(std::clamp(mix(top.redF(), bottom.redF()), 0.0f, 1.0f),
                std::clamp(mix(top.greenF(), bottom.greenF()), 0.0f, 1.0f),
                std::clamp(mix(top.blueF(), bottom.blueF()), 0.0f, 1.0f));
    out.setAlphaF(static_cast<float>(std::clamp(outA, 0.0, 1.0)));
    return out;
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
        // Touchpad pixelDelta is scaled by WheelScroll (2.5x to offset Hyprland's 0.4 default),
        // and dragging resultScrollThumb downward must scroll down (never inverted).
        const qreal resultOriginY = resultList->property("originY").toReal();
        resultList->setProperty("contentY", resultOriginY);
        QTRY_VERIFY(qAbs(resultList->property("contentY").toReal() - resultOriginY) < 0.5);
        const QPointF listCenter = resultList->mapToScene(QPointF(resultList->width() / 2.0, resultList->height() / 2.0));
        QPointingDevice testPad(QStringLiteral("test-pad"), 1,
                                QInputDevice::DeviceType::TouchPad,
                                QPointingDevice::PointerType::Finger,
                                QInputDevice::Capability::Scroll,
                                2, 0);
        auto sendWheel = [&](const QPointF &pos, QPoint pixelDelta, QPoint angleDelta) {
            QWheelEvent ev(pos, win->mapToGlobal(pos), pixelDelta, angleDelta,
                           Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase,
                           false, Qt::MouseEventNotSynthesized, &testPad);
            QCoreApplication::sendEvent(win, &ev);
        };
        sendWheel(listCenter, QPoint(0, -20), QPoint(0, -120));
        QTRY_VERIFY2(qAbs((resultList->property("contentY").toReal() - resultOriginY) - 50.0) < 1.0,
                     "touchpad pixelDelta should scale by 2.5x on resultList");
        const qreal afterWheelY = resultList->property("contentY").toReal();
        sendWheel(listCenter, QPoint(0, 0), QPoint(0, -120));
        QTRY_VERIFY2(qAbs((resultList->property("contentY").toReal() - afterWheelY) - 108.0) < 1.0,
                     "mouse wheel notch should step by 108px on resultList");
        resultList->setProperty("contentY", resultOriginY);
        QTRY_VERIFY(qAbs(resultList->property("contentY").toReal() - resultOriginY) < 0.5);
        const QPointF rThumbStart = scrollThumb->mapToScene(QPointF(scrollThumb->width() / 2.0, scrollThumb->height() / 2.0));
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, rThumbStart.toPoint());
        QTest::mouseMove(win, (rThumbStart + QPointF(0, 40)).toPoint());
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, (rThumbStart + QPointF(0, 40)).toPoint());
        QTRY_VERIFY2(resultList->property("contentY").toReal() > resultOriginY + 20.0,
                     "dragging result scroll thumb down must scroll down");
        resultList->setProperty("contentY", resultOriginY);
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
        QTRY_VERIFY(paneScroll->height() > 200.0);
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
        QTRY_VERIFY(qAbs(paneScroll->property("contentY").toReal()) < 0.5);

        // Dragging the Settings scrollbar thumb down scrolls down (and up scrolls up),
        // never falling through to Flickable's inverted pan gesture.
        const QPointF sThumbStart = settingsThumb->mapToScene(QPointF(settingsThumb->width() / 2.0, settingsThumb->height() / 2.0));
        const QPoint sDragDown = (sThumbStart + QPointF(0, 100)).toPoint();
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, sThumbStart.toPoint());
        QTest::mouseMove(win, sDragDown);
        QTRY_VERIFY2(paneScroll->property("contentY").toReal() > 50.0,
                     "dragging settings scroll thumb down must scroll content down");
        const qreal afterDragDownY = paneScroll->property("contentY").toReal();
        const qreal thumbAfterDownY = settingsThumb->y();
        QVERIFY2(thumbAfterDownY > 40.0, "settings scroll thumb must move down with cursor");
        const QPoint sDragUp = (sThumbStart + QPointF(0, 20)).toPoint();
        QTest::mouseMove(win, sDragUp);
        QTRY_VERIFY2(paneScroll->property("contentY").toReal() < afterDragDownY - 20.0,
                     "dragging settings scroll thumb up must scroll content up");
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, sDragUp);

        // Clicking below the thumb jumps downward along the track.
        paneScroll->setProperty("contentY", 0.0);
        QTRY_VERIFY(qAbs(paneScroll->property("contentY").toReal()) < 0.5);
        const QPointF trackBottom = settingsThumb->mapToScene(QPointF(settingsThumb->width() / 2.0, paneScroll->height() - 30.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, trackBottom.toPoint());
        QTRY_VERIFY2(paneScroll->property("contentY").toReal() > paneMaxY * 0.5,
                     "clicking lower settings track must jump downward");

        // Touchpad pixelDelta scaling applies in Settings too.
        paneScroll->setProperty("contentY", 0.0);
        QTRY_VERIFY(qAbs(paneScroll->property("contentY").toReal()) < 0.5);
        const QPointF paneCenter = paneScroll->mapToScene(QPointF(paneScroll->width() / 2.0, paneScroll->height() / 2.0));
        sendWheel(paneCenter, QPoint(0, -20), QPoint(0, -120));
        QTRY_VERIFY2(qAbs(paneScroll->property("contentY").toReal() - 50.0) < 1.0,
                     "touchpad pixelDelta should scale by 2.5x in Settings");
        sendWheel(paneCenter, QPoint(0, 10), QPoint(0, 60));
        QTRY_VERIFY2(qAbs(paneScroll->property("contentY").toReal() - 25.0) < 1.0,
                     "reverse touchpad pixelDelta should scale by 2.5x in Settings");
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

    void themeEngineContrastSurfaceModesAndDefaults() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString themesDir = dir.filePath(QStringLiteral("themes"));
        writeFile(themesDir + QStringLiteral("/catppuccin-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#1e1e2e\"\nforeground = \"#cdd6f4\"\naccent = \"#89b4fa\"\nred = \"#f38ba8\"\nyellow = \"#f9e2af\"\n");
        writeFile(themesDir + QStringLiteral("/nord-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#2e3440\"\nforeground = \"#d8dee9\"\naccent = \"#88c0d0\"\n");
        writeFile(themesDir + QStringLiteral("/gruvbox-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#282828\"\nforeground = \"#ebdbb2\"\naccent = \"#d79921\"\n");
        writeFile(themesDir + QStringLiteral("/latte-demo/colors.toml"),
                  "mode = \"light\"\nbackground = \"#eff1f5\"\nforeground = \"#4c4f69\"\naccent = \"#1e66f5\"\nred = \"#d20f39\"\norange = \"#fe640b\"\n");
        writeFile(themesDir + QStringLiteral("/white-demo/colors.toml"),
                  "mode = \"light\"\nbackground = \"#ffffff\"\nforeground = \"#111111\"\naccent = \"#0066cc\"\n");
        writeFile(themesDir + QStringLiteral("/low-contrast-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#242424\"\nforeground = \"#3a3a3a\"\naccent = \"#2c2c2c\"\n");

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSearchDirsForTest({themesDir});
        QVERIFY(themeIds(theme).contains(QStringLiteral("tinyspot")));
        QVERIFY(themeIds(theme).contains(QStringLiteral("omarchy:low-contrast-demo")));

        auto verifyCurrent = [&](const QString &id, const QString &mode) {
            const QString context = id + QStringLiteral(" / ") + mode;
            if (mode == QLatin1String("solid")) {
                QCOMPARE(theme.uiPanelFill().alpha(), 255);
                QCOMPARE(theme.uiSettingsBackground().alpha(), 255);
                QCOMPARE(theme.uiSettingsSidebar().alpha(), 255);
                QCOMPARE(theme.uiSettingsCard().alpha(), 255);
                QCOMPARE(theme.uiCardFill().alpha(), 255);
                QCOMPARE(theme.uiPopoverBackground().alpha(), 255);
            } else {
                const double panelA = theme.uiPanelFill().alphaF();
                QVERIFY2(panelA >= 0.65 && panelA <= 0.801,
                         qPrintable(context + QStringLiteral(" panel alpha ") + QString::number(panelA)));
                const double settingsA = theme.uiSettingsBackground().alphaF();
                QVERIFY2(settingsA >= 0.85 && settingsA <= 0.951,
                         qPrintable(context + QStringLiteral(" settings alpha ") + QString::number(settingsA)));
                const double popoverEffective = testComposite(theme.uiPopoverBackground(), theme.uiPanelFill()).alphaF();
                QVERIFY2(popoverEffective >= 0.92 && popoverEffective <= 0.981,
                         qPrintable(context + QStringLiteral(" popover alpha ") + QString::number(popoverEffective)));
                const double cardEffective = testComposite(theme.uiSettingsCard(), theme.uiSettingsBackground()).alphaF();
                QVERIFY2(cardEffective >= 0.85 && cardEffective <= 0.951,
                         qPrintable(context + QStringLiteral(" card alpha ") + QString::number(cardEffective)));
                const double sidebarEffective = testComposite(theme.uiSettingsSidebar(), theme.uiSettingsBackground()).alphaF();
                QVERIFY2(sidebarEffective >= 0.85 && sidebarEffective <= 0.951,
                         qPrintable(context + QStringLiteral(" sidebar alpha ") + QString::number(sidebarEffective)));
            }

            const QList<QColor> baseSurfaces = {
                testOpaque(theme.uiPanelFill()),
                testOpaque(theme.uiSettingsBackground()),
                testOpaque(theme.uiSettingsSidebar()),
                testOpaque(theme.uiSettingsCard()),
                testOpaque(theme.uiCardFill()),
                testOpaque(theme.uiPopoverBackground()),
            };
            auto checkBase = [&](const QColor &foreground, double minimum, const char *label) {
                for (const QColor &bg : baseSurfaces) {
                    const double ratio = testContrast(foreground, bg);
                    QVERIFY2(ratio >= minimum,
                             qPrintable(context + QLatin1Char(' ') + QLatin1String(label)
                                        + QStringLiteral(" contrast ") + QString::number(ratio, 'f', 2)
                                        + QStringLiteral(" < ") + QString::number(minimum, 'f', 2)));
                }
            };
            checkBase(theme.uiTextPrimary(), 7.0, "primary");
            checkBase(theme.uiTextSecondary(), 4.5, "secondary");
            checkBase(theme.uiTextTertiary(), 4.5, "tertiary");
            checkBase(theme.uiAccent(), 4.5, "accent");
            checkBase(theme.uiWarning(), 4.5, "warning");
            checkBase(theme.uiDanger(), 4.5, "danger");
            const double onAccent = testContrast(theme.uiOnAccent(), theme.uiAccent());
            QVERIFY2(onAccent >= 4.5, qPrintable(context + QStringLiteral(" onAccent ")
                                                + QString::number(onAccent, 'f', 2)));

            if (mode == QLatin1String("frosted")) {
                QList<QColor> extremeSurfaces;
                QList<QColor> extremeTextBackdrops;
                for (const QColor &wall : {QColor(Qt::white), QColor(Qt::black)}) {
                    const QColor panel = testComposite(theme.uiPanelFill(), wall);
                    const QColor settings = testComposite(theme.uiSettingsBackground(), wall);
                    const QColor sidebar = testComposite(theme.uiSettingsSidebar(), settings);
                    const QColor card = testComposite(theme.uiSettingsCard(), settings);
                    const QColor cardFill = testComposite(theme.uiCardFill(), panel);
                    const QColor popover = testComposite(theme.uiPopoverBackground(), panel);
                    extremeSurfaces << panel << settings << sidebar << card << cardFill << popover;
                    extremeTextBackdrops << panel << settings << sidebar << card << cardFill << popover
                                         << testComposite(theme.uiRowSelected(), panel)
                                         << testComposite(theme.uiRowSelectedHover(), panel)
                                         << testComposite(theme.uiSidebarSelection(), sidebar)
                                         << testComposite(theme.uiControlSurface(), card);
                    for (const QColor &surface : {panel, settings, sidebar, card, cardFill, popover}) {
                        extremeTextBackdrops << testComposite(theme.uiRowSelected(), surface)
                                             << testComposite(theme.uiRowSelectedHover(), surface)
                                             << testComposite(theme.uiSidebarSelection(), surface)
                                             << testComposite(theme.uiControlSurface(), surface);
                    }
                }
                auto checkExtreme = [&](const QColor &foreground, double minimum, const char *label,
                                        const QList<QColor> &backdrops) {
                    for (const QColor &bg : backdrops) {
                        const double ratio = testContrast(foreground, bg);
                        QVERIFY2(ratio >= minimum,
                                 qPrintable(context + QLatin1Char(' ') + QLatin1String(label)
                                            + QStringLiteral(" extreme contrast ") + QString::number(ratio, 'f', 2)
                                            + QStringLiteral(" < ") + QString::number(minimum, 'f', 2)));
                    }
                };
                checkExtreme(theme.uiTextPrimary(), 4.5, "primary", extremeTextBackdrops);
                checkExtreme(theme.uiTextSecondary(), 4.0, "secondary", extremeTextBackdrops);
                checkExtreme(theme.uiTextTertiary(), 3.5, "tertiary", extremeTextBackdrops);
                checkExtreme(theme.uiAccent(), 3.0, "accent", extremeSurfaces);
                checkExtreme(theme.uiWarning(), 3.5, "warning", extremeSurfaces);
                checkExtreme(theme.uiDanger(), 3.5, "danger", extremeSurfaces);
            }
        };

        auto verifyAllThemes = [&]() {
            for (const QString &mode : {QStringLiteral("frosted"), QStringLiteral("solid")}) {
                theme.setSurfaceMode(mode);
                const QVariantList options = theme.availableThemes();
                for (const QVariant &value : options) {
                    const QVariantMap map = value.toMap();
                    const QString id = map.value(QStringLiteral("id")).toString();
                    const QVariantMap preview = map.value(QStringLiteral("preview")).toMap();
                    for (const QString &key : {QStringLiteral("bg"), QStringLiteral("surface"),
                                               QStringLiteral("fg"), QStringLiteral("muted"),
                                               QStringLiteral("accent"), QStringLiteral("onAccent"),
                                               QStringLiteral("border"), QStringLiteral("selection")}) {
                        QVERIFY2(preview.contains(key), qPrintable(id + QStringLiteral(" preview missing ") + key));
                        QVERIFY2(QColor(preview.value(key).toString()).isValid(),
                                 qPrintable(id + QStringLiteral(" preview invalid ") + key));
                    }
                    theme.setThemeSelection(id);
                    verifyCurrent(id, mode);
                }
            }
        };
        verifyAllThemes();

        // TinySpot is the default dual-appearance theme; Light/Dark preserve
        // the same geometry and each have their own palette identity.
        theme.setSurfaceMode(QStringLiteral("frosted"));
        theme.setAppearanceMode(QStringLiteral("dark"));
        theme.setThemeSelection(QStringLiteral("tinyspot"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QVERIFY(theme.supportsAppearance());
        QCOMPARE(theme.activeThemeName(), QStringLiteral("TinySpot Dark"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.background().name(), QStringLiteral("#0a0a0a"));
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#e5e5e5")));
        const QColor darkPanel = testOpaque(theme.uiPanelFill());
        const QColor darkAccent = theme.uiAccent();
        for (const QVariant &value : theme.availableThemes()) {
            const QVariantMap map = value.toMap();
            if (map.value(QStringLiteral("id")).toString() != QStringLiteral("tinyspot"))
                continue;
            const QVariantMap preview = map.value(QStringLiteral("preview")).toMap();
            QCOMPARE(preview.value(QStringLiteral("accent")).toString(), theme.uiAccent().name());
            QCOMPARE(preview.value(QStringLiteral("fg")).toString(), theme.uiTextPrimary().name());
            QCOMPARE(preview.value(QStringLiteral("muted")).toString(), theme.uiTextSecondary().name());
            break;
        }
        theme.setAppearanceMode(QStringLiteral("light"));
        QVERIFY(theme.light());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QCOMPARE(theme.activeThemeName(), QStringLiteral("TinySpot Light"));
        QCOMPARE(theme.background().name(), QStringLiteral("#ffffff"));
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#171717")));
        QVERIFY(darkPanel != testOpaque(theme.uiPanelFill()));
        QVERIFY(darkAccent != theme.uiAccent());

        // Imported single-appearance themes keep their native appearance.
        theme.setThemeSelection(QStringLiteral("omarchy:catppuccin-demo"));
        QVERIFY(!theme.light());
        QVERIFY(!theme.supportsAppearance());

        // Surface preference is independent of theme selection and appearance.
        theme.setSurfaceMode(QStringLiteral("solid"));
        theme.setThemeSelection(QStringLiteral("tinyspot"));
        QVERIFY(theme.light());
        QCOMPARE(theme.uiPanelFill().alpha(), 255);
        theme.setSurfaceMode(QStringLiteral("frosted"));
        QVERIFY(theme.uiPanelFill().alpha() < 255);

        // TinySpot "system" appearance follows the Omarchy colors.toml light/dark mode.
        const QString lightSystemTheme = dir.filePath(QStringLiteral("system-light.toml"));
        writeFile(lightSystemTheme,
                  "mode = \"light\"\nbackground = \"#eff1f5\"\nforeground = \"#4c4f69\"\naccent = \"#1e66f5\"\n");
        Theme systemTheme(lightSystemTheme);
        systemTheme.setAppearanceMode(QStringLiteral("system"));
        systemTheme.setThemeSelection(QStringLiteral("tinyspot"));
        QVERIFY(systemTheme.light());
        QCOMPARE(systemTheme.activeThemeName(), QStringLiteral("TinySpot Light"));

        // Optional live check for every installed Omarchy theme on this machine.
        if (QDir(QStringLiteral("/usr/share/omarchy/themes")).exists()) {
            theme.setThemeSearchDirsForTest({QStringLiteral("/usr/share/omarchy/themes")});
            verifyAllThemes();
        }
    }

    void qmlThemePickerPreviewsSurfaceAppearanceAndReset() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const bool hadCfg = qEnvironmentVariableIsSet("XDG_CONFIG_HOME");
        const QByteArray prevCfg = qgetenv("XDG_CONFIG_HOME");
        auto restoreCfg = qScopeGuard([&]() {
            if (hadCfg) qputenv("XDG_CONFIG_HOME", prevCfg); else qunsetenv("XDG_CONFIG_HOME");
        });
        qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());

        const QString themesDir = dir.filePath(QStringLiteral("themes"));
        writeFile(themesDir + QStringLiteral("/catppuccin-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#1e1e2e\"\nforeground = \"#cdd6f4\"\naccent = \"#89b4fa\"\n");
        writeFile(themesDir + QStringLiteral("/nord-demo/colors.toml"),
                  "mode = \"dark\"\nbackground = \"#2e3440\"\nforeground = \"#d8dee9\"\naccent = \"#88c0d0\"\n");

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSearchDirsForTest({themesDir});
        Backend backend(QStringLiteral("software"));
        theme.setAppearanceMode(backend.appearanceMode());
        theme.setSurfaceMode(backend.surfaceMode());
        theme.setThemeSelection(backend.themeId());
        theme.setRadiusOverride(backend.cornerRadiusOverride());
        QObject::connect(&backend, &Backend::themeSettingChanged, &theme, &Theme::setThemeSelection);
        QObject::connect(&backend, &Backend::appearanceSettingChanged, &theme, &Theme::setAppearanceMode);
        QObject::connect(&backend, &Backend::surfaceSettingChanged, &theme, &Theme::setSurfaceMode);
        QObject::connect(&backend, &Backend::cornerRadiusSettingChanged, &theme, &Theme::setRadiusOverride);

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
        settingsView->setProperty("activeTab", 1);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsScrollPane")) != nullptr);
        auto *paneScroll = win->findChild<QQuickItem *>(QStringLiteral("settingsScrollPane"));
        QTest::qWait(120);

        auto findTile = [&](const QString &id) -> QQuickItem * {
            QList<QQuickItem *> stack{settingsView};
            while (!stack.isEmpty()) {
                QQuickItem *item = stack.takeLast();
                if (!item)
                    continue;
                const QVariant opt = item->property("option");
                if (opt.isValid()) {
                    const QVariantMap map = opt.toMap();
                    if (map.value(QStringLiteral("id")).toString() == id)
                        return item;
                }
                const auto children = item->childItems();
                for (QQuickItem *child : children)
                    stack.push_back(child);
            }
            return nullptr;
        };
        auto tileProperty = [&](const QString &id, const char *property) -> QVariant {
            QQuickItem *tile = findTile(id);
            return tile ? tile->property(property) : QVariant();
        };
        auto clickItem = [&](QQuickItem *item) {
            QVERIFY(item != nullptr);
            const QPointF pt = item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0));
            QVERIFY2(pt.y() >= 0 && pt.y() <= win->height(),
                     qPrintable(QStringLiteral("item center y %1 outside window %2").arg(pt.y()).arg(win->height())));
            QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, pt.toPoint());
        };
        auto scrollToItem = [&](QQuickItem *item, double targetY = 150.0) {
            QVERIFY(item != nullptr);
            QObject *contentObj = paneScroll->property("contentItem").value<QObject *>();
            auto *content = qobject_cast<QQuickItem *>(contentObj);
            QVERIFY(content != nullptr);
            const double itemY = item->mapToItem(content, QPointF(0, 0)).y();
            const double maxY = qMax(0.0, paneScroll->property("contentHeight").toDouble()
                                               - paneScroll->height());
            paneScroll->setProperty("contentY", qBound(0.0, itemY - targetY, maxY));
            QTest::qWait(120);
        };
        auto imageDiff = [](const QImage &a, const QImage &b) {
            if (a.size() != b.size() || a.isNull() || b.isNull())
                return -1;
            const QImage ia = a.convertToFormat(QImage::Format_ARGB32);
            const QImage ib = b.convertToFormat(QImage::Format_ARGB32);
            int diff = 0;
            for (int y = 0; y < ia.height(); y += 3) {
                for (int x = 0; x < ia.width(); x += 3) {
                    if (ia.pixel(x, y) != ib.pixel(x, y))
                        ++diff;
                }
            }
            return diff;
        };

        // Theme picker tiles expose resolved preview palettes and selection state.
        QQuickItem *tinyTile = findTile(QStringLiteral("tinyspot"));
        QVERIFY(tinyTile != nullptr);
        QTRY_VERIFY(tinyTile->property("selected").toBool());
        const QVariantMap tinyPreview = tinyTile->property("preview").toMap();
        QVERIFY(tinyPreview.contains(QStringLiteral("bg")));
        QVERIFY(tinyPreview.contains(QStringLiteral("surface")));
        QVERIFY(tinyPreview.contains(QStringLiteral("accent")));
        QVERIFY(tinyPreview.contains(QStringLiteral("selection")));
        QVERIFY(findTile(QStringLiteral("system")) != nullptr);
        QVERIFY(findTile(QStringLiteral("dark")) != nullptr);
        QVERIFY(findTile(QStringLiteral("reui")) == nullptr);
        QVERIFY(findTile(QStringLiteral("reui-dark")) == nullptr);
        QVERIFY(findTile(QStringLiteral("omarchy:catppuccin-demo")) != nullptr);
        QVERIFY(findTile(QStringLiteral("omarchy:nord-demo")) != nullptr);
        auto *applyDesktop = win->findChild<QQuickItem *>(QStringLiteral("applyDesktopLink"));
        QVERIFY(applyDesktop != nullptr);
        QTRY_VERIFY(!applyDesktop->isVisible());

        // Selecting a theme updates its preview selection, actual theme tokens,
        // settings persistence and rendered pixels without moving the scroll pane.
        QQuickItem *catTile = findTile(QStringLiteral("omarchy:catppuccin-demo"));
        QVERIFY(catTile != nullptr);
        const QVariantMap catPreview = catTile->property("preview").toMap();
        QVERIFY(catPreview.value(QStringLiteral("bg")).toString()
                != tinyPreview.value(QStringLiteral("bg")).toString());
        scrollToItem(catTile);
        QImage beforeTheme = win->grabWindow();
        clickItem(catTile);
        QTRY_COMPARE(backend.themeId(), QStringLiteral("omarchy:catppuccin-demo"));
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("omarchy:catppuccin-demo"));
        QTRY_VERIFY(tileProperty(QStringLiteral("omarchy:catppuccin-demo"), "selected").toBool());
        QVERIFY(!tileProperty(QStringLiteral("tinyspot"), "selected").toBool());
        QTest::qWait(120);
        QImage afterTheme = win->grabWindow();
        QVERIFY2(imageDiff(beforeTheme, afterTheme) > 500, "Theme change did not repaint the Settings surface");
        QTRY_VERIFY(applyDesktop->isVisible());

        // Surface preference changes to solid (fully opaque) and persists across themes.
        paneScroll->setProperty("contentY", 0.0);
        QTest::qWait(120);
        auto *solidChip = win->findChild<QQuickItem *>(QStringLiteral("surfaceSolidChip"));
        auto *frostedChip = win->findChild<QQuickItem *>(QStringLiteral("surfaceFrostedChip"));
        QVERIFY(solidChip != nullptr);
        QVERIFY(frostedChip != nullptr);
        clickItem(solidChip);
        QTRY_COMPARE(backend.surfaceMode(), QStringLiteral("solid"));
        QTRY_COMPARE(theme.surfaceMode(), QStringLiteral("solid"));
        QTRY_COMPARE(theme.uiPanelFill().alpha(), 255);
        QTRY_VERIFY(solidChip->property("active").toBool());
        QVERIFY(!frostedChip->property("active").toBool());
        QVERIFY(theme.uiSettingsBackground().alpha() == 255);
        QVERIFY(theme.uiSettingsCard().alpha() == 255);
        QVERIFY(theme.uiPopoverBackground().alpha() == 255);

        QTRY_VERIFY(findTile(QStringLiteral("dark")) != nullptr);
        QQuickItem *darkTile = findTile(QStringLiteral("dark"));
        QVERIFY(darkTile != nullptr);
        scrollToItem(darkTile);
        clickItem(darkTile);
        QTRY_COMPARE(backend.themeId(), QStringLiteral("dark"));
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("dark"));
        QCOMPARE(backend.surfaceMode(), QStringLiteral("solid"));
        QCOMPARE(theme.uiPanelFill().alpha(), 255);
        QTRY_VERIFY(!applyDesktop->isVisible());

        QQuickItem *tinyTileAgain = findTile(QStringLiteral("tinyspot"));
        QVERIFY(tinyTileAgain != nullptr);
        scrollToItem(tinyTileAgain);
        clickItem(tinyTileAgain);
        QTRY_COMPARE(backend.themeId(), QStringLiteral("tinyspot"));
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));

        paneScroll->setProperty("contentY", 0.0);
        QTest::qWait(100);
        frostedChip = win->findChild<QQuickItem *>(QStringLiteral("surfaceFrostedChip"));
        QVERIFY(frostedChip != nullptr);
        clickItem(frostedChip);
        QTRY_COMPARE(backend.surfaceMode(), QStringLiteral("frosted"));
        QTRY_COMPARE(theme.surfaceMode(), QStringLiteral("frosted"));
        QVERIFY(theme.uiPanelFill().alpha() < 255);
        QVERIFY(theme.uiPanelFill().alphaF() >= 0.65);
        QVERIFY(theme.uiPanelFill().alphaF() <= 0.801);

        // Appearance Light/Dark only applies to TinySpot (and avoids pretending
        // to recolor single-appearance imported themes).
        auto *lightChip = win->findChild<QQuickItem *>(QStringLiteral("appearanceLightChip"));
        auto *darkChip = win->findChild<QQuickItem *>(QStringLiteral("appearanceDarkChip"));
        QVERIFY(lightChip != nullptr);
        QVERIFY(darkChip != nullptr);
        QTRY_VERIFY(lightChip->isEnabled());
        QTRY_VERIFY(findTile(QStringLiteral("tinyspot")) != nullptr);
        const QString darkPreviewBg = tileProperty(QStringLiteral("tinyspot"), "preview")
                                          .toMap().value(QStringLiteral("bg")).toString();
        clickItem(lightChip);
        QTRY_COMPARE(backend.appearanceMode(), QStringLiteral("light"));
        QTRY_COMPARE(theme.appearanceMode(), QStringLiteral("light"));
        QTRY_VERIFY(theme.light());
        QCOMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QCOMPARE(theme.activeThemeName(), QStringLiteral("TinySpot Light"));
        QTRY_VERIFY(tileProperty(QStringLiteral("tinyspot"), "preview")
                        .toMap().value(QStringLiteral("bg")).toString() != darkPreviewBg);

        QTRY_VERIFY(findTile(QStringLiteral("omarchy:catppuccin-demo")) != nullptr);
        QQuickItem *catTile2 = findTile(QStringLiteral("omarchy:catppuccin-demo"));
        QVERIFY(catTile2 != nullptr);
        scrollToItem(catTile2);
        clickItem(catTile2);
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("omarchy:catppuccin-demo"));
        QTRY_VERIFY(!theme.light());
        QTRY_VERIFY(!theme.supportsAppearance());
        QTRY_VERIFY(!lightChip->isEnabled());
        QTRY_VERIFY(!darkChip->isEnabled());

        // Omarchy theme search filters live and Escape clears the query first.
        paneScroll->setProperty("contentY", paneScroll->property("contentHeight").toDouble());
        QTest::qWait(120);
        auto *themeSearch = win->findChild<QQuickItem *>(QStringLiteral("themeSearchInput"));
        QVERIFY(themeSearch != nullptr);
        themeSearch->forceActiveFocus();
        QTRY_VERIFY(themeSearch->hasActiveFocus());
        for (const QChar ch : QStringLiteral("nord"))
            QTest::keyClick(win, Qt::Key(ch.toUpper().unicode()));
        QTRY_COMPARE(settingsView->property("themeSearchQuery").toString(), QStringLiteral("nord"));
        QTRY_COMPARE(settingsView->property("omarchyThemeOptions").toList().size(), 1);
        QTRY_VERIFY(findTile(QStringLiteral("omarchy:nord-demo")) != nullptr);
        QTRY_VERIFY(findTile(QStringLiteral("omarchy:catppuccin-demo")) == nullptr);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_COMPARE(settingsView->property("themeSearchQuery").toString(), QString());
        QTRY_COMPARE(settingsView->property("omarchyThemeOptions").toList().size(), 2);
        QTRY_VERIFY(findTile(QStringLiteral("omarchy:catppuccin-demo")) != nullptr);
        QVERIFY(backend.settingsOpen());

        // Clicking Back to TinySpot restores the preferred Light variant.
        paneScroll->setProperty("contentY", 0.0);
        QTest::qWait(100);
        tinyTile = findTile(QStringLiteral("tinyspot"));
        QVERIFY(tinyTile != nullptr);
        clickItem(tinyTile);
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QTRY_VERIFY(theme.light());
        QTRY_VERIFY(lightChip->isEnabled());
        clickItem(darkChip);
        QTRY_COMPARE(backend.appearanceMode(), QStringLiteral("dark"));
        QTRY_VERIFY(!theme.light());
        auto *systemChip = win->findChild<QQuickItem *>(QStringLiteral("appearanceSystemChip"));
        QVERIFY(systemChip != nullptr);
        clickItem(systemChip);
        QTRY_COMPARE(backend.appearanceMode(), QStringLiteral("system"));
        QTRY_COMPARE(theme.appearanceMode(), QStringLiteral("system"));
        QCOMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));

        // Keyboard activation works on theme tiles.
        QTRY_VERIFY(findTile(QStringLiteral("light")) != nullptr);
        QQuickItem *lightTile = findTile(QStringLiteral("light"));
        QVERIFY(lightTile != nullptr);
        scrollToItem(lightTile);
        lightTile->forceActiveFocus();
        QTRY_VERIFY(lightTile->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Space);
        QTRY_COMPARE(backend.themeId(), QStringLiteral("light"));
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("light"));

        // Reset appearance restores appearance fields only, preserving general/search settings.
        backend.setShowApps(false);
        backend.setGoogleSearchEnabled(true);
        backend.setThemeId(QStringLiteral("omarchy:catppuccin-demo"));
        backend.setAppearanceMode(QStringLiteral("light"));
        backend.setSurfaceMode(QStringLiteral("solid"));
        backend.setCornerRadiusOverride(8);
        backend.setCompactRows(true);
        backend.setShowIcons(false);
        backend.setShowSectionHeaders(false);
        backend.setShowFooterStrip(false);
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("omarchy:catppuccin-demo"));
        auto *resetButton = win->findChild<QQuickItem *>(QStringLiteral("resetAppearanceButton"));
        QVERIFY(resetButton != nullptr);
        scrollToItem(resetButton, 320.0);
        clickItem(resetButton);
        QTRY_COMPARE(backend.themeId(), QStringLiteral("tinyspot"));
        QTRY_COMPARE(backend.appearanceMode(), QStringLiteral("dark"));
        QTRY_COMPARE(backend.surfaceMode(), QStringLiteral("frosted"));
        QCOMPARE(backend.cornerRadiusOverride(), -1);
        QVERIFY(!backend.compactRows());
        QVERIFY(backend.showIcons());
        QVERIFY(backend.showSectionHeaders());
        QVERIFY(backend.showFooterStrip());
        QTRY_COMPARE(theme.activeThemeId(), QStringLiteral("tinyspot"));
        QTRY_VERIFY(!theme.light());
        QTRY_VERIFY(theme.uiPanelFill().alpha() < 255);
        QVERIFY(!backend.showApps());
        QVERIFY(backend.googleSearchEnabled());
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("settingsStatusNote")) != nullptr);
        auto *statusNote = win->findChild<QQuickItem *>(QStringLiteral("settingsStatusNote"));
        QTRY_VERIFY(statusNote->isVisible());
        QTRY_VERIFY(statusNote->property("message").toString().contains(QStringLiteral("Appearance reset")));

        QCOMPARE(g_qmlWarnings, 0);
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

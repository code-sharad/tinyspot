#include "backend.h"
#include "file_index.h"
#include "hyprland.h"
#include "icon_provider.h"
#include "ipc.h"
#include "omarchy_controls.h"
#include "theme.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>
#include <QtGlobal>
#include <algorithm>

namespace {

int g_qmlWarnings = 0;
QtMessageHandler g_prevHandler = nullptr;

void warningCounter(QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
        if (msg.contains(QLatin1String("QML"), Qt::CaseInsensitive) ||
            msg.contains(QLatin1String("qrc:/Main.qml"), Qt::CaseInsensitive)) {
            ++g_qmlWarnings;
        }
    }
    if (g_prevHandler)
        g_prevHandler(type, ctx, msg);
}

QStringList textValuesUnder(QObject *root) {
    QStringList out;
    auto *rootItem = qobject_cast<QQuickItem *>(root);
    if (!rootItem)
        return out;
    QList<QQuickItem *> stack = rootItem->childItems();
    while (!stack.isEmpty()) {
        QQuickItem *item = stack.takeLast();
        const QVariant value = item->property("text");
        if (value.isValid() && !value.toString().isEmpty())
            out.push_back(value.toString());
        stack.append(item->childItems());
    }
    return out;
}

QList<QQuickItem *> visualItemsUnder(QQuickItem *root, const QString &name) {
    QList<QQuickItem *> out;
    if (!root)
        return out;
    const QList<QQuickItem *> children = root->childItems();
    for (QQuickItem *child : children) {
        if (child->objectName() == name)
            out.push_back(child);
        out.append(visualItemsUnder(child, name));
    }
    return out;
}

} // namespace

class LauncherTests : public QObject {
    Q_OBJECT

private slots:
    void sampleDatasetAndFiltering() {
        Backend b;
        QCOMPARE(b.resultCount(), 8);
        QCOMPARE(b.selectedIndex(), 0);
        QCOMPARE(b.selectedEntryId(), QStringLiteral("worktree:atlas-fix-login"));
        QVERIFY(b.showFooterStrip());
        b.setShowFooterStrip(false);
        QVERIFY(!b.showFooterStrip());
        b.setShowFooterStrip(true);

        b.setQuery(QStringLiteral("atl"));
        QCOMPARE(b.resultCount(), 2);
        QCOMPARE(b.selectedEntryId(), QStringLiteral("worktree:atlas-fix-login"));

        b.setQuery(QStringLiteral("atl main"));
        QCOMPARE(b.resultCount(), 1);
        QCOMPARE(b.selectedEntryId(), QStringLiteral("worktree:atlas-main"));

        b.setQuery(QStringLiteral("PDF"));
        QCOMPARE(b.resultCount(), 1);
        QCOMPARE(b.selectedEntryId(), QStringLiteral("file:invoice-q4"));

        b.setQuery(QStringLiteral("zzzzzz"));
        QCOMPARE(b.resultCount(), 0);
        QCOMPARE(b.selectedEntryId(), QString());
    }

    void selectionWrapAndActionsDrawer() {
        Backend b;
        b.moveSelection(-1);
        QCOMPARE(b.selectedIndex(), 7);
        b.moveSelection(1);
        QCOMPARE(b.selectedIndex(), 0);
        b.moveSelection(1);
        QCOMPARE(b.selectedIndex(), 1);

        b.setSelectedIndex(0);
        b.openActions();
        QVERIFY(b.actionsOpen());
        QCOMPARE(b.actionCount(), 5);

        b.setActionQuery(QStringLiteral("term"));
        QCOMPARE(b.actionCount(), 1);

        // First Escape closes action drawer without dismissing.
        int dismissed = 0;
        connect(&b, &Backend::dismissRequested, this, [&]() { ++dismissed; });
        b.pressEscape();
        QVERIFY(!b.actionsOpen());
        QCOMPARE(dismissed, 0);

        // Second Escape dismisses the palette.
        b.pressEscape();
        QCOMPARE(dismissed, 1);
    }

    void nightLightAndWordDeleteAndPaste() {
        Backend b;
        b.setQuery(QStringLiteral("night light"));
        QCOMPARE(b.resultCount(), 1);
        QVERIFY(!b.nightLightOn());
        b.activate();
        QVERIFY(b.nightLightOn());

        b.resetForOpen();
        b.appendNormalizedText(QStringLiteral("atlas\nmain"));
        QCOMPARE(b.query(), QStringLiteral("atlas main"));
        QCOMPARE(b.resultCount(), 1);
        b.backspaceWord();
        QCOMPARE(b.query(), QStringLiteral("atlas "));
    }

    void hundredCyclesAndPercentiles() {
        Backend b;
        for (int i = 0; i < 100; ++i) {
            b.resetForOpen();
            QCOMPARE(b.query(), QString());
            QVERIFY(!b.actionsOpen());
            b.setQuery(QStringLiteral("atl"));
            QCOMPARE(b.resultCount(), 2);
            b.moveSelection(1);
            QCOMPARE(b.selectedEntryId(), QStringLiteral("worktree:atlas-main"));
            b.pressEscape();
        }
        QVector<quint64> samples;
        for (quint64 i = 1; i <= 100; ++i)
            samples.push_back(i * 1000);
        QCOMPARE(Backend::percentileUs(samples, 50), quint64(50000));
        QCOMPARE(Backend::percentileUs(samples, 95), quint64(95000));
    }

    void themeParsesOmarchyColorsToml() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString file = dir.filePath(QStringLiteral("colors.toml"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Text));
        f.write("mode = \"light\"\naccent = \"#1e66f5\" # blue\nbackground = #eff1f5\nforeground = \"#4c4f69\"\n");
        f.close();

        Theme theme(file);
        QVERIFY(theme.light());
        QCOMPARE(theme.accent(), QColor(QStringLiteral("#1e66f5")));
        QCOMPARE(theme.background().name(), QStringLiteral("#eff1f5"));
        QCOMPARE(theme.background().alpha(), 219);
        QCOMPARE(theme.foreground(), QColor(QStringLiteral("#4c4f69")));
    }

    void actionShortcutsWorkViaAltWithoutBreakingFilter() {
        Backend b;
        b.setQuery(QStringLiteral("chrome"));
        QCOMPARE(b.resultCount(), 1);
        b.openActions();
        QVERIFY(b.actionsOpen());

        // Plain typing still filters the action list instead of firing prematurely.
        b.setActionQuery(QStringLiteral("inc"));
        QCOMPARE(b.actionCount(), 1);
        QVERIFY(b.actionsOpen());

        // Alt+I executes incognito immediately.
        QVERIFY(b.triggerActionShortcut(QStringLiteral("I")));
        QCOMPARE(b.lastOutcome(), QStringLiteral("window:chrome:new-incognito"));
        QVERIFY(!b.actionsOpen());

        // Alt+N works even when the action filter would have hidden it.
        b.openActions();
        b.setActionQuery(QStringLiteral("inc"));
        QVERIFY(b.triggerActionShortcut(QStringLiteral("n")));
        QCOMPARE(b.lastOutcome(), QStringLiteral("window:chrome:new-window"));
        QVERIFY(!b.actionsOpen());
    }

    void iconProviderRasterizesAntialiasedIconsAndTiles() {
        IconImageProvider provider;
        QSize reported;

        // 16 logical-pixel icon requested at 1.25x (20 physical pixels).
        const QImage icon = provider.requestImage(
                QStringLiteral("icon/moon/16/ffffffff/2.00"), &reported, QSize(20, 20));
        QCOMPARE(icon.size(), QSize(20, 20));
        QCOMPARE(reported, QSize(20, 20));
        int iconPartial = 0;
        int iconOpaque = 0;
        for (int y = 0; y < icon.height(); ++y) {
            for (int x = 0; x < icon.width(); ++x) {
                const int alpha = qAlpha(icon.pixel(x, y));
                if (alpha == 255)
                    ++iconOpaque;
                else if (alpha > 0)
                    ++iconPartial;
            }
        }
        QVERIFY(iconOpaque > 20);
        QVERIFY2(iconPartial > 20, "icon edges must be antialiased");

        // 26 logical-pixel gradient tile at 1.25x (33 physical pixels).
        const QImage tile = provider.requestImage(
                QStringLiteral("tile/gear/ffffad42/ffff8600/26/0.2600/33ffffff/1.00/0.6000/ffffffff/2.00"),
                &reported, QSize(33, 33));
        QCOMPARE(tile.size(), QSize(33, 33));
        QCOMPARE(reported, QSize(33, 33));
        QCOMPARE(qAlpha(tile.pixel(0, 0)), 0);
        bool cornerAntialiased = false;
        int tilePartial = 0;
        int whiteGlyphPixels = 0;
        for (int y = 0; y < tile.height(); ++y) {
            for (int x = 0; x < tile.width(); ++x) {
                const QRgb pixel = tile.pixel(x, y);
                const int alpha = qAlpha(pixel);
                if (alpha > 0 && alpha < 255) {
                    ++tilePartial;
                    if (x < 8 && y < 8)
                        cornerAntialiased = true;
                }
                if (alpha > 240 && qRed(pixel) > 240 && qGreen(pixel) > 240 && qBlue(pixel) > 240)
                    ++whiteGlyphPixels;
            }
        }
        QVERIFY2(cornerAntialiased, "rounded gradient corners must be antialiased");
        QVERIFY(tilePartial > 100);
        QVERIFY(whiteGlyphPixels > 20);
        // Top-center border pixel carries the 20% white rim (premultiplied 51/255).
        const QRgb topBorder = tile.pixel(16, 0);
        QCOMPARE(qAlpha(topBorder), 51);
        QCOMPARE(qRed(topBorder), 51);
        QCOMPARE(qGreen(topBorder), 51);
        QCOMPARE(qBlue(topBorder), 51);

        // Scroll-thumb pills keep antialiased rounded caps at fractional scale.
        const QImage pill = provider.requestImage(
                QStringLiteral("pill/ffffffff/4.00/40.00"), &reported, QSize(5, 50));
        QCOMPARE(pill.size(), QSize(5, 50));
        QCOMPARE(reported, QSize(5, 50));
        int pillPartial = 0;
        for (int y = 0; y < pill.height(); ++y) {
            for (int x = 0; x < pill.width(); ++x) {
                const int alpha = qAlpha(pill.pixel(x, y));
                if (alpha > 0 && alpha < 255)
                    ++pillPartial;
            }
        }
        QVERIFY2(pillPartial > 10, "scroll thumb caps must be antialiased");
        QVERIFY(qAlpha(pill.pixel(0, 0)) > 0 && qAlpha(pill.pixel(0, 0)) < 255);
        QCOMPARE(qAlpha(pill.pixel(2, 25)), 255);
        QVERIFY(provider.requestImage(QStringLiteral("pill/ffffffff/0/40"), &reported,
                                      QSize(5, 50)).isNull());

        QVERIFY(provider.requestImage(QStringLiteral("bogus"), &reported, QSize(10, 10)).isNull());
    }

    void iconProviderRasterizesDimensionalArtwork() {
        IconImageProvider provider;
        QSize reported;
        const QStringList names = {
            QStringLiteral("folder"), QStringLiteral("image"), QStringLiteral("file-pdf"),
            QStringLiteral("video-camera"), QStringLiteral("file-text"),
            QStringLiteral("music-notes"), QStringLiteral("code"), QStringLiteral("archive"),
            QStringLiteral("clipboard"), QStringLiteral("text-align-left"),
            QStringLiteral("gear"), QStringLiteral("moon"), QStringLiteral("palette"),
            QStringLiteral("branch"), QStringLiteral("window"), QStringLiteral("terminal"),
            QStringLiteral("apps"), QStringLiteral("bookmark"), QStringLiteral("calculator"),
            QStringLiteral("face"), QStringLiteral("search"), QStringLiteral("file"),
            QStringLiteral("screenshot-window"), QStringLiteral("screenshot-fullscreen"),
            QStringLiteral("screen-recording"), QStringLiteral("stop-recording"),
            QStringLiteral("microphone"), QStringLiteral("speaker"), QStringLiteral("wifi"),
            QStringLiteral("bluetooth"), QStringLiteral("touchpad"), QStringLiteral("wallpaper"),
            QStringLiteral("color-picker"), QStringLiteral("window-gaps"),
            QStringLiteral("window-transparency"), QStringLiteral("workspace-layout"),
            QStringLiteral("suspend"), QStringLiteral("reminder"),
        };
        QImage pdfImage;
        QImage imageFileIcon;
        QImage gearImage;
        for (const QString &name : names) {
            const QImage image = provider.requestImage(
                    QStringLiteral("mini/%1/26.00").arg(name), &reported, QSize(52, 52));
            QVERIFY2(!image.isNull(), qPrintable(name));
            QCOMPARE(image.size(), QSize(52, 52));
            QCOMPARE(reported, QSize(52, 52));
            int visible = 0;
            int partial = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    const int alpha = qAlpha(image.pixel(x, y));
                    if (alpha == 255)
                        ++visible;
                    else if (alpha > 0) {
                        ++visible;
                        ++partial;
                    }
                }
            }
            QVERIFY2(visible > 200, qPrintable(name));
            QVERIFY2(partial > 10, qPrintable(name));
            if (name == QLatin1String("file-pdf"))
                pdfImage = image;
            else if (name == QLatin1String("image"))
                imageFileIcon = image;
            else if (name == QLatin1String("gear"))
                gearImage = image;
        }
        QVERIFY(!gearImage.isNull());

        // Each new system-action key must render its own artwork, never the gear fallback.
        const QStringList systemActionIcons = {
            QStringLiteral("screenshot-window"), QStringLiteral("screenshot-fullscreen"),
            QStringLiteral("screen-recording"), QStringLiteral("stop-recording"),
            QStringLiteral("microphone"), QStringLiteral("speaker"), QStringLiteral("wifi"),
            QStringLiteral("bluetooth"), QStringLiteral("touchpad"), QStringLiteral("wallpaper"),
            QStringLiteral("color-picker"), QStringLiteral("window-gaps"),
            QStringLiteral("window-transparency"), QStringLiteral("workspace-layout"),
            QStringLiteral("suspend"), QStringLiteral("reminder"),
        };
        for (const QString &name : systemActionIcons) {
            const QImage image = provider.requestImage(
                    QStringLiteral("mini/%1/26.00").arg(name), &reported, QSize(52, 52));
            QVERIFY2(!image.isNull(), qPrintable(name));
            int differing = 0;
            for (int y = 0; y < image.height(); ++y) {
                for (int x = 0; x < image.width(); ++x) {
                    if (image.pixel(x, y) != gearImage.pixel(x, y))
                        ++differing;
                }
            }
            QVERIFY2(differing > 200, qPrintable(name + QStringLiteral(" must not use gear fallback")));
        }

        // Distinct artwork carries its own color identity instead of one shared generic glyph.
        bool pdfHasRed = false;
        for (int y = 0; y < pdfImage.height() && !pdfHasRed; ++y) {
            for (int x = 0; x < pdfImage.width(); ++x) {
                const QRgb pixel = pdfImage.pixel(x, y);
                if (qAlpha(pixel) > 240 && qRed(pixel) > 200 && qGreen(pixel) < 100 && qBlue(pixel) < 100) {
                    pdfHasRed = true;
                    break;
                }
            }
        }
        QVERIFY2(pdfHasRed, "PDF icon should show its red badge");
        bool imageHasBlueAndGreen = false;
        for (int y = 0; y < imageFileIcon.height() && !imageHasBlueAndGreen; ++y) {
            bool blue = false;
            bool green = false;
            for (int x = 0; x < imageFileIcon.width(); ++x) {
                const QRgb pixel = imageFileIcon.pixel(x, y);
                if (qAlpha(pixel) < 240)
                    continue;
                if (qBlue(pixel) > 170 && qRed(pixel) < 140)
                    blue = true;
                if (qGreen(pixel) > 130 && qRed(pixel) < 180)
                    green = true;
            }
            if (blue && green)
                imageHasBlueAndGreen = true;
        }
        QVERIFY2(imageHasBlueAndGreen, "Image icon should keep sky and landscape colors");

        // Unknown names fall back to a visible gear; malformed requests stay null.
        const QImage fallback = provider.requestImage(
                QStringLiteral("mini/missing/26.00"), &reported, QSize(26, 26));
        QCOMPARE(fallback.size(), QSize(26, 26));
        QVERIFY(!fallback.isNull());
        QVERIFY(provider.requestImage(QStringLiteral("mini/folder/bad"), &reported,
                                      QSize(26, 26)).isNull());
    }

    void fileAndClipboardRowsUseDimensionalTypeIconsAndCleanDetails() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.filePath(QStringLiteral("indexed"));
        QVERIFY(QDir().mkpath(root + QStringLiteral("/atlas-folder")));
        const QStringList fileNames = {
            QStringLiteral("atlas-cover.png"), QStringLiteral("atlas-brief.pdf"),
            QStringLiteral("atlas-demo.mp4"), QStringLiteral("atlas-notes.docx"),
            QStringLiteral("atlas-intro.wav"), QStringLiteral("atlas-main.ts"),
            QStringLiteral("atlas-assets.zip"), QStringLiteral("atlas-mystery.xyz"),
        };
        for (const QString &name : fileNames) {
            QFile f(root + QLatin1Char('/') + name);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
        }

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        backend.hyprland()->setTestMode(true);
        backend.hyprland()->setSnapshot({}, {});
        backend.omarchyControls()->setStateForTest({false, false, 0, {}});
        backend.setLaunchDisabledForTest(true);
        backend.setSyncBookmarksForTest(true);
        backend.setSettingsConfigPathForTest(dir.filePath(QStringLiteral("settings.json")));
        backend.setWorktreeConfigPathForTest(dir.filePath(QStringLiteral("worktrees.json")));
        backend.setUsageStatePathForTest(dir.filePath(QStringLiteral("usage.json")));
        backend.setClipboardHistoryPathForTest(dir.filePath(QStringLiteral("clipboard.json")));
        backend.setFileIndexSnapshotForTest(FileIndex::build({root}));

        backend.setQuery(QStringLiteral("f atlas"));
        QVERIFY(backend.fileMode());
        const QVariantList rows = backend.results();
        QCOMPARE(rows.size(), 9);
        QHash<QString, QVariantMap> byTitle;
        for (const QVariant &v : rows) {
            const QVariantMap row = v.toMap();
            byTitle.insert(row.value(QStringLiteral("primaryTitle")).toString(), row);
        }
        struct Expected {
            QString title;
            QString iconName;
            QString shortLabel;
            QString typeLabel;
        };
        const QVector<Expected> expected = {
            {QStringLiteral("atlas-folder"), QStringLiteral("folder"), QStringLiteral("folder"), QStringLiteral("Folder")},
            {QStringLiteral("atlas-cover.png"), QStringLiteral("image"), QStringLiteral("image"), QStringLiteral("Image")},
            {QStringLiteral("atlas-brief.pdf"), QStringLiteral("file-pdf"), QStringLiteral("pdf"), QStringLiteral("PDF document")},
            {QStringLiteral("atlas-demo.mp4"), QStringLiteral("video-camera"), QStringLiteral("video"), QStringLiteral("Video")},
            {QStringLiteral("atlas-notes.docx"), QStringLiteral("file-text"), QStringLiteral("document"), QStringLiteral("Document")},
            {QStringLiteral("atlas-intro.wav"), QStringLiteral("music-notes"), QStringLiteral("audio"), QStringLiteral("Audio")},
            {QStringLiteral("atlas-main.ts"), QStringLiteral("code"), QStringLiteral("code"), QStringLiteral("Code")},
            {QStringLiteral("atlas-assets.zip"), QStringLiteral("archive"), QStringLiteral("archive"), QStringLiteral("Archive")},
            {QStringLiteral("atlas-mystery.xyz"), QStringLiteral("file"), QStringLiteral("file"), QStringLiteral("File")},
        };
        for (const Expected &item : expected) {
            QVERIFY2(byTitle.contains(item.title), qPrintable(item.title));
            const QVariantMap row = byTitle.value(item.title);
            QCOMPARE(row.value(QStringLiteral("iconName")).toString(), item.iconName);
            QCOMPARE(row.value(QStringLiteral("typeLabel")).toString(), item.typeLabel);
            const QString detail = row.value(QStringLiteral("detail")).toString();
            QCOMPARE(detail, root);
            QCOMPARE(row.value(QStringLiteral("detailWithoutIcons")).toString(),
                     item.shortLabel + QStringLiteral(" · ") + detail);
            QCOMPARE(row.value(QStringLiteral("accessibleDetail")).toString(),
                     item.typeLabel + QStringLiteral(" · ") + detail);
        }

        // Clipboard entries keep only the short history index until icons are disabled.
        const QString clipboardPath = dir.filePath(QStringLiteral("clipboard.json"));
        QJsonArray clipItems;
        clipItems.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                     {QStringLiteral("text"), QStringLiteral("hello clipboard")}});
        {
            QFile f(clipboardPath);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(QJsonDocument(clipItems).toJson(QJsonDocument::Compact));
        }
        backend.setClipboardEnabled(true);
        backend.setQuery(QStringLiteral("cb hello"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.resultCount(), 1, 2000);
        const QVariantMap clipRow = backend.results().constFirst().toMap();
        QCOMPARE(clipRow.value(QStringLiteral("iconName")).toString(), QStringLiteral("text-align-left"));
        QCOMPARE(clipRow.value(QStringLiteral("detail")).toString(), QStringLiteral("#1"));
        QCOMPARE(clipRow.value(QStringLiteral("detailWithoutIcons")).toString(),
                 QStringLiteral("15 chars · #1"));
        QCOMPARE(clipRow.value(QStringLiteral("accessibleDetail")).toString(),
                 QStringLiteral("Clipboard text · #1"));
    }

    void resultRowsStayCrispAtEdgesAndSelectedRowNeverFades() {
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
        backend.setPanelVisible(true);

        auto *resultList = win->findChild<QQuickItem *>(QStringLiteral("resultList"));
        QVERIFY(resultList != nullptr);
        QTRY_VERIFY(visualItemsUnder(resultList, QStringLiteral("resultRowSurface")).size() >= 2);

        auto sortedRowDelegates = [resultList]() {
            QList<QQuickItem *> delegates;
            const QList<QQuickItem *> rows = visualItemsUnder(resultList, QStringLiteral("resultRowSurface"));
            for (QQuickItem *row : rows) {
                if (row->parentItem())
                    delegates.push_back(row->parentItem());
            }
            std::sort(delegates.begin(), delegates.end(), [](QQuickItem *a, QQuickItem *b) {
                return a->mapToScene(QPointF(0, 0)).y() < b->mapToScene(QPointF(0, 0)).y();
            });
            return delegates;
        };

        // First row + section header are opaque at rest (no top fade), including
        // when the selection moves off it; the selected row is always opaque.
        QList<QQuickItem *> delegates = sortedRowDelegates();
        QVERIFY(!delegates.isEmpty());
        QQuickItem *firstDelegate = delegates.constFirst();
        QCOMPARE(firstDelegate->opacity(), 1.0);
        backend.setSelectedIndex(1);
        QTRY_COMPARE(firstDelegate->opacity(), 1.0);
        QTRY_COMPARE(sortedRowDelegates().constFirst()->opacity(), 1.0);

        // Scrolling activates the top dissolve for unselected edge rows, but
        // never washes out the selected row.
        resultList->setProperty("contentY", 40.0);
        QTRY_VERIFY(!resultList->property("atYBeginning").toBool());
        QTRY_VERIFY(!resultList->property("atYEnd").toBool());
        QTRY_VERIFY(firstDelegate->opacity() < 0.75);
        QTRY_VERIFY(firstDelegate->opacity() >= 0.35);
        QTRY_VERIFY(sortedRowDelegates().constLast()->opacity() < 0.75);
        QTRY_VERIFY(sortedRowDelegates().constLast()->opacity() >= 0.35);
        const auto scrolledRows = sortedRowDelegates();
        QCOMPARE(scrolledRows.at(scrolledRows.size() / 2)->opacity(), 1.0);
        backend.setSelectedIndex(0);
        QTRY_COMPARE(firstDelegate->opacity(), 1.0);

        // Exercise the real keyboard path with the pointer over another row.
        const auto rows = visualItemsUnder(resultList, QStringLiteral("resultRowSurface"));
        auto *hoverRow = rows.at(1);
        const QPoint pointer = hoverRow->mapToScene(
            QPointF(hoverRow->width() / 2, hoverRow->height() / 2)).toPoint();
        QTest::mouseMove(win, pointer);
        QTRY_VERIFY(resultList->property("showRowHover").toBool());

        for (Qt::Key key : {Qt::Key_Down, Qt::Key_Up}) {
            for (int step = 0; step < 2 * backend.resultCount(); ++step) {
                QTest::keyClick(win, key, Qt::NoModifier, 0);
                auto *selected = qvariant_cast<QQuickItem *>(resultList->property("currentItem"));
                QVERIFY(selected != nullptr);
                QCOMPARE(selected->property("index").toInt(), backend.selectedIndex());
                QCOMPARE(selected->opacity(), 1.0);
                QVERIFY(!resultList->property("showRowHover").toBool());
                const qreal top = selected->mapToItem(resultList, QPointF()).y();
                QVERIFY(top >= -1.0);
                QVERIFY(top + selected->height() <= resultList->height() + 1.0);

                if (backend.selectedIndex() == 0) {
                    QVERIFY(resultList->property("atYBeginning").toBool());
                    QCOMPARE(sortedRowDelegates().constFirst()->opacity(), 1.0);
                }
                if (backend.selectedIndex() == backend.resultCount() - 1) {
                    QVERIFY(resultList->property("atYEnd").toBool());
                    QCOMPARE(sortedRowDelegates().constLast()->opacity(), 1.0);
                }
            }
        }

        // With the list parked at the bottom, pointer movement can restore
        // hover without changing which entry Enter would activate.
        QTest::keyClick(win, Qt::Key_Up);
        QTRY_VERIFY(resultList->property("atYEnd").toBool());
        backend.setSelectedIndex(backend.resultCount() - 2);
        QTRY_VERIFY(resultList->property("atYEnd").toBool());
        QCOMPARE(sortedRowDelegates().constLast()->opacity(), 1.0);
        QTest::mouseMove(win, pointer + QPoint(5, 0));
        QTRY_VERIFY(resultList->property("showRowHover").toBool());
        QCOMPARE(backend.selectedIndex(), backend.resultCount() - 2);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void emojiGridUsesScrollEdgeFadeAndKeepsSelectionCrisp() {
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
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("em "));
        QVERIFY(backend.emojiMode());

        auto *grid = win->findChild<QQuickItem *>(QStringLiteral("emojiGrid"));
        QVERIFY(grid != nullptr);
        QTRY_VERIFY(grid->isVisible());
        QTRY_VERIFY(grid->property("contentHeight").toReal() > grid->height() + 2.0);

        auto emojiCells = [grid]() {
            QList<QQuickItem *> cells;
            QQuickItem *content = qvariant_cast<QQuickItem *>(grid->property("contentItem"));
            if (!content)
                return cells;
            for (QQuickItem *child : content->childItems()) {
                if (child->property("index").isValid() && child->property("isSelected").isValid())
                    cells.push_back(child);
            }
            std::sort(cells.begin(), cells.end(), [](QQuickItem *a, QQuickItem *b) {
                return a->y() < b->y();
            });
            return cells;
        };

        // At the start the top row is crisp, including unselected cells, while
        // the bottom edge fades because more rows continue below.
        QTRY_VERIFY(emojiCells().size() >= 8);
        QTRY_VERIFY(grid->property("atYBeginning").toBool());
        QList<QQuickItem *> cells = emojiCells();
        QQuickItem *selectedCell = nullptr;
        for (QQuickItem *cell : cells) {
            if (cell->property("isSelected").toBool())
                selectedCell = cell;
        }
        QVERIFY(selectedCell != nullptr);
        QCOMPARE(selectedCell->opacity(), 1.0);
        QQuickItem *topUnselected = nullptr;
        for (QQuickItem *cell : cells) {
            if (!cell->property("isSelected").toBool()
                && cell->y() < grid->property("cellHeight").toReal()) {
                topUnselected = cell;
                break;
            }
        }
        QVERIFY(topUnselected != nullptr);
        QCOMPARE(topUnselected->opacity(), 1.0);
        QQuickItem *bottomCell = cells.constLast();
        QVERIFY(bottomCell->opacity() < 1.0);

        // Mid-list both edges fade, whole middle cells stay clear, and the
        // selected cell remains at full opacity even when it sits in a fade band.
        const qreal middleY = grid->height() * 0.6;
        grid->setProperty("contentY", middleY);
        QTRY_VERIFY(!grid->property("atYBeginning").toBool());
        QTRY_VERIFY(!grid->property("atYEnd").toBool());
        QTRY_VERIFY(emojiCells().size() >= 8);
        cells = emojiCells();
        const qreal cellH = grid->property("cellHeight").toReal();
        QQuickItem *topVisible = nullptr;
        QQuickItem *middleVisible = nullptr;
        QQuickItem *bottomVisible = nullptr;
        for (QQuickItem *cell : cells) {
            const qreal center = cell->y() - grid->property("contentY").toReal() + cellH / 2.0;
            if (center > 0.0 && center < 80.0 && !topVisible)
                topVisible = cell;
            if (center > 100.0 && center < grid->height() - 100.0 && !middleVisible)
                middleVisible = cell;
            if (center > grid->height() - 80.0 && center < grid->height())
                bottomVisible = cell;
        }
        QVERIFY(topVisible != nullptr);
        QVERIFY(middleVisible != nullptr);
        QVERIFY(bottomVisible != nullptr);
        QTRY_VERIFY(topVisible->opacity() < 0.9);
        QTRY_VERIFY(topVisible->opacity() >= 0.35);
        QTRY_VERIFY(bottomVisible->opacity() < 0.9);
        QTRY_VERIFY(bottomVisible->opacity() >= 0.35);
        QCOMPARE(middleVisible->opacity(), 1.0);

        backend.setSelectedIndex(topVisible->property("index").toInt());
        QTRY_COMPARE(topVisible->opacity(), 1.0);

        // At the end the bottom row is crisp again.
        const qreal maxY = grid->property("contentHeight").toReal() - grid->height();
        grid->setProperty("contentY", maxY);
        QTRY_VERIFY(grid->property("atYEnd").toBool());
        QTRY_VERIFY(emojiCells().size() >= 8);
        cells = emojiCells();
        QCOMPARE(cells.constLast()->opacity(), 1.0);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void qmlWindowUsesDimensionalIconsAndRestoresLabelsWhenIconsAreOff() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"));
        backend.setQuery(QStringLiteral("invoice"));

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
        backend.setPanelVisible(true);

        auto hasProviderSource = [](QQuickItem *root, const QString &needle, auto &&self) -> bool {
            if (root->isVisible()) {
                const QVariant source = root->property("source");
                if (source.isValid() && source.toString().contains(needle))
                    return true;
            }
            const QList<QQuickItem *> children = root->childItems();
            for (QQuickItem *child : children) {
                if (self(child, needle, self))
                    return true;
            }
            return false;
        };
        QQuickItem *content = win->contentItem();
        QTRY_VERIFY(hasProviderSource(content, QStringLiteral("mini/file-pdf/26.00"), hasProviderSource));
        QStringList texts = textValuesUnder(content);
        QVERIFY(texts.contains(QStringLiteral("~/Documents/Finance · modified yesterday")));
        QVERIFY(!texts.contains(QStringLiteral("file · ~/Documents/Finance · modified yesterday")));

        backend.setShowIcons(false);
        QTRY_VERIFY(textValuesUnder(content).contains(
                QStringLiteral("pdf · ~/Documents/Finance · modified yesterday")));
        QVERIFY(!hasProviderSource(content, QStringLiteral("mini/file-pdf/26.00"), hasProviderSource));
        backend.setShowIcons(true);
        QTRY_VERIFY(textValuesUnder(content).contains(
                QStringLiteral("~/Documents/Finance · modified yesterday")));
        QTRY_VERIFY(hasProviderSource(content, QStringLiteral("mini/file-pdf/26.00"), hasProviderSource));
        QCOMPARE(g_qmlWarnings, 0);
    }

    void qmlWindowLoadsAndHandlesKeysWithoutWarnings() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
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

        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());

        // Icons and tiles are rasterized by IconImageProvider and are ready
        // synchronously for the first frame.
        int providerImages = 0;
        const auto objects = win->findChildren<QObject *>();
        for (QObject *object : objects) {
            const QVariant source = object->property("source");
            if (!source.isValid() ||
                !source.toString().startsWith(QStringLiteral("image://tinyspot-icon/"))) {
                continue;
            }
            QCOMPARE(object->property("status").toInt(), 1);
            ++providerImages;
        }
        QVERIFY(providerImages > 0);

        QTest::keyClick(win, Qt::Key_A);
        QTest::keyClick(win, Qt::Key_T);
        QTest::keyClick(win, Qt::Key_L);
        QCOMPARE(backend.query(), QStringLiteral("atl"));
        QCOMPARE(backend.resultCount(), 2);

        QTest::keyClick(win, Qt::Key_Down);
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("worktree:atlas-main"));

        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(backend.actionsOpen());
        auto *actionInput = win->findChild<QQuickItem *>(QStringLiteral("actionSearchInput"));
        QVERIFY(actionInput != nullptr);
        QTRY_VERIFY(actionInput->hasActiveFocus());

        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!backend.actionsOpen());

        // Verify Alt+I runs Chrome's incognito action directly in QML.
        backend.resetForOpen();
        backend.setQuery(QStringLiteral("chrome"));
        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(backend.actionsOpen());
        QTRY_VERIFY(actionInput->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_I, Qt::AltModifier);
        QCOMPARE(backend.lastOutcome(), QStringLiteral("window:chrome:new-incognito"));
        QTRY_VERIFY(!backend.actionsOpen());

        // Emoji mode renders category tabs, an unlabeled grid, and a footer label on the left.
        backend.resetForOpen();
        backend.setQuery(QStringLiteral("em "));
        QVERIFY(backend.emojiMode());
        auto *grid = win->findChild<QQuickItem *>(QStringLiteral("emojiGrid"));
        auto *preview = win->findChild<QQuickItem *>(QStringLiteral("emojiPreviewLabel"));
        auto *categoryBar = win->findChild<QQuickItem *>(QStringLiteral("emojiCategoryBar"));
        auto *strip = win->findChild<QQuickItem *>(QStringLiteral("footerStrip"));
        QVERIFY(grid != nullptr);
        QVERIFY(preview != nullptr);
        QVERIFY(categoryBar != nullptr);
        QVERIFY(strip != nullptr);
        QTRY_COMPARE(preview->property("text").toString(), backend.selectedEntryTitle());
        QTRY_VERIFY(grid->width() > 0 && grid->height() > 0);
        QTRY_VERIFY(preview->isVisible());
        QVERIFY(strip->isVisible());
        auto *emojiThumb = win->findChild<QQuickItem *>(QStringLiteral("emojiScrollThumb"));
        QVERIFY(emojiThumb != nullptr);
        QTRY_VERIFY(emojiThumb->isVisible());
        QCOMPARE(emojiThumb->width(), 4.0);
        // Even a minimum-length emoji thumb stays inside the grid viewport.
        const qreal emojiMaxY = grid->property("contentHeight").toReal() - grid->height();
        QVERIFY(emojiMaxY > 0.0);
        grid->setProperty("contentY", emojiMaxY);
        QTRY_VERIFY(qAbs(grid->property("contentY").toReal() - emojiMaxY) < 0.5);
        QTRY_VERIFY(emojiThumb->y() + emojiThumb->height()
                    <= grid->y() + grid->height() - 6.0 + 0.01);
        QVERIFY(emojiThumb->y() >= grid->y() + 6.0 - 0.01);
        grid->setProperty("contentY", 0.0);
        const QPointF previewCenter = preview->mapToScene(QPointF(preview->width() / 2.0, preview->height() / 2.0));
        const QPointF stripCenter = strip->mapToScene(QPointF(strip->width() / 2.0, strip->height() / 2.0));
        QVERIFY(previewCenter.x() < win->width() / 2.0);
        QVERIFY(qAbs(previewCenter.y() - stripCenter.y()) < 2.0);

        // Hovering a different emoji updates the footer label without changing keyboard selection.
        const QPointF secondCellCenter(grid->width() / backend.emojiGridColumns() * 1.5, 28);
        QTest::mouseMove(win, grid->mapToScene(secondCellCenter).toPoint());
        const QString secondTitle = backend.results().at(1).toMap().value(QStringLiteral("title")).toString();
        QTRY_COMPARE(preview->property("text").toString(), secondTitle);

        // Switching category updates the grid and the footer preview falls back to the selection.
        backend.selectEmojiCategory(QStringLiteral("Travel"));
        QTRY_COMPARE(preview->property("text").toString(), QStringLiteral("Rocket"));
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Rocket"));

        // Copying an emoji populates the dynamic "Frequently used" category tab.
        backend.setQuery(QStringLiteral("em rocket"));
        backend.activate();
        backend.resetForOpen();
        backend.setQuery(QStringLiteral("em "));
        backend.selectEmojiCategory(QStringLiteral("Frequent"));
        QCOMPARE(backend.emojiCategory(), QStringLiteral("Frequent"));
        QTRY_COMPARE(preview->property("text").toString(), QStringLiteral("Rocket"));

        qInstallMessageHandler(g_prevHandler);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void appMenuModeRowsFitWithAllModesEnabled() {
        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);

        Theme theme;
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"));
        backend.setFileSearchEnabled(true);
        backend.setEmojiEnabled(true);
        backend.setClipboardEnabled(true);
        backend.setBookmarksEnabled(true);
        backend.setGoogleSearchEnabled(true);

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

        const QVariantList items = win->property("appMenuItems").toList();
        QStringList titles;
        for (const QVariant &v : items)
            titles.push_back(v.toMap().value(QStringLiteral("title")).toString());
        for (const QString &needle : {QStringLiteral("Search files"), QStringLiteral("Emoji & symbols"),
                                      QStringLiteral("Clipboard history"), QStringLiteral("Search bookmarks"),
                                      QStringLiteral("Search Google")}) {
            QVERIFY2(titles.contains(needle), qPrintable(needle));
        }

        auto *strip = win->findChild<QQuickItem *>(QStringLiteral("footerStrip"));
        QVERIFY(strip != nullptr);
        QTRY_VERIFY(strip->isVisible());

        auto *optionsButton = win->findChild<QQuickItem *>(QStringLiteral("optionsButton"));
        QVERIFY(optionsButton != nullptr);
        const QPointF pt = optionsButton->mapToScene(QPointF(optionsButton->width() / 2.0, optionsButton->height() / 2.0));
        QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, pt.toPoint());
        QTRY_VERIFY(win->property("optionsOpen").toBool());

        auto *popover = win->findChild<QQuickItem *>(QStringLiteral("optionsPopover"));
        QVERIFY(popover != nullptr);
        QTRY_VERIFY(popover->isVisible());
        const QPointF topLeft = popover->mapToScene(QPointF(0, 0));
        const QPointF bottomRight = popover->mapToScene(QPointF(popover->width(), popover->height()));
        QVERIFY(topLeft.x() >= 8.0);
        QVERIFY(topLeft.y() >= 8.0);
        QVERIFY(bottomRight.x() <= win->width() - 8.0);
        QVERIFY(bottomRight.y() <= win->height() - 8.0);
        QVERIFY(qAbs(bottomRight.x() - (win->width() - 8.0)) < 1.0);

        QStringList rowTitles;
        const QVariantList rows = win->property("optionsRows").toList();
        for (const QVariant &v : rows)
            rowTitles.push_back(v.toMap().value(QStringLiteral("title")).toString());
        for (const QString &needle : {QStringLiteral("Settings"), QStringLiteral("Search files"),
                                      QStringLiteral("Emoji & symbols"), QStringLiteral("Clipboard history"),
                                      QStringLiteral("Search bookmarks"), QStringLiteral("Search Google")}) {
            QVERIFY2(rowTitles.contains(needle), qPrintable(needle));
        }
        for (const QString &unneeded : {QStringLiteral("Refresh index"), QStringLiteral("Reset ranking"),
                                        QStringLiteral("Keyboard"), QStringLiteral("Actions")}) {
            QVERIFY2(!rowTitles.contains(unneeded), qPrintable(unneeded));
        }
        for (const QVariant &v : rows)
            QVERIFY(v.toMap().value(QStringLiteral("type")).toString() != QStringLiteral("action"));

        qInstallMessageHandler(g_prevHandler);
        QCOMPARE(g_qmlWarnings, 0);
    }

    void footerTintMatchesPanelCornerGeometry() {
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

        auto *strip = win->findChild<QQuickItem *>(QStringLiteral("footerStrip"));
        QVERIFY(strip != nullptr);
        QTRY_VERIFY(strip->isVisible());

        const QImage shot = win->grabWindow();
        QVERIFY(!shot.isNull());
        auto pixelAt = [&](qreal logicalX, qreal logicalY) {
            const int x = qBound(0, int(logicalX * qreal(shot.width()) / win->width()), shot.width() - 1);
            const int y = qBound(0, int(logicalY * qreal(shot.height()) / win->height()), shot.height() - 1);
            return shot.pixelColor(x, y);
        };

        // Near the bottom corners the footer tint must follow the panel's
        // superellipse silhouette; a circular Rectangle radius left an
        // un-tinted crescent of panel scrim inside the rim.
        const qreal insetY = win->height() - 5.0;
        const QColor center = pixelAt(win->width() / 2.0, insetY);
        for (const qreal cornerX : {6.0, qreal(win->width()) - 7.0}) {
            const QColor corner = pixelAt(cornerX, insetY);
            QVERIFY2(qAbs(corner.alpha() - center.alpha()) <= 2,
                     qPrintable(QStringLiteral("corner alpha %1 vs center %2")
                                        .arg(corner.alpha()).arg(center.alpha())));
            QVERIFY2(qAbs(corner.red() - center.red()) <= 2,
                     qPrintable(QStringLiteral("corner red %1 vs center %2")
                                        .arg(corner.red()).arg(center.red())));
        }
        QCOMPARE(g_qmlWarnings, 0);
    }

    void settingsSurfaceMatchesPanelCornerGeometry() {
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

        backend.openSettings();
        auto *settingsView = win->findChild<QQuickItem *>(QStringLiteral("settingsView"));
        QTRY_VERIFY(settingsView != nullptr);
        QTRY_VERIFY(settingsView->isVisible());
        QTest::qWait(40);

        const QImage shot = win->grabWindow();
        QVERIFY(!shot.isNull());
        auto pixelAt = [&](qreal logicalX, qreal logicalY) {
            const int x = qBound(0, int(logicalX * qreal(shot.width()) / win->width()), shot.width() - 1);
            const int y = qBound(0, int(logicalY * qreal(shot.height()) / win->height()), shot.height() - 1);
            return shot.pixelColor(x, y);
        };
        auto sameColor = [](const QColor &a, const QColor &b) {
            return qAbs(a.alpha() - b.alpha()) <= 3
                    && qAbs(a.red() - b.red()) <= 3
                    && qAbs(a.green() - b.green()) <= 3
                    && qAbs(a.blue() - b.blue()) <= 3;
        };

        // The Settings surface and sidebar must use matching superellipse corners.
        // A circular Rectangle radius leaves the corner pixel transparent (or
        // exposes the sibling surface) near the top edges.
        const qreal probeY = 5.0;
        const QColor surfaceInterior = pixelAt(win->width() - 50.0, probeY);
        const QColor surfaceCorner = pixelAt(win->width() - 7.0, probeY);
        QVERIFY2(sameColor(surfaceCorner, surfaceInterior),
                 qPrintable(QStringLiteral("Settings corner %1 does not match surface %2")
                                    .arg(surfaceCorner.name(QColor::HexArgb),
                                         surfaceInterior.name(QColor::HexArgb))));

        const QColor sidebarInterior = pixelAt(200.0, probeY);
        const QColor sidebarCorner = pixelAt(6.0, probeY);
        QVERIFY2(sameColor(sidebarCorner, sidebarInterior),
                 qPrintable(QStringLiteral("Settings sidebar corner %1 does not match sidebar %2")
                                    .arg(sidebarCorner.name(QColor::HexArgb),
                                         sidebarInterior.name(QColor::HexArgb))));
        QCOMPARE(g_qmlWarnings, 0);
    }

    void tinycastPaletteGeometryAndMenus() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        QCOMPARE(theme.tinyScrim(), QColor(0, 0, 0, 102));
        QCOMPARE(theme.tinyTextPrimary(), QColor(255, 255, 255, 255));
        QCOMPARE(theme.tinyTextSecondary().alpha(), 153);
        QCOMPARE(theme.tinyTextTertiary().alpha(), 102);
        QCOMPARE(theme.tinySelection(), QColor(255, 255, 255, 26));
        QCOMPARE(theme.tinyHover().alpha(), 13);
        QCOMPARE(theme.tinyCardFill().alpha(), 13);
        QCOMPARE(theme.tinySettingsBackground(), QColor(QStringLiteral("#1e1e1e")));

        theme.setThemeSelection(QStringLiteral("reui"));
        QCOMPARE(theme.tinyScrim(), QColor(255, 255, 255, 140));
        QCOMPARE(theme.tinyTextPrimary(), QColor(0, 0, 0, 255));
        QCOMPARE(theme.tinySelection(), QColor(0, 0, 0, 23));
        QCOMPARE(theme.tinySettingsBackground(), QColor(QStringLiteral("#f2f2f4")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));

        Backend backend(QStringLiteral("software"));
        const QString indexedFile = dir.filePath(QStringLiteral("indexed-note.txt"));
        {
            QFile f(indexedFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("note");
        }
        backend.setFileIndexSnapshotForTest(FileIndex::build({dir.path()}));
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

        QCOMPARE(win->width(), 750);
        QCOMPARE(win->height(), 475);
        QCOMPARE(win->property("panelRadius").toInt(), 26);

        auto *input = win->findChild<QQuickItem *>(QStringLiteral("searchInput"));
        QVERIFY(input != nullptr);
        QMetaObject::invokeMethod(win, "focusSearch");
        QTRY_VERIFY(input->hasActiveFocus());

        int dismissed = 0;
        connect(&backend, &Backend::dismissRequested, this, [&]() { ++dismissed; });

        // Escape clears a non-empty query first, then closes on the next press.
        QTest::keyClick(win, Qt::Key_A);
        QTest::keyClick(win, Qt::Key_T);
        QTest::keyClick(win, Qt::Key_L);
        QCOMPARE(backend.query(), QStringLiteral("atl"));
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(backend.query().isEmpty());
        QCOMPARE(dismissed, 0);
        QTest::keyClick(win, Qt::Key_Escape);
        QCOMPARE(dismissed, 1);

        auto *resultList = win->findChild<QQuickItem *>(QStringLiteral("resultList"));
        QVERIFY(resultList != nullptr);
        QVERIFY(resultList->property("interactive").toBool());

        // Ctrl+K opens the separate Actions popover (not the Options panel) and
        // pauses the background list while it is open.
        QTest::keyClick(win, Qt::Key_K, Qt::ControlModifier);
        QTRY_VERIFY(backend.actionsOpen());
        QTRY_VERIFY(!win->property("optionsOpen").toBool());
        QVERIFY(!resultList->property("interactive").toBool());
        auto *actionInput = win->findChild<QQuickItem *>(QStringLiteral("actionSearchInput"));
        auto *actionList = win->findChild<QQuickItem *>(QStringLiteral("actionList"));
        auto *actionPopover = win->findChild<QQuickItem *>(QStringLiteral("actionMenuPopover"));
        QVERIFY(actionInput != nullptr);
        QVERIFY(actionList != nullptr);
        QVERIFY(actionPopover != nullptr);
        QTRY_VERIFY(actionPopover->isVisible());
        QTRY_VERIFY(actionInput->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_T);
        QTest::keyClick(win, Qt::Key_E);
        QTest::keyClick(win, Qt::Key_R);
        QTest::keyClick(win, Qt::Key_M);
        QTRY_COMPARE(backend.actionQuery(), QStringLiteral("term"));
        QCOMPARE(backend.actionCount(), 1);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(backend.actionQuery().isEmpty());
        QVERIFY(backend.actionsOpen());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!backend.actionsOpen());
        QTRY_VERIFY(resultList->property("interactive").toBool());

        auto clickItemCenter = [&](QQuickItem *item) {
            const QPointF pt = item->mapToScene(QPointF(item->width() / 2.0, item->height() / 2.0));
            QTest::mouseClick(win, Qt::LeftButton, Qt::NoModifier, pt.toPoint());
        };

        // Result rows scroll inside a clipped viewport between the header and footer
        // strip so scrolled rows cannot draw over the search field.
        QCOMPARE(resultList->y(), win->property("headerExtent").toReal());
        QVERIFY(resultList->y() + resultList->height()
                <= win->height() - win->property("footerReservedHeight").toReal());

        // Row pills are separated by a 2px gap so adjacent hover/selection
        // highlights never touch, and they stop before the slim scrollbar gutter.
        auto *scrollThumb = win->findChild<QQuickItem *>(QStringLiteral("resultScrollThumb"));
        QVERIFY(scrollThumb != nullptr);
        QTRY_VERIFY(scrollThumb->isVisible());
        QCOMPARE(scrollThumb->width(), 4.0);
        QCOMPARE(win->width() - (scrollThumb->x() + scrollThumb->width()), 4.0);
        QTRY_VERIFY(visualItemsUnder(resultList, QStringLiteral("resultRowSurface")).size() >= 2);
        QList<QQuickItem *> rowSurfaces = visualItemsUnder(resultList, QStringLiteral("resultRowSurface"));
        std::sort(rowSurfaces.begin(), rowSurfaces.end(), [](QQuickItem *a, QQuickItem *b) {
            return a->mapToScene(QPointF(0, 0)).y() < b->mapToScene(QPointF(0, 0)).y();
        });
        const QQuickItem *firstRow = rowSurfaces.constFirst();
        const QQuickItem *secondRow = rowSurfaces.at(1);
        const qreal firstRowTop = firstRow->mapToScene(QPointF(0, 0)).y();
        const qreal secondRowTop = secondRow->mapToScene(QPointF(0, 0)).y();
        QCOMPARE(secondRowTop - firstRowTop, 38.0);
        QCOMPARE(secondRowTop - (firstRowTop + firstRow->height()), 2.0);
        auto *title = firstRow->findChild<QQuickItem *>(QStringLiteral("resultTitle"));
        auto *detail = firstRow->findChild<QQuickItem *>(QStringLiteral("resultDetail"));
        QVERIFY(title && detail && detail->isVisible());
        QCOMPARE(title->mapToScene({}).x(), input->mapToScene({}).x());
        QCOMPARE(detail->x() - title->x() - title->width(), 12.0);
        const qreal firstRowRight = firstRow->mapToScene(QPointF(firstRow->width(), 0)).x();
        QVERIFY(scrollThumb->x() - firstRowRight >= 6.0 - 0.01);

        resultList->setProperty("contentY", 120.0);
        QTRY_VERIFY(resultList->property("contentY").toReal() > 0.0);
        QCOMPARE(resultList->y(), win->property("headerExtent").toReal());

        // Footer strip Options button opens the unified panel and focuses search.
        auto *optionsButton = win->findChild<QQuickItem *>(QStringLiteral("optionsButton"));
        auto *optionsInput = win->findChild<QQuickItem *>(QStringLiteral("optionsSearchInput"));
        auto *optionsPopover = win->findChild<QQuickItem *>(QStringLiteral("optionsPopover"));
        QVERIFY(optionsButton != nullptr);
        QVERIFY(optionsInput != nullptr);
        QVERIFY(optionsPopover != nullptr);
        const int dismissedBeforeOptions = dismissed;
        clickItemCenter(optionsButton);
        QTRY_VERIFY(win->property("optionsOpen").toBool());
        QTRY_VERIFY(optionsPopover->isVisible());
        QTRY_VERIFY(optionsInput->hasActiveFocus());
        QCOMPARE(dismissed, dismissedBeforeOptions);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("optionsOpen").toBool());

        // Footer strip is on by default and can be hidden from Appearance.
        auto *strip = win->findChild<QQuickItem *>(QStringLiteral("footerStrip"));
        QVERIFY(strip != nullptr);
        QVERIFY(strip->isVisible());
        backend.setShowFooterStrip(false);
        QTRY_VERIFY(!strip->isVisible());
        QTRY_COMPARE(resultList->y() + resultList->height(), win->height() - 4.0);
        backend.setShowFooterStrip(true);
        QTRY_VERIFY(strip->isVisible());

        // Footer Settings shortcut hint shows filled keycaps with its label and
        // opens Settings without activating a result row behind it.
        auto *settingsButton = win->findChild<QQuickItem *>(QStringLiteral("footerSettingsButton"));
        QVERIFY(settingsButton != nullptr);
        QTRY_VERIFY(settingsButton->isVisible());
        const QStringList settingsButtonTexts = textValuesUnder(settingsButton);
        QVERIFY2(settingsButtonTexts.contains(QStringLiteral("Settings")),
                 qPrintable(settingsButtonTexts.join(QStringLiteral(","))));
        QVERIFY(settingsButtonTexts.contains(QStringLiteral("Ctrl + ,")));
        const int dismissedBeforeSettingsShortcut = dismissed;
        clickItemCenter(settingsButton);
        QTRY_VERIFY(backend.settingsOpen());
        QTRY_VERIFY(!strip->isVisible());
        QCOMPARE(dismissed, dismissedBeforeSettingsShortcut);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!backend.settingsOpen());
        QTRY_VERIFY(strip->isVisible());
        QTRY_VERIFY(input->hasActiveFocus());

        // Regression: tapping the footer Options control must not also activate a
        // result row through the overlay.
        win->resize(750, 380);
        QTRY_COMPARE(win->height(), 380);
        QTRY_VERIFY(optionsButton->mapToScene(QPointF(optionsButton->width() / 2.0, optionsButton->height() / 2.0)).y() < 370.0);
        const int dismissedBeforeOverlap = dismissed;
        clickItemCenter(optionsButton);
        QTRY_VERIFY(win->property("optionsOpen").toBool());
        QTRY_VERIFY(optionsPopover->isVisible());
        QCOMPARE(dismissed, dismissedBeforeOverlap);
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("optionsOpen").toBool());
        win->resize(750, 475);
        QTRY_COMPARE(win->height(), 475);

        // Hiding the palette clears transient in-window menus for the next open.
        backend.setPanelVisible(true);
        clickItemCenter(optionsButton);
        QTRY_VERIFY(win->property("optionsOpen").toBool());
        QTRY_VERIFY(optionsPopover->isVisible());
        backend.setPanelVisible(false);
        QTRY_VERIFY(!win->property("optionsOpen").toBool());
        QTRY_VERIFY(!optionsPopover->isVisible());
        backend.setPanelVisible(true);

        // Emoji header dropdown opens its category popover with search focus.
        backend.setQuery(QStringLiteral("em "));
        QTRY_VERIFY(backend.emojiMode());
        auto *categoryButton = win->findChild<QQuickItem *>(QStringLiteral("emojiCategoryButton"));
        auto *emojiPopover = win->findChild<QQuickItem *>(QStringLiteral("emojiMenuPopover"));
        auto *emojiInput = win->findChild<QQuickItem *>(QStringLiteral("emojiMenuSearchInput"));
        QVERIFY(categoryButton != nullptr);
        QVERIFY(emojiPopover != nullptr);
        QVERIFY(emojiInput != nullptr);
        QTRY_VERIFY(categoryButton->isVisible());
        clickItemCenter(categoryButton);
        QTRY_VERIFY(win->property("emojiMenuOpen").toBool());
        QTRY_VERIFY(emojiPopover->isVisible());
        QTRY_VERIFY(emojiInput->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(!win->property("emojiMenuOpen").toBool());

        // Sub-screen prefixes stay hidden behind the screen's own placeholder, and
        // Escape clears the sub-query before leaving the mode.
        QTRY_COMPARE(input->property("text").toString(), QString());
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_R);
        QTRY_COMPARE(backend.query(), QStringLiteral("em r"));
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_COMPARE(backend.query(), QStringLiteral("em "));
        QVERIFY(backend.emojiMode());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(backend.query().isEmpty());
        QVERIFY(!backend.emojiMode());

        // Prefix triggers require Space: words like "foot" and "email" stay normal queries
        // instead of being rebound to the file or emoji prefix.
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_F);
        QTest::keyClick(win, Qt::Key_O);
        QTest::keyClick(win, Qt::Key_O);
        QTest::keyClick(win, Qt::Key_T);
        QCOMPARE(backend.query(), QStringLiteral("foot"));
        QVERIFY(!backend.fileMode());
        QCOMPARE(input->property("text").toString(), QStringLiteral("foot"));

        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_COMPARE(backend.query(), QString());
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_E);
        QTest::keyClick(win, Qt::Key_M);
        QTest::keyClick(win, Qt::Key_A);
        QTest::keyClick(win, Qt::Key_I);
        QTest::keyClick(win, Qt::Key_L);
        QCOMPARE(backend.query(), QStringLiteral("email"));
        QVERIFY(!backend.emojiMode());
        QCOMPARE(input->property("text").toString(), QStringLiteral("email"));

        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_COMPARE(backend.query(), QString());
        QTRY_VERIFY(input->hasActiveFocus());
        QTest::keyClick(win, Qt::Key_F);
        QCOMPARE(backend.query(), QStringLiteral("f"));
        QTest::keyClick(win, Qt::Key_Space);
        QCOMPARE(backend.query(), QStringLiteral("f "));
        QTRY_VERIFY(backend.fileMode());
        QTRY_COMPARE(input->property("text").toString(), QString());
        QTest::keyClick(win, Qt::Key_E);
        QTest::keyClick(win, Qt::Key_V);
        QCOMPARE(backend.query(), QStringLiteral("f ev"));
        QTRY_COMPARE(input->property("text").toString(), QStringLiteral("ev"));
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_COMPARE(backend.query(), QStringLiteral("f "));
        QVERIFY(backend.fileMode());
        QTest::keyClick(win, Qt::Key_Escape);
        QTRY_VERIFY(backend.query().isEmpty());
        QVERIFY(!backend.fileMode());

        // Uppercase prefixes enter the same mode and keep the field text stripped.
        backend.setQuery(QStringLiteral("F ev"));
        QVERIFY(backend.fileMode());
        QTRY_COMPARE(input->property("text").toString(), QStringLiteral("ev"));
        backend.setQuery(QString());

        QCOMPARE(g_qmlWarnings, 0);
    }
};

QTEST_MAIN(LauncherTests)
#include "launcher_tests.moc"

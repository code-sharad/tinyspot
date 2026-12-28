#include "backend.h"
#include "file_index.h"
#include "file_preview.h"
#include "icon_provider.h"
#include "hyprland.h"
#include "omarchy_controls.h"
#include "settings_store.h"
#include "theme.h"

#include <QCoreApplication>
#include <QColor>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

namespace {

int g_qmlWarnings = 0;
QtMessageHandler g_prevHandler = nullptr;

void warningCounter(QtMsgType type, const QMessageLogContext &ctx, const QString &msg) {
    if (type == QtWarningMsg || type == QtCriticalMsg || type == QtFatalMsg) {
        if (msg.contains(QLatin1String("QML"), Qt::CaseInsensitive) ||
            msg.contains(QLatin1String("qrc:/Main.qml"), Qt::CaseInsensitive) ||
            msg.contains(QLatin1String("qrc:/PreviewPane.qml"), Qt::CaseInsensitive) ||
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

bool writeImage(const QString &path, int width, int height, const QColor &color, const char *format) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(color);
    return image.save(path, format);
}

QString configureLiveBackend(Backend &backend, const QString &dirPath) {
    static int counter = 0;
    const QString suffix = QStringLiteral("-%1").arg(++counter);
    backend.hyprland()->setTestMode(true);
    backend.hyprland()->setSnapshot({}, {});
    backend.omarchyControls()->setStateForTest({false, false, 0, {}});
    backend.setLaunchDisabledForTest(true);
    backend.setSyncBookmarksForTest(true);
    backend.setSettingsConfigPathForTest(dirPath + QStringLiteral("/settings%1.json").arg(suffix));
    backend.setWorktreeConfigPathForTest(dirPath + QStringLiteral("/worktrees%1.json").arg(suffix));
    backend.setUsageStatePathForTest(dirPath + QStringLiteral("/usage%1.json").arg(suffix));
    const QString clipboardPath = dirPath + QStringLiteral("/clipboard%1.json").arg(suffix);
    backend.setClipboardHistoryPathForTest(clipboardPath);
    return clipboardPath;
}

void writeClipboardHistory(const QString &path, const QJsonArray &items) {
    writeFile(path, QJsonDocument(items).toJson(QJsonDocument::Compact));
}

int selectTitle(Backend &backend, const QString &title) {
    const QVariantList rows = backend.results();
    for (int i = 0; i < rows.size(); ++i) {
        const QVariantMap row = rows.at(i).toMap();
        if (row.value(QStringLiteral("primaryTitle")).toString() == title) {
            backend.setSelectedIndex(i);
            return i;
        }
    }
    return -1;
}

QByteArray tinyGif() {
    // 1x1 GIF89a, one frame, black pixel.
    static const unsigned char bytes[] = {
        0x47, 0x49, 0x46, 0x38, 0x39, 0x61, 0x01, 0x00, 0x01, 0x00, 0x80, 0x00, 0x00,
        0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0x21, 0xf9, 0x04, 0x01, 0x00, 0x00, 0x00,
        0x00, 0x2c, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00, 0x00, 0x02, 0x02,
        0x44, 0x01, 0x00, 0x3b,
    };
    return QByteArray(reinterpret_cast<const char *>(bytes), sizeof(bytes));
}

QByteArray tinyPdf() {
    return QByteArrayLiteral(
        "%PDF-1.4\n"
        "1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n"
        "2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n"
        "3 0 obj << /Type /Page /Parent 2 0 R /MediaBox [0 0 240 120] /Contents 4 0 R >> endobj\n"
        "4 0 obj << /Length 44 >> stream\n"
        "0.2 0.5 0.9 rg 10 10 220 100 re f\n"
        "endstream endobj\n"
        "xref\n"
        "0 5\n"
        "0000000000 65535 f \n"
        "0000000009 00000 n \n"
        "0000000058 00000 n \n"
        "0000000115 00000 n \n"
        "0000000199 00000 n \n"
        "trailer << /Size 5 /Root 1 0 R >>\n"
        "startxref\n"
        "292\n"
        "%%EOF\n");
}

QString thumbnailCacheFilePath(const QString &cacheRoot,
                               const QString &sizeDir,
                               const QString &sourcePath) {
    const QString absPath = QFileInfo(sourcePath).absoluteFilePath();
    const QByteArray uriBytes = QUrl::fromLocalFile(absPath).toEncoded(QUrl::FullyEncoded);
    const QString md5 =
        QString::fromLatin1(QCryptographicHash::hash(uriBytes, QCryptographicHash::Md5).toHex());
    return cacheRoot + QLatin1Char('/') + sizeDir + QLatin1Char('/') + md5 + QStringLiteral(".png");
}

bool writeFreedesktopThumbnail(const QString &cacheRoot,
                               const QString &sizeDir,
                               const QString &sourcePath,
                               qint64 mtimeSecs,
                               qint64 sizeBytes,
                               const QColor &color,
                               const QMap<QString, QString> &extraText = {}) {
    const QString dest = thumbnailCacheFilePath(cacheRoot, sizeDir, sourcePath);
    QDir().mkpath(QFileInfo(dest).absolutePath());
    QImage image(256, 144, QImage::Format_RGB32);
    image.fill(color);
    const QString absPath = QFileInfo(sourcePath).absoluteFilePath();
    const QString uri = QString::fromUtf8(QUrl::fromLocalFile(absPath).toEncoded(QUrl::FullyEncoded));
    image.setText(QStringLiteral("Thumb::URI"), uri);
    image.setText(QStringLiteral("Thumb::MTime"), QString::number(mtimeSecs));
    if (sizeBytes >= 0)
        image.setText(QStringLiteral("Thumb::Size"), QString::number(sizeBytes));
    for (auto it = extraText.constBegin(); it != extraText.constEnd(); ++it)
        image.setText(it.key(), it.value());
    return image.save(dest, "PNG");
}

bool makeTinyVideo(const QString &outPath) {
    const QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty())
        return false;
    QProcess proc;
    proc.setStandardInputFile(QProcess::nullDevice());
    proc.start(ffmpeg, {
        QStringLiteral("-loglevel"), QStringLiteral("error"),
        QStringLiteral("-y"),
        QStringLiteral("-f"), QStringLiteral("lavfi"),
        QStringLiteral("-i"), QStringLiteral("testsrc=size=320x180:rate=10"),
        QStringLiteral("-t"), QStringLiteral("2"),
        QStringLiteral("-c:v"), QStringLiteral("mpeg4"),
        outPath,
    });
    return proc.waitForFinished(10000) &&
           proc.exitStatus() == QProcess::NormalExit &&
           proc.exitCode() == 0 &&
           QFileInfo::exists(outPath);
}

} // namespace

class PreviewTests : public QObject {
    Q_OBJECT

private slots:
    void previewBudgetsMatchRefinements() {
        QCOMPARE(FilePreviewService::kThumbnailMaxDimension, 384);
        QCOMPARE(FilePreviewService::kDecodedImageCacheBytes, qint64(2 * 1024 * 1024));
        QCOMPARE(FilePreviewService::kTextReadBytes, 16 * 1024);
        QCOMPARE(FilePreviewService::kMaxDisplayChars, 4096);
        QCOMPARE(FilePreviewService::kMaxDisplayLines, 120);
        QCOMPARE(FilePreviewService::kMaxCacheEntries, 128);
        QCOMPARE(FilePreviewService::kDefaultDebounceMs, 70);
        QVERIFY(FilePreviewService::kMaxDecoderTempBytes == 64LL * 1024LL * 1024LL);
    }

    void settingsPersistPreviewToggle() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("settings.json"));

        SettingsStore fresh(path);
        QVERIFY(fresh.load());
        QVERIFY(fresh.settings().filePreviewEnabled);
        QVERIFY(LauncherSettings::defaults().filePreviewEnabled);

        fresh.settings().filePreviewEnabled = false;
        QVERIFY(fresh.save());

        SettingsStore reloaded(path);
        QVERIFY(reloaded.load());
        QVERIFY(!reloaded.settings().filePreviewEnabled);

        // Existing v2 files without the new field keep previews enabled.
        writeFile(path,
                  "{\n  \"version\": 2,\n  \"fileSearchEnabled\": true\n}\n");
        SettingsStore legacy(path);
        QVERIFY(legacy.load());
        QVERIFY(legacy.settings().filePreviewEnabled);
    }

    void textPreviewIsImmediateThenBounded() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));

        QByteArray content;
        content.append("first line\r\nsecond\tline\r\n");
        for (int i = 0; i < 1400; ++i)
            content.append(QByteArray("line-") + QByteArray::number(i) + " abcdefghijklmnopqrstuvwxyz\n");
        const QString textPath = docsDir + QStringLiteral("/notes.txt");
        writeFile(textPath, content);

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setPanelVisible(true);

        backend.setQuery(QStringLiteral("f notes"));
        QVERIFY(backend.fileMode());
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("notes.txt"));

        // Metadata is available immediately, before the debounce/worker.
        const QVariantMap immediate = backend.preview();
        QCOMPARE(immediate.value(QStringLiteral("kind")).toString(), QStringLiteral("text"));
        QCOMPARE(immediate.value(QStringLiteral("name")).toString(), QStringLiteral("notes.txt"));
        QCOMPARE(immediate.value(QStringLiteral("typeLabel")).toString(), QStringLiteral("Text file"));
        QCOMPARE(immediate.value(QStringLiteral("displayPath")).toString(),
                 textPath);
        QVERIFY(immediate.value(QStringLiteral("textReady")).toBool() == false);
        QVERIFY(immediate.value(QStringLiteral("loading")).toBool());
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), 0);

        // The default debounce delays the worker by roughly 70 ms.
        QTest::qWait(20);
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), 0);

        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("textReady")).toBool(), 2000);
        const QVariantMap loaded = backend.preview();
        QCOMPARE(loaded.value(QStringLiteral("kind")).toString(), QStringLiteral("text"));
        QVERIFY(loaded.value(QStringLiteral("textTruncated")).toBool());
        QVERIFY(loaded.value(QStringLiteral("loading")).toBool() == false);
        const QString text = loaded.value(QStringLiteral("text")).toString();
        QVERIFY(text.startsWith(QStringLiteral("first line\nsecond\tline\n")));
        QVERIFY(text.size() <= FilePreviewService::kMaxDisplayChars);
        QVERIFY(text.count(QLatin1Char('\n')) < FilePreviewService::kMaxDisplayLines);
        QVERIFY(!text.contains(QLatin1Char('\r')));
    }

    void foldersUnsupportedMissingAndImages() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir + QStringLiteral("/Subfolder")));
        writeFile(docsDir + QStringLiteral("/archive.zip"), QByteArray("not really a zip"));
        writeFile(docsDir + QStringLiteral("/broken.pdf"), QByteArray("not really a pdf"));
        writeFile(docsDir + QStringLiteral("/vanishing.txt"), QByteArray("gone soon"));
        writeFile(docsDir + QStringLiteral("/empty.txt"), QByteArray());
        writeFile(docsDir + QStringLiteral("/binary.txt"), QByteArray("abc\0def", 7));
        QVERIFY(writeImage(docsDir + QStringLiteral("/wide.png"), 800, 400, QColor(30, 120, 210), "PNG"));
        writeFile(docsDir + QStringLiteral("/first.gif"), tinyGif());

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);

        const auto waitLoaded = [&](const QString &kind) {
            QTRY_VERIFY_WITH_TIMEOUT(
                backend.preview().value(QStringLiteral("kind")).toString() == kind &&
                    !backend.preview().value(QStringLiteral("loading")).toBool(),
                2000);
        };

        backend.setQuery(QStringLiteral("f Subfolder"));
        waitLoaded(QStringLiteral("folder"));
        QCOMPARE(backend.preview().value(QStringLiteral("typeLabel")).toString(), QStringLiteral("Folder"));
        QVERIFY(backend.preview().value(QStringLiteral("displayPath")).toString().endsWith(QStringLiteral("/Subfolder")));

        backend.setQuery(QStringLiteral("f archive"));
        waitLoaded(QStringLiteral("unsupported"));
        QCOMPARE(backend.preview().value(QStringLiteral("typeLabel")).toString(), QStringLiteral("Archive"));
        QVERIFY(backend.preview().value(QStringLiteral("message")).toString().contains(QStringLiteral("not available")));
        QVERIFY(!backend.preview().value(QStringLiteral("sizeLabel")).toString().isEmpty());

        backend.setQuery(QStringLiteral("f broken"));
        waitLoaded(QStringLiteral("pdf"));
        QCOMPARE(backend.preview().value(QStringLiteral("typeLabel")).toString(), QStringLiteral("PDF document"));
        QVERIFY(!backend.preview().value(QStringLiteral("imageReady")).toBool());
        QVERIFY(!backend.preview().value(QStringLiteral("sizeLabel")).toString().isEmpty());
        QVERIFY(!backend.preview().value(QStringLiteral("message")).toString().isEmpty());

        // Build the snapshot while the file exists, then remove it before selection.
        QVERIFY(QFile::remove(docsDir + QStringLiteral("/vanishing.txt")));
        backend.setQuery(QStringLiteral("f vanishing"));
        waitLoaded(QStringLiteral("unavailable"));
        QVERIFY(backend.preview().value(QStringLiteral("message")).toString().contains(QStringLiteral("unavailable")));

        backend.setQuery(QStringLiteral("f wide"));
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        const QString url = backend.preview().value(QStringLiteral("imageUrl")).toString();
        QVERIFY(url.startsWith(QStringLiteral("image://filepreview/")));
        QVERIFY(!backend.preview().value(QStringLiteral("sizeLabel")).toString().isEmpty());
        auto provider = std::unique_ptr<QQuickImageProvider>(backend.createFilePreviewImageProvider());
        QVERIFY(provider != nullptr);
        QSize reported;
        const QImage thumb = provider->requestImage(url.mid(QStringLiteral("image://filepreview/").size()),
                                                    &reported, QSize());
        QVERIFY(!thumb.isNull());
        QCOMPARE(thumb.size(), reported);
        QCOMPARE(thumb.width(), 384);
        QCOMPARE(thumb.height(), 192);
        QVERIFY(thumb.width() <= FilePreviewService::kThumbnailMaxDimension);
        QVERIFY(thumb.height() <= FilePreviewService::kThumbnailMaxDimension);

        backend.setQuery(QStringLiteral("f first"));
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        QCOMPARE(backend.preview().value(QStringLiteral("typeLabel")).toString(), QStringLiteral("GIF image"));

        backend.setQuery(QStringLiteral("f empty"));
        waitLoaded(QStringLiteral("text"));
        QVERIFY(backend.preview().value(QStringLiteral("textReady")).toBool());
        QVERIFY(backend.preview().value(QStringLiteral("text")).toString().isEmpty());
        QCOMPARE(backend.preview().value(QStringLiteral("message")).toString(), QStringLiteral("Empty file"));

        backend.setQuery(QStringLiteral("f binary"));
        waitLoaded(QStringLiteral("unsupported"));
        QCOMPARE(backend.preview().value(QStringLiteral("message")).toString(),
                 QStringLiteral("No preview for binary files"));
    }

    void oversizedImagesAreRejectedBeforeDecoding() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));

        // Sparse 33 MiB file exceeds the encoded image file cap.
        const QString hugeFile = docsDir + QStringLiteral("/huge.png");
        {
            QFile f(hugeFile);
            QVERIFY(f.open(QIODevice::WriteOnly));
            QVERIFY(f.resize(33LL * 1024LL * 1024LL));
        }

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);

        backend.setQuery(QStringLiteral("f huge"));
        QTRY_COMPARE_WITH_TIMEOUT(backend.preview().value(QStringLiteral("kind")).toString(),
                                  QStringLiteral("unsupported"), 2000);
        QCOMPARE(backend.preview().value(QStringLiteral("message")).toString(),
                 QStringLiteral("Image is too large to preview"));
        QVERIFY(!backend.preview().value(QStringLiteral("imageReady")).toBool());
    }

    void cacheIsBoundedAndCachedSelectionIsSynchronous() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));
        for (int i = 0; i < 5; ++i) {
            QVERIFY(writeImage(docsDir + QStringLiteral("/photo%1.png").arg(i),
                               640, 640, QColor(20 * i, 80, 200 - 20 * i), "PNG"));
        }

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("f photo"));

        const auto waitForTitle = [&](const QString &title) {
            QVERIFY(selectTitle(backend, title) >= 0);
            QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 3000);
            QCOMPARE(backend.preview().value(QStringLiteral("name")).toString(), title);
            QVERIFY(backend.filePreviewCacheImageBytesForTest() > 0);
            QVERIFY(backend.filePreviewCacheImageBytesForTest() <=
                    FilePreviewService::kDecodedImageCacheBytes);
            QVERIFY(backend.filePreviewCacheEntriesForTest() <=
                    FilePreviewService::kMaxCacheEntries);
        };
        waitForTitle(QStringLiteral("photo0.png"));
        waitForTitle(QStringLiteral("photo1.png"));
        waitForTitle(QStringLiteral("photo2.png"));
        waitForTitle(QStringLiteral("photo3.png"));
        waitForTitle(QStringLiteral("photo4.png"));

        // Select a still-cached image again: content is available without a worker round-trip.
        QVERIFY(selectTitle(backend, QStringLiteral("photo3.png")) >= 0);
        QVERIFY(backend.preview().value(QStringLiteral("imageReady")).toBool());
        QCOMPARE(backend.preview().value(QStringLiteral("name")).toString(), QStringLiteral("photo3.png"));
        const int runs = backend.filePreviewWorkerRunsForTest();
        QTest::qWait(120);
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), runs);
    }

    void clipboardImageAndTextPreviews() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("shot.png"));
        QVERIFY(writeImage(imagePath, 800, 400, QColor(50, 120, 220), "PNG"));
        const QString missingPath = dir.filePath(QStringLiteral("missing.png"));
        const QString shortText = QStringLiteral("hello clipboard world");
        QString longText;
        for (int i = 0; i < 120; ++i)
            longText += QStringLiteral("clipboard line %1 with some content here\n").arg(i);

        QJsonArray items;
        items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                 {QStringLiteral("path"), imagePath}});
        items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                 {QStringLiteral("text"), shortText}});
        items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                 {QStringLiteral("text"), longText}});
        items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                 {QStringLiteral("path"), missingPath}});

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        const QString clipboardPath = configureLiveBackend(backend, dir.path());
        writeClipboardHistory(clipboardPath, items);
        backend.setClipboardEnabled(true);
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("cb "));
        QVERIFY(backend.clipboardMode());
        QTRY_VERIFY_WITH_TIMEOUT(!backend.clipboardLoading(), 2000);
        QTRY_COMPARE(backend.resultCount(), 4);
        const QVariantList clipboardRows = backend.results();
        const QVariantMap clipboardImageRow = clipboardRows.at(0).toMap();
        const QVariantMap clipboardTextRow = clipboardRows.at(1).toMap();
        QCOMPARE(clipboardImageRow.value(QStringLiteral("iconName")).toString(),
                 QStringLiteral("image"));
        QCOMPARE(clipboardImageRow.value(QStringLiteral("detail")).toString(),
                 QStringLiteral("#1"));
        QCOMPARE(clipboardImageRow.value(QStringLiteral("typeLabel")).toString(),
                 QStringLiteral("Clipboard image"));
        QCOMPARE(clipboardImageRow.value(QStringLiteral("detailWithoutIcons")).toString(),
                 QStringLiteral("image · #1"));
        QCOMPARE(clipboardTextRow.value(QStringLiteral("iconName")).toString(),
                 QStringLiteral("text-align-left"));
        QCOMPARE(clipboardTextRow.value(QStringLiteral("detail")).toString(),
                 QStringLiteral("#2"));
        QCOMPARE(clipboardTextRow.value(QStringLiteral("typeLabel")).toString(),
                 QStringLiteral("Clipboard text"));
        QCOMPARE(clipboardTextRow.value(QStringLiteral("accessibleDetail")).toString(),
                 QStringLiteral("Clipboard text · #2"));
        QCOMPARE(clipboardTextRow.value(QStringLiteral("detailWithoutIcons")).toString(),
                 QStringLiteral("%1 chars · #2").arg(shortText.size()));

        QVERIFY(selectTitle(backend, QStringLiteral("shot.png")) >= 0);
        const QVariantMap immediate = backend.preview();
        QCOMPARE(immediate.value(QStringLiteral("kind")).toString(), QStringLiteral("image"));
        QCOMPARE(immediate.value(QStringLiteral("context")).toString(), QStringLiteral("clipboard"));
        QCOMPARE(immediate.value(QStringLiteral("typeLabel")).toString(), QStringLiteral("Clipboard image"));
        QCOMPARE(immediate.value(QStringLiteral("displayPath")).toString(), QStringLiteral("Clipboard history · #1"));
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        const QVariantMap image = backend.preview();
        QCOMPARE(image.value(QStringLiteral("name")).toString(), QStringLiteral("shot.png"));
        QCOMPARE(image.value(QStringLiteral("dimensionsLabel")).toString(), QStringLiteral("800 × 400"));
        QVERIFY(!image.value(QStringLiteral("sizeLabel")).toString().isEmpty());
        QVERIFY(image.value(QStringLiteral("modifiedLabel")).toString().isEmpty());
        QVERIFY(image.value(QStringLiteral("imageUrl")).toString().startsWith(QStringLiteral("image://filepreview/")));
        QVERIFY(backend.filePreviewCacheImageBytesForTest() > 0);
        QVERIFY(backend.filePreviewCacheImageBytesForTest() <= FilePreviewService::kDecodedImageCacheBytes);

        QVERIFY(selectTitle(backend, shortText) >= 0);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("textReady")).toBool(), 2000);
        const QVariantMap text = backend.preview();
        QCOMPARE(text.value(QStringLiteral("context")).toString(), QStringLiteral("clipboard"));
        QCOMPARE(text.value(QStringLiteral("typeLabel")).toString(), QStringLiteral("Clipboard text"));
        QCOMPARE(text.value(QStringLiteral("text")).toString(), shortText);
        QCOMPARE(text.value(QStringLiteral("sizeLabel")).toString(),
                 QStringLiteral("%1 chars").arg(shortText.size()));
        QCOMPARE(text.value(QStringLiteral("displayPath")).toString(), QStringLiteral("Clipboard history · #2"));
        QVERIFY(!text.value(QStringLiteral("textTruncated")).toBool());
        QVERIFY(text.value(QStringLiteral("modifiedLabel")).toString().isEmpty());

        backend.setSelectedIndex(2);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("textReady")).toBool(), 2000);
        const QVariantMap longPreview = backend.preview();
        QVERIFY(longPreview.value(QStringLiteral("textTruncated")).toBool());
        const QString longSnippet = longPreview.value(QStringLiteral("text")).toString();
        QVERIFY(longSnippet.size() <= FilePreviewService::kMaxDisplayChars);
        QVERIFY(longSnippet.startsWith(QStringLiteral("clipboard line 0")));
        QCOMPARE(longPreview.value(QStringLiteral("displayPath")).toString(), QStringLiteral("Clipboard history · #3"));
        QVERIFY(backend.filePreviewCacheTextCharsForTest() > 0);
        QVERIFY(backend.filePreviewCacheTextCharsForTest() <= FilePreviewService::kTextCacheMaxChars);

        backend.setSelectedIndex(3);
        QTRY_VERIFY_WITH_TIMEOUT(
            backend.preview().value(QStringLiteral("kind")).toString() == QStringLiteral("unavailable") &&
                !backend.preview().value(QStringLiteral("loading")).toBool(),
            2000);
        QCOMPARE(backend.preview().value(QStringLiteral("typeLabel")).toString(), QStringLiteral("Clipboard image"));
        QVERIFY(backend.preview().value(QStringLiteral("message")).toString().contains(QStringLiteral("unavailable")));
        QCOMPARE(backend.preview().value(QStringLiteral("displayPath")).toString(), QStringLiteral("Clipboard history · #4"));

        // Clearing sensitive state drops clipboard previews and caches immediately.
        QVERIFY(selectTitle(backend, QStringLiteral("shot.png")) >= 0);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        backend.clearSensitiveCaches();
        QVERIFY(!backend.clipboardMode());
        QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("none"));
        QCOMPARE(backend.filePreviewCacheEntriesForTest(), 0);
        QCOMPARE(backend.filePreviewCacheImageBytesForTest(), 0);
        QCOMPARE(backend.filePreviewCacheTextCharsForTest(), 0);
    }

    void clipboardOptInPlaceholderAndToggle() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("shot.png"));
        QVERIFY(writeImage(imagePath, 300, 300, QColor(20, 160, 90), "PNG"));

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        const QString clipboardPath = configureLiveBackend(backend, dir.path());
        writeClipboardHistory(clipboardPath,
                              QJsonArray{QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                                     {QStringLiteral("path"), imagePath}}});
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("cb "));
        QVERIFY(backend.clipboardMode());
        QCOMPARE(backend.selectedEntryId(), QStringLiteral("launcher:enable-clipboard"));
        QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("none"));
        QCOMPARE(backend.preview().value(QStringLiteral("context")).toString(), QStringLiteral("clipboard"));
        QVERIFY(backend.preview().value(QStringLiteral("message")).toString()
                    .contains(QStringLiteral("Enable clipboard history")));
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), 0);

        backend.setClipboardEnabled(true);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.clipboardLoading(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        QCOMPARE(backend.preview().value(QStringLiteral("name")).toString(), QStringLiteral("shot.png"));
        const int runs = backend.filePreviewWorkerRunsForTest();

        backend.setFilePreviewEnabled(false);
        QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("none"));
        QTest::qWait(100);
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), runs);

        backend.setFilePreviewEnabled(true);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        QVERIFY(backend.filePreviewCacheImageBytesForTest() > 0);

        // Leaving clipboard mode clears clipboard-derived preview values and cache.
        backend.setQuery(QString());
        QVERIFY(!backend.clipboardMode());
        QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("none"));
        QCOMPARE(backend.filePreviewCacheEntriesForTest(), 0);
        QCOMPARE(backend.filePreviewCacheImageBytesForTest(), 0);
    }

    void clipboardImageCacheStaysBounded() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QJsonArray items;
        for (int i = 0; i < 5; ++i) {
            const QString path = dir.filePath(QStringLiteral("clip%1.png").arg(i));
            QVERIFY(writeImage(path, 640, 640, QColor(30 * i, 90, 200 - 20 * i), "PNG"));
            items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                     {QStringLiteral("path"), path}});
        }
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        const QString clipboardPath = configureLiveBackend(backend, dir.path());
        writeClipboardHistory(clipboardPath, items);
        backend.setClipboardEnabled(true);
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("cb "));
        QVERIFY(backend.clipboardMode());
        QTRY_VERIFY_WITH_TIMEOUT(!backend.clipboardLoading(), 2000);
        QTRY_COMPARE(backend.resultCount(), 5);
        for (int i = 0; i < 5; ++i) {
            QVERIFY(selectTitle(backend, QStringLiteral("clip%1.png").arg(i)) >= 0);
            QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
            QVERIFY(backend.filePreviewCacheImageBytesForTest() > 0);
            QVERIFY(backend.filePreviewCacheImageBytesForTest() <=
                    FilePreviewService::kDecodedImageCacheBytes);
        }
    }

    void textCacheIsBounded() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));
        QByteArray content;
        for (int line = 0; line < 700; ++line)
            content.append("0123456789abcdefghijklmnopqrstuvwxyz0123456789abcdefghijklmnopqrstuv\n");
        for (int i = 0; i < 20; ++i)
            writeFile(docsDir + QStringLiteral("/doc%1.txt").arg(i), content);

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("f doc"));
        QTRY_COMPARE(backend.resultCount(), 20);
        for (int i = 0; i < 20; ++i) {
            QVERIFY(selectTitle(backend, QStringLiteral("doc%1.txt").arg(i)) >= 0);
            QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("textReady")).toBool(), 2000);
            QVERIFY(backend.filePreviewCacheTextCharsForTest() <=
                    FilePreviewService::kTextCacheMaxChars);
        }
        QVERIFY(backend.filePreviewCacheTextCharsForTest() > 0);
        backend.setPanelVisible(false);
        QCOMPARE(backend.filePreviewCacheTextCharsForTest(), 0);
    }

    void rapidSelectionUsesOneWorkerAndLatestWins() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));
        for (const QString &name : {QStringLiteral("a.txt"), QStringLiteral("b.txt"), QStringLiteral("c.txt")}) {
            writeFile(docsDir + QLatin1Char('/') + name, QByteArray("content for ") + name.toUtf8());
        }

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(5);
        backend.setFilePreviewWorkerDelayMsForTest(150);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("f txt"));
        QTRY_COMPARE(backend.resultCount(), 3);

        QVERIFY(selectTitle(backend, QStringLiteral("a.txt")) >= 0);
        QTRY_COMPARE_WITH_TIMEOUT(backend.filePreviewWorkerRunsForTest(), 1, 1000);

        QVERIFY(selectTitle(backend, QStringLiteral("b.txt")) >= 0);
        QTest::qWait(25);
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), 1);

        QVERIFY(selectTitle(backend, QStringLiteral("c.txt")) >= 0);
        QTest::qWait(25);
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), 1);

        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("textReady")).toBool(), 3000);
        QCOMPARE(backend.preview().value(QStringLiteral("name")).toString(), QStringLiteral("c.txt"));
        QVERIFY(backend.preview().value(QStringLiteral("text")).toString().contains(QStringLiteral("c.txt")));
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), 2);

        backend.setFilePreviewWorkerDelayMsForTest(0);
    }

    void hiddenPanelDoesNoBackgroundWorkAndClearsCache() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));
        QVERIFY(writeImage(docsDir + QStringLiteral("/one.png"), 500, 500, QColor(200, 30, 30), "PNG"));
        writeFile(docsDir + QStringLiteral("/two.txt"), QByteArray("second file"));

        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setPanelVisible(true);
        backend.setQuery(QStringLiteral("f one"));
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 3000);
        QVERIFY(backend.filePreviewCacheImageBytesForTest() > 0);
        const int runs = backend.filePreviewWorkerRunsForTest();

        backend.setPanelVisible(false);
        QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("none"));
        QCOMPARE(backend.filePreviewCacheEntriesForTest(), 0);
        QCOMPARE(backend.filePreviewCacheImageBytesForTest(), 0);
        QCOMPARE(backend.filePreviewCacheTextCharsForTest(), 0);

        backend.setQuery(QStringLiteral("f two"));
        QTest::qWait(150);
        QCOMPARE(backend.filePreviewWorkerRunsForTest(), runs);
        QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("none"));

        // Showing again resumes previews for the current file-mode selection.
        backend.setPanelVisible(true);
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("textReady")).toBool(), 2000);
        QCOMPARE(backend.preview().value(QStringLiteral("name")).toString(), QStringLiteral("two.txt"));
    }

    void qmlOnlyExpandsInDedicatedFileModeAndTogglesWithShortcut() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString docsDir = dir.filePath(QStringLiteral("Docs"));
        QVERIFY(QDir().mkpath(docsDir));
        writeFile(docsDir + QStringLiteral("/note.txt"), QByteArray("hello preview text\n"));
        writeFile(docsDir + QStringLiteral("/other.txt"), QByteArray("second preview text\n"));
        writeFile(docsDir + QStringLiteral("/bundle.zip"), QByteArray("zip bytes"));
        writeFile(docsDir + QStringLiteral("/report.pdf"), tinyPdf());
        QVERIFY(writeImage(docsDir + QStringLiteral("/photo.png"), 600, 300, QColor(40, 100, 220), "PNG"));

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        configureLiveBackend(backend, dir.path());
        backend.setFileIndexSnapshotForTest(FileIndex::build({docsDir}));
        backend.setFilePreviewDebounceMsForTest(0);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        engine.addImageProvider(QStringLiteral("filepreview"), backend.createFilePreviewImageProvider());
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
        auto *toggle = win->findChild<QQuickItem *>(QStringLiteral("previewToggleButton"));
        QVERIFY(resultList && toggle);
        QQuickItem *previewPane = nullptr;
        QQuickItem *previewTitle = nullptr;
        QQuickItem *previewText = nullptr;
        QQuickItem *previewImage = nullptr;
        QQuickItem *previewMessage = nullptr;

        // Compact by default and during global search even when a file result matches.
        QCOMPARE(win->width(), 750);
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        backend.setQuery(QStringLiteral("note"));
        QVERIFY(!backend.fileMode());
        QVERIFY(backend.resultCount() > 0);
        QCOMPARE(win->width(), 750);
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);

        // Offscreen's virtual screen is narrow (800px): dedicated file mode stays compact without room.
        backend.setQuery(QStringLiteral("f note"));
        QVERIFY(backend.fileMode());
        QCOMPARE(win->width(), 750);
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        QVERIFY(!backend.preview().value(QStringLiteral("textReady")).toBool());

        // Force the wide layout: the lazy preview pane loads and the launcher expands.
        win->setProperty("forcePreviewPane", true);
        QTRY_COMPARE(win->width(), 1000);
        QTRY_VERIFY((previewPane = win->findChild<QQuickItem *>(QStringLiteral("previewPane"))) != nullptr);
        QTRY_VERIFY(previewPane->isVisible());
        previewTitle = win->findChild<QQuickItem *>(QStringLiteral("previewTitle"));
        previewText = win->findChild<QQuickItem *>(QStringLiteral("previewText"));
        previewImage = win->findChild<QQuickItem *>(QStringLiteral("previewImage"));
        previewMessage = win->findChild<QQuickItem *>(QStringLiteral("previewMessage"));
        QVERIFY(previewTitle && previewText && previewImage && previewMessage);
        QVERIFY(toggle->isVisible());
        QTRY_COMPARE(resultList->width(), 660.0);
        for (QQuickItem *kindLabel : win->findChildren<QQuickItem *>(QStringLiteral("resultKindLabel"))) {
            if (kindLabel->isVisible())
                QVERIFY(kindLabel->property("text").toString() != QStringLiteral("File"));
        }
        QTRY_COMPARE(previewTitle->property("text").toString(), QStringLiteral("note.txt"));
        QTRY_COMPARE(previewText->property("text").toString(), QStringLiteral("hello preview text\n"));
        QTRY_VERIFY(previewText->isVisible());
        QVERIFY(!previewImage->isVisible());

        // Selecting another file hides the previous content before the next preview arrives.
        backend.setFilePreviewDebounceMsForTest(200);
        backend.setQuery(QStringLiteral("f txt"));
        QVERIFY(backend.fileMode());
        QVERIFY(selectTitle(backend, QStringLiteral("other.txt")) >= 0);
        QVERIFY(!backend.preview().value(QStringLiteral("textReady")).toBool());
        QVERIFY(backend.preview().value(QStringLiteral("text")).toString().isEmpty());
        QCoreApplication::processEvents();
        QTRY_VERIFY(!previewText->isVisible());
        QTRY_COMPARE(previewTitle->property("text").toString(), QStringLiteral("other.txt"));
        QTRY_COMPARE_WITH_TIMEOUT(previewText->property("text").toString(),
                                  QStringLiteral("second preview text\n"), 2000);
        QTRY_VERIFY(previewText->isVisible());

        // Unsupported files keep icon and metadata with an explanation.
        backend.setFilePreviewDebounceMsForTest(0);
        backend.setQuery(QStringLiteral("f bundle"));
        QTRY_COMPARE(previewTitle->property("text").toString(), QStringLiteral("bundle.zip"));
        QTRY_COMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("unsupported"));
        QTRY_VERIFY(previewMessage->isVisible());
        QVERIFY(previewMessage->property("text").toString().contains(QStringLiteral("not available")));
        QVERIFY(!previewText->isVisible());
        QVERIFY(!previewImage->isVisible());
        QCOMPARE(win->width(), 1000);

        // PDF preview renders a thumbnail through the image provider with page count metadata.
        if (!QStandardPaths::findExecutable(QStringLiteral("pdftoppm")).isEmpty()) {
            backend.setQuery(QStringLiteral("f report"));
            QTRY_COMPARE(previewTitle->property("text").toString(), QStringLiteral("report.pdf"));
            QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 4000);
            QCOMPARE(backend.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("pdf"));
            QCOMPARE(backend.preview().value(QStringLiteral("metaLabel")).toString(), QStringLiteral("1 page"));
            QTRY_VERIFY_WITH_TIMEOUT(previewImage->isVisible(), 2000);
            QCOMPARE(previewImage->property("source").toUrl().scheme(), QStringLiteral("image"));
            QVERIFY(!previewText->isVisible());
            QVERIFY(!previewMessage->isVisible());
            auto *detailText = win->findChild<QQuickItem *>(QStringLiteral("previewDetail"));
            QVERIFY(detailText != nullptr);
            QVERIFY(detailText->property("text").toString().contains(QStringLiteral("1 page")));
        }

        // Image preview loads through the image provider and stays within the pane.
        backend.setQuery(QStringLiteral("f photo"));
        QTRY_VERIFY_WITH_TIMEOUT(backend.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        QTRY_VERIFY_WITH_TIMEOUT(previewImage->isVisible(), 2000);
        QCOMPARE(previewImage->property("source").toUrl().scheme(), QStringLiteral("image"));
        QVERIFY(!previewText->isVisible());
        QVERIFY(!previewMessage->isVisible());

        // Ctrl+Shift+P toggles previews off and back on, returning to compact width when off.
        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(!backend.filePreviewEnabled());
        QTRY_COMPARE(win->width(), 750);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(backend.filePreviewEnabled());
        QTRY_COMPARE(win->width(), 1000);
        QTRY_VERIFY((previewPane = win->findChild<QQuickItem *>(QStringLiteral("previewPane"))) != nullptr);
        QTRY_VERIFY(previewPane->isVisible());

        // Disabling previews returns to the existing compact launcher.
        backend.setFilePreviewEnabled(false);
        QTRY_COMPARE(win->width(), 750);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        backend.setFilePreviewEnabled(true);
        QTRY_COMPARE(win->width(), 1000);
        QTRY_VERIFY((previewPane = win->findChild<QQuickItem *>(QStringLiteral("previewPane"))) != nullptr);
        QTRY_VERIFY(previewPane->isVisible());

        // Leaving file mode always restores the compact launcher.
        backend.setQuery(QStringLiteral("note"));
        QTRY_COMPARE(win->width(), 750);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);

        QCOMPARE(g_qmlWarnings, 0);
    }

    void pdfAndVideoFreedesktopCacheAndValidation() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cacheRoot = dir.filePath(QStringLiteral("thumbnails"));
        const QString pdfPath = dir.filePath(QStringLiteral("doc.pdf"));
        const QString videoPath = dir.filePath(QStringLiteral("clip.mp4"));
        const QString stalePdfPath = dir.filePath(QStringLiteral("stale.pdf"));
        const QString wrongSizeVideoPath = dir.filePath(QStringLiteral("wrong-size.mp4"));
        const QString symlinkPdfPath = dir.filePath(QStringLiteral("symlink.pdf"));
        writeFile(pdfPath, tinyPdf());
        writeFile(videoPath, QByteArray("video bytes"));
        writeFile(stalePdfPath, tinyPdf());
        writeFile(wrongSizeVideoPath, QByteArray("video bytes"));
        writeFile(symlinkPdfPath, tinyPdf());

        const QFileInfo pdfFi(pdfPath);
        const QFileInfo videoFi(videoPath);
        const QFileInfo staleFi(stalePdfPath);
        const QFileInfo wrongSizeFi(wrongSizeVideoPath);
        const QFileInfo symlinkFi(symlinkPdfPath);

        QVERIFY(writeFreedesktopThumbnail(
            cacheRoot, QStringLiteral("large"), pdfPath,
            pdfFi.lastModified().toSecsSinceEpoch(), pdfFi.size(), QColor(20, 120, 220),
            {{QStringLiteral("Thumb::Document::Pages"), QStringLiteral("7")}}));
        QVERIFY(writeFreedesktopThumbnail(
            cacheRoot, QStringLiteral("x-large"), videoPath,
            videoFi.lastModified().toSecsSinceEpoch(), videoFi.size(), QColor(220, 90, 20),
            {{QStringLiteral("Thumb::Movie::Length"), QStringLiteral("125")},
             {QStringLiteral("Thumb::Image::Width"), QStringLiteral("1920")},
             {QStringLiteral("Thumb::Image::Height"), QStringLiteral("1080")}}));
        // Stale mtime must be rejected.
        QVERIFY(writeFreedesktopThumbnail(
            cacheRoot, QStringLiteral("large"), stalePdfPath,
            staleFi.lastModified().toSecsSinceEpoch() - 10, staleFi.size(), QColor(120, 20, 20)));
        // Mismatched size must be rejected.
        QVERIFY(writeFreedesktopThumbnail(
            cacheRoot, QStringLiteral("large"), wrongSizeVideoPath,
            wrongSizeFi.lastModified().toSecsSinceEpoch(), wrongSizeFi.size() + 1, QColor(20, 20, 120)));
        // Symlinked cache entry must be rejected.
        const QString realThumb = dir.filePath(QStringLiteral("real-thumb.png"));
        QVERIFY(writeImage(realThumb, 128, 128, QColor(10, 200, 10), "PNG"));
        const QString linkDest = thumbnailCacheFilePath(cacheRoot, QStringLiteral("large"), symlinkPdfPath);
        QDir().mkpath(QFileInfo(linkDest).absolutePath());
        QVERIFY(QFile::link(realThumb, linkDest));

        FilePreviewService service;
        service.setDebounceMsForTest(0);
        service.setThumbnailCacheDirForTest(cacheRoot);
        service.setExternalThumbnailersEnabledForTest(false);
        service.setVisible(true);
        service.setEnabled(true);
        service.setPaneAvailable(true);

        service.selectFile(pdfPath, QStringLiteral("doc.pdf"), false);
        QTRY_VERIFY_WITH_TIMEOUT(service.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        QCOMPARE(service.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("pdf"));
        QCOMPARE(service.preview().value(QStringLiteral("metaLabel")).toString(), QStringLiteral("7 pages"));
        QVERIFY(service.preview().value(QStringLiteral("dimensionsLabel")).toString().isEmpty());
        QCOMPARE(service.thumbnailCacheHitCountForTest(), 1);
        QCOMPARE(service.subprocessRunCountForTest(), 0);

        service.selectFile(videoPath, QStringLiteral("clip.mp4"), false);
        QTRY_VERIFY_WITH_TIMEOUT(service.preview().value(QStringLiteral("imageReady")).toBool(), 2000);
        QCOMPARE(service.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("video"));
        QCOMPARE(service.preview().value(QStringLiteral("metaLabel")).toString(), QStringLiteral("02:05"));
        QCOMPARE(service.preview().value(QStringLiteral("dimensionsLabel")).toString(),
                 QStringLiteral("1920 × 1080"));
        QCOMPARE(service.thumbnailCacheHitCountForTest(), 2);
        QCOMPARE(service.subprocessRunCountForTest(), 0);

        service.selectFile(stalePdfPath, QStringLiteral("stale.pdf"), false);
        QTRY_VERIFY_WITH_TIMEOUT(!service.preview().value(QStringLiteral("loading")).toBool(), 2000);
        QVERIFY(!service.preview().value(QStringLiteral("imageReady")).toBool());
        QCOMPARE(service.preview().value(QStringLiteral("message")).toString(),
                 QStringLiteral("No cached PDF preview available"));

        service.selectFile(wrongSizeVideoPath, QStringLiteral("wrong-size.mp4"), false);
        QTRY_VERIFY_WITH_TIMEOUT(!service.preview().value(QStringLiteral("loading")).toBool(), 2000);
        QVERIFY(!service.preview().value(QStringLiteral("imageReady")).toBool());
        QCOMPARE(service.preview().value(QStringLiteral("message")).toString(),
                 QStringLiteral("No cached video preview available"));

        service.selectFile(symlinkPdfPath, QStringLiteral("symlink.pdf"), false);
        QTRY_VERIFY_WITH_TIMEOUT(!service.preview().value(QStringLiteral("loading")).toBool(), 2000);
        QVERIFY(!service.preview().value(QStringLiteral("imageReady")).toBool());
        QCOMPARE(service.thumbnailCacheHitCountForTest(), 2);
        QCOMPARE(service.subprocessRunCountForTest(), 0);
    }

    void pdfAndVideoSubprocessThumbnails() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString emptyCache = dir.filePath(QStringLiteral("empty-cache"));
        const QString pdfPath = dir.filePath(QStringLiteral("sample.pdf"));
        const QString corruptPdfPath = dir.filePath(QStringLiteral("corrupt.pdf"));
        const QString videoPath = dir.filePath(QStringLiteral("sample.mp4"));
        const QString corruptVideoPath = dir.filePath(QStringLiteral("corrupt.mp4"));
        writeFile(pdfPath, tinyPdf());
        writeFile(corruptPdfPath, QByteArray("not a pdf"));
        writeFile(corruptVideoPath, QByteArray("not a video"));

        FilePreviewService service;
        service.setDebounceMsForTest(0);
        service.setThumbnailCacheDirForTest(emptyCache);
        service.setVisible(true);
        service.setEnabled(true);
        service.setPaneAvailable(true);
        auto provider = std::unique_ptr<QQuickImageProvider>(service.createImageProvider());

        if (!QStandardPaths::findExecutable(QStringLiteral("pdftoppm")).isEmpty()) {
            service.selectFile(pdfPath, QStringLiteral("sample.pdf"), false);
            QTRY_VERIFY_WITH_TIMEOUT(service.preview().value(QStringLiteral("imageReady")).toBool(), 5000);
            QCOMPARE(service.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("pdf"));
            if (!QStandardPaths::findExecutable(QStringLiteral("pdfinfo")).isEmpty())
                QCOMPARE(service.preview().value(QStringLiteral("metaLabel")).toString(), QStringLiteral("1 page"));
            const QString url = service.preview().value(QStringLiteral("imageUrl")).toString();
            QSize reported;
            const QImage thumb = provider->requestImage(
                url.mid(QStringLiteral("image://filepreview/").size()), &reported, QSize());
            QVERIFY(!thumb.isNull());
            QVERIFY(thumb.width() <= FilePreviewService::kThumbnailMaxDimension);
            QVERIFY(thumb.height() <= FilePreviewService::kThumbnailMaxDimension);
            QVERIFY(service.subprocessRunCountForTest() >= 1);
            QVERIFY(service.cacheImageBytesForTest() <= FilePreviewService::kDecodedImageCacheBytes);

            service.selectFile(corruptPdfPath, QStringLiteral("corrupt.pdf"), false);
            QTRY_VERIFY_WITH_TIMEOUT(!service.preview().value(QStringLiteral("loading")).toBool(), 5000);
            QCOMPARE(service.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("pdf"));
            QVERIFY(!service.preview().value(QStringLiteral("imageReady")).toBool());
            QCOMPARE(service.preview().value(QStringLiteral("message")).toString(),
                     QStringLiteral("Couldn't preview PDF"));
        }

        if (makeTinyVideo(videoPath)) {
            service.selectFile(videoPath, QStringLiteral("sample.mp4"), false);
            QTRY_VERIFY_WITH_TIMEOUT(service.preview().value(QStringLiteral("imageReady")).toBool(), 5000);
            QCOMPARE(service.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("video"));
            if (!QStandardPaths::findExecutable(QStringLiteral("ffprobe")).isEmpty()) {
                QCOMPARE(service.preview().value(QStringLiteral("metaLabel")).toString(), QStringLiteral("00:02"));
                QCOMPARE(service.preview().value(QStringLiteral("dimensionsLabel")).toString(),
                         QStringLiteral("320 × 180"));
            }
            const QString url = service.preview().value(QStringLiteral("imageUrl")).toString();
            QSize reported;
            const QImage thumb = provider->requestImage(
                url.mid(QStringLiteral("image://filepreview/").size()), &reported, QSize());
            QVERIFY(!thumb.isNull());
            QVERIFY(thumb.width() <= FilePreviewService::kThumbnailMaxDimension);
            QVERIFY(thumb.height() <= FilePreviewService::kThumbnailMaxDimension);
            QVERIFY(service.cacheImageBytesForTest() <= FilePreviewService::kDecodedImageCacheBytes);

            service.selectFile(corruptVideoPath, QStringLiteral("corrupt.mp4"), false);
            QTRY_VERIFY_WITH_TIMEOUT(!service.preview().value(QStringLiteral("loading")).toBool(), 5000);
            QCOMPARE(service.preview().value(QStringLiteral("kind")).toString(), QStringLiteral("video"));
            QVERIFY(!service.preview().value(QStringLiteral("imageReady")).toBool());
            QCOMPARE(service.preview().value(QStringLiteral("message")).toString(),
                     QStringLiteral("Couldn't preview video"));
        }

        // Clearing drops PDF/video thumbnails just like image previews.
        service.clearAll();
        QCOMPARE(service.cacheImageBytesForTest(), 0);
        QCOMPARE(service.cacheEntryCountForTest(), 0);
    }

    void qmlClipboardPreviewsExpandAndShowImageAndText() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString imagePath = dir.filePath(QStringLiteral("shot.png"));
        QVERIFY(writeImage(imagePath, 500, 300, QColor(90, 50, 200), "PNG"));
        const QString textValue = QStringLiteral("hello clipboard");
        QJsonArray items;
        items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("image")},
                                 {QStringLiteral("path"), imagePath}});
        items.append(QJsonObject{{QStringLiteral("type"), QStringLiteral("text")},
                                 {QStringLiteral("text"), textValue}});

        Theme theme(dir.filePath(QStringLiteral("missing.toml")));
        theme.setThemeSelection(QStringLiteral("t3-dark"));
        Backend backend(QStringLiteral("software"), Backend::Mode::Live);
        const QString clipboardPath = configureLiveBackend(backend, dir.path());
        writeClipboardHistory(clipboardPath, items);
        backend.setFilePreviewDebounceMsForTest(0);

        g_qmlWarnings = 0;
        g_prevHandler = qInstallMessageHandler(warningCounter);
        auto restoreHandler = qScopeGuard([&]() { qInstallMessageHandler(g_prevHandler); });

        QQmlApplicationEngine engine;
        installIconImageProvider(engine);
        engine.addImageProvider(QStringLiteral("filepreview"), backend.createFilePreviewImageProvider());
        engine.rootContext()->setContextProperty(QStringLiteral("theme"), &theme);
        engine.rootContext()->setContextProperty(QStringLiteral("backend"), &backend);
        engine.load(QUrl(QStringLiteral("qrc:/Main.qml")));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
        QVERIFY(win != nullptr);
        win->show();
        QVERIFY(QTest::qWaitForWindowExposed(win));
        backend.setPanelVisible(true);
        win->setProperty("forcePreviewPane", true);

        auto *resultList = win->findChild<QQuickItem *>(QStringLiteral("resultList"));
        auto *toggle = win->findChild<QQuickItem *>(QStringLiteral("previewToggleButton"));
        auto *toggleBar = win->findChild<QQuickItem *>(QStringLiteral("previewToggleBar"));
        QVERIFY(resultList && toggle && toggleBar);

        // Disabled clipboard mode stays compact and shows its off row, like other disabled sources.
        backend.setQuery(QStringLiteral("cb "));
        QVERIFY(backend.clipboardMode());
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("modeChip")) == nullptr);
        QCOMPARE(backend.selectedEntryTitle(), QStringLiteral("Clipboard history is off"));
        QCOMPARE(win->width(), 750);
        QVERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        QTRY_VERIFY(!toggleBar->isVisible());

        backend.setClipboardEnabled(true);
        QTRY_VERIFY_WITH_TIMEOUT(!backend.clipboardLoading(), 2000);
        QTRY_COMPARE(backend.resultCount(), 2);
        QTRY_COMPARE(win->width(), 1000);
        QTRY_VERIFY(toggleBar->isVisible());
        for (QQuickItem *kindLabel : win->findChildren<QQuickItem *>(QStringLiteral("resultKindLabel"))) {
            if (kindLabel->isVisible())
                QVERIFY(kindLabel->property("text").toString() != QStringLiteral("Clipboard"));
        }
        QQuickItem *previewPane = nullptr;
        QTRY_VERIFY((previewPane = win->findChild<QQuickItem *>(QStringLiteral("previewPane"))) != nullptr);
        QTRY_VERIFY(previewPane->isVisible());
        QVERIFY(toggle->isVisible());
        QTRY_COMPARE(resultList->width(), 660.0);
        auto *previewTitle = win->findChild<QQuickItem *>(QStringLiteral("previewTitle"));
        auto *previewText = win->findChild<QQuickItem *>(QStringLiteral("previewText"));
        auto *previewImage = win->findChild<QQuickItem *>(QStringLiteral("previewImage"));
        QVERIFY(previewTitle && previewText && previewImage);
        QTRY_COMPARE(previewTitle->property("text").toString(), QStringLiteral("shot.png"));
        QTRY_VERIFY_WITH_TIMEOUT(previewImage->isVisible(), 2000);
        QCOMPARE(previewImage->property("source").toUrl().scheme(), QStringLiteral("image"));
        QVERIFY(!previewText->isVisible());

        QVERIFY(selectTitle(backend, textValue) >= 0);
        QTRY_COMPARE(previewTitle->property("text").toString(), textValue);
        QTRY_COMPARE_WITH_TIMEOUT(previewText->property("text").toString(), textValue, 2000);
        QTRY_VERIFY(previewText->isVisible());
        QVERIFY(!previewImage->isVisible());

        auto *resizeHandle = win->findChild<QQuickItem *>(QStringLiteral("previewResizeHandle"));
        QVERIFY(resizeHandle != nullptr);
        QTRY_VERIFY(resizeHandle->isVisible());
        QCOMPARE(win->property("previewPaneWidth").toReal(), 340.0);
        const QPointF handleCenter =
            resizeHandle->mapToScene(QPointF(resizeHandle->width() / 2.0,
                                             resizeHandle->height() / 2.0));
        const QPoint dragEnd = (handleCenter - QPointF(60.0, 0.0)).toPoint();
        QTest::mousePress(win, Qt::LeftButton, Qt::NoModifier, handleCenter.toPoint());
        QTest::mouseMove(win, dragEnd, 20);
        QTest::mouseRelease(win, Qt::LeftButton, Qt::NoModifier, dragEnd);
        QTRY_VERIFY(win->property("previewPaneWidth").toReal() >= 395.0);
        QTRY_COMPARE(resultList->width(), 1000.0 - win->property("previewPaneWidth").toReal());

        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(!backend.filePreviewEnabled());
        QTRY_COMPARE(win->width(), 750);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        QTest::keyClick(win, Qt::Key_P, Qt::ControlModifier | Qt::ShiftModifier);
        QTRY_VERIFY(backend.filePreviewEnabled());
        QTRY_COMPARE(win->width(), 1000);
        QTRY_VERIFY((previewPane = win->findChild<QQuickItem *>(QStringLiteral("previewPane"))) != nullptr);
        QTRY_VERIFY(previewPane->isVisible());

        backend.setQuery(QString());
        QTRY_COMPARE(win->width(), 750);
        QTRY_VERIFY(win->findChild<QQuickItem *>(QStringLiteral("previewPane")) == nullptr);
        QCOMPARE(g_qmlWarnings, 0);
    }
};

QTEST_MAIN(PreviewTests)
#include "preview_tests.moc"

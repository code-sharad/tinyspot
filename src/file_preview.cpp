#include "file_preview.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QImageReader>
#include <QMutex>
#include <QMutexLocker>
#include <QProcess>
#include <QRunnable>
#include <QSet>
#include <QStandardPaths>
#include <QStringDecoder>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
#include <mutex>
#include <optional>

namespace {

constexpr int kMaxLatencySamples = 2048;

qint64 monotonicNs() {
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
}

enum class PreviewKind {
    None,
    Folder,
    Image,
    Pdf,
    Video,
    Text,
    Unsupported,
    Unavailable,
};

bool isVisualKind(PreviewKind kind) {
    return kind == PreviewKind::Image ||
           kind == PreviewKind::Pdf ||
           kind == PreviewKind::Video;
}

struct PreviewData {
    QString cacheKey;
    QString path;
    QString name;
    PreviewKind kind = PreviewKind::None;
    QString typeLabel;
    qint64 sizeBytes = -1;
    qint64 modifiedMs = 0;
    QImage image;
    int imageWidth = 0;
    int imageHeight = 0;
    QString text;
    bool textTruncated = false;
    bool loaded = false;
    bool cacheHit = false;
    QString message;
    QString context = QStringLiteral("file");
    QString sourceLine;
    QString metricLabel;
    QString metaLabel;
};

struct PreviewSelection {
    FilePreviewService::PreviewSource source = FilePreviewService::PreviewSource::File;
    QString itemId;
    QString key;
    QString path;
    QString name;
    QString text;
    int charCount = 0;
    int historyIndex = -1;
    bool isDir = false;
};

struct Classification {
    PreviewKind kind = PreviewKind::Unsupported;
    QString typeLabel;
};

QString extensionOf(const QString &name) {
    const int slash = name.lastIndexOf(QLatin1Char('/'));
    const int dot = name.lastIndexOf(QLatin1Char('.'));
    if (dot <= 0 || dot < slash || dot + 1 >= name.size())
        return {};
    return name.mid(dot + 1).toLower();
}

const QHash<QString, QString> &imageTypeLabels() {
    static const QHash<QString, QString> map = {
        {QStringLiteral("png"), QStringLiteral("PNG image")},
        {QStringLiteral("jpg"), QStringLiteral("JPEG image")},
        {QStringLiteral("jpeg"), QStringLiteral("JPEG image")},
        {QStringLiteral("webp"), QStringLiteral("WebP image")},
        {QStringLiteral("gif"), QStringLiteral("GIF image")},
    };
    return map;
}

const QHash<QString, QString> &textTypeLabels() {
    static const QHash<QString, QString> map = {
        {QStringLiteral("txt"), QStringLiteral("Text file")},
        {QStringLiteral("text"), QStringLiteral("Text file")},
        {QStringLiteral("log"), QStringLiteral("Log file")},
        {QStringLiteral("md"), QStringLiteral("Markdown")},
        {QStringLiteral("markdown"), QStringLiteral("Markdown")},
        {QStringLiteral("mdown"), QStringLiteral("Markdown")},
        {QStringLiteral("mkd"), QStringLiteral("Markdown")},
        {QStringLiteral("c"), QStringLiteral("C source")},
        {QStringLiteral("h"), QStringLiteral("C header")},
        {QStringLiteral("cc"), QStringLiteral("C++ source")},
        {QStringLiteral("cpp"), QStringLiteral("C++ source")},
        {QStringLiteral("cxx"), QStringLiteral("C++ source")},
        {QStringLiteral("hpp"), QStringLiteral("C++ header")},
        {QStringLiteral("hh"), QStringLiteral("C++ header")},
        {QStringLiteral("hxx"), QStringLiteral("C++ header")},
        {QStringLiteral("m"), QStringLiteral("Source code")},
        {QStringLiteral("mm"), QStringLiteral("Source code")},
        {QStringLiteral("py"), QStringLiteral("Python source")},
        {QStringLiteral("pyi"), QStringLiteral("Python source")},
        {QStringLiteral("js"), QStringLiteral("JavaScript")},
        {QStringLiteral("mjs"), QStringLiteral("JavaScript")},
        {QStringLiteral("cjs"), QStringLiteral("JavaScript")},
        {QStringLiteral("jsx"), QStringLiteral("JavaScript")},
        {QStringLiteral("ts"), QStringLiteral("TypeScript")},
        {QStringLiteral("tsx"), QStringLiteral("TypeScript")},
        {QStringLiteral("json"), QStringLiteral("JSON")},
        {QStringLiteral("jsonc"), QStringLiteral("JSON")},
        {QStringLiteral("yaml"), QStringLiteral("YAML")},
        {QStringLiteral("yml"), QStringLiteral("YAML")},
        {QStringLiteral("toml"), QStringLiteral("TOML")},
        {QStringLiteral("xml"), QStringLiteral("XML")},
        {QStringLiteral("html"), QStringLiteral("HTML")},
        {QStringLiteral("htm"), QStringLiteral("HTML")},
        {QStringLiteral("css"), QStringLiteral("CSS")},
        {QStringLiteral("scss"), QStringLiteral("Stylesheet")},
        {QStringLiteral("sass"), QStringLiteral("Stylesheet")},
        {QStringLiteral("less"), QStringLiteral("Stylesheet")},
        {QStringLiteral("sh"), QStringLiteral("Shell script")},
        {QStringLiteral("bash"), QStringLiteral("Shell script")},
        {QStringLiteral("zsh"), QStringLiteral("Shell script")},
        {QStringLiteral("fish"), QStringLiteral("Shell script")},
        {QStringLiteral("ps1"), QStringLiteral("PowerShell script")},
        {QStringLiteral("bat"), QStringLiteral("Batch file")},
        {QStringLiteral("cmd"), QStringLiteral("Batch file")},
        {QStringLiteral("sql"), QStringLiteral("SQL")},
        {QStringLiteral("go"), QStringLiteral("Go source")},
        {QStringLiteral("rs"), QStringLiteral("Rust source")},
        {QStringLiteral("java"), QStringLiteral("Java source")},
        {QStringLiteral("kt"), QStringLiteral("Kotlin source")},
        {QStringLiteral("kts"), QStringLiteral("Kotlin source")},
        {QStringLiteral("scala"), QStringLiteral("Scala source")},
        {QStringLiteral("rb"), QStringLiteral("Ruby source")},
        {QStringLiteral("php"), QStringLiteral("PHP source")},
        {QStringLiteral("lua"), QStringLiteral("Lua source")},
        {QStringLiteral("pl"), QStringLiteral("Perl source")},
        {QStringLiteral("pm"), QStringLiteral("Perl source")},
        {QStringLiteral("r"), QStringLiteral("R source")},
        {QStringLiteral("swift"), QStringLiteral("Swift source")},
        {QStringLiteral("cs"), QStringLiteral("C# source")},
        {QStringLiteral("dart"), QStringLiteral("Dart source")},
        {QStringLiteral("ex"), QStringLiteral("Elixir source")},
        {QStringLiteral("exs"), QStringLiteral("Elixir source")},
        {QStringLiteral("erl"), QStringLiteral("Erlang source")},
        {QStringLiteral("clj"), QStringLiteral("Clojure source")},
        {QStringLiteral("cljs"), QStringLiteral("Clojure source")},
        {QStringLiteral("hs"), QStringLiteral("Haskell source")},
        {QStringLiteral("ml"), QStringLiteral("OCaml source")},
        {QStringLiteral("mli"), QStringLiteral("OCaml source")},
        {QStringLiteral("fs"), QStringLiteral("F# source")},
        {QStringLiteral("fsx"), QStringLiteral("F# source")},
        {QStringLiteral("vue"), QStringLiteral("Vue source")},
        {QStringLiteral("svelte"), QStringLiteral("Svelte source")},
        {QStringLiteral("astro"), QStringLiteral("Astro source")},
        {QStringLiteral("tex"), QStringLiteral("LaTeX")},
        {QStringLiteral("bib"), QStringLiteral("BibTeX")},
        {QStringLiteral("csv"), QStringLiteral("CSV")},
        {QStringLiteral("tsv"), QStringLiteral("TSV")},
        {QStringLiteral("ini"), QStringLiteral("Config file")},
        {QStringLiteral("cfg"), QStringLiteral("Config file")},
        {QStringLiteral("conf"), QStringLiteral("Config file")},
        {QStringLiteral("properties"), QStringLiteral("Config file")},
    };
    return map;
}

bool isKnownTextBasename(const QString &name) {
    static const QSet<QString> names = {
        QStringLiteral("readme"),
        QStringLiteral("license"),
        QStringLiteral("licence"),
        QStringLiteral("copying"),
        QStringLiteral("notice"),
        QStringLiteral("authors"),
        QStringLiteral("contributors"),
        QStringLiteral("changelog"),
        QStringLiteral("changes"),
        QStringLiteral("makefile"),
        QStringLiteral("gnumakefile"),
        QStringLiteral("dockerfile"),
        QStringLiteral("containerfile"),
        QStringLiteral("justfile"),
        QStringLiteral("procfile"),
        QStringLiteral("vagrantfile"),
        QStringLiteral("rakefile"),
        QStringLiteral("gemfile"),
        QStringLiteral("brewfile"),
        QStringLiteral("pkgbuild"),
        QStringLiteral("configure"),
        QStringLiteral("todo"),
    };
    return names.contains(name.toLower());
}

const QHash<QString, QString> &videoTypeLabels() {
    static const QHash<QString, QString> map = {
        {QStringLiteral("mp4"), QStringLiteral("Video")},
        {QStringLiteral("mkv"), QStringLiteral("Video")},
        {QStringLiteral("mov"), QStringLiteral("Video")},
        {QStringLiteral("webm"), QStringLiteral("Video")},
        {QStringLiteral("avi"), QStringLiteral("Video")},
        {QStringLiteral("m4v"), QStringLiteral("Video")},
    };
    return map;
}

const QHash<QString, QString> &otherTypeLabels() {
    static const QHash<QString, QString> map = {
        {QStringLiteral("mp3"), QStringLiteral("Audio")},
        {QStringLiteral("flac"), QStringLiteral("Audio")},
        {QStringLiteral("wav"), QStringLiteral("Audio")},
        {QStringLiteral("ogg"), QStringLiteral("Audio")},
        {QStringLiteral("m4a"), QStringLiteral("Audio")},
        {QStringLiteral("opus"), QStringLiteral("Audio")},
        {QStringLiteral("aac"), QStringLiteral("Audio")},
        {QStringLiteral("zip"), QStringLiteral("Archive")},
        {QStringLiteral("tar"), QStringLiteral("Archive")},
        {QStringLiteral("gz"), QStringLiteral("Archive")},
        {QStringLiteral("tgz"), QStringLiteral("Archive")},
        {QStringLiteral("bz2"), QStringLiteral("Archive")},
        {QStringLiteral("xz"), QStringLiteral("Archive")},
        {QStringLiteral("7z"), QStringLiteral("Archive")},
        {QStringLiteral("rar"), QStringLiteral("Archive")},
        {QStringLiteral("doc"), QStringLiteral("Word document")},
        {QStringLiteral("docx"), QStringLiteral("Word document")},
        {QStringLiteral("xls"), QStringLiteral("Spreadsheet")},
        {QStringLiteral("xlsx"), QStringLiteral("Spreadsheet")},
        {QStringLiteral("ods"), QStringLiteral("Spreadsheet")},
        {QStringLiteral("ppt"), QStringLiteral("Presentation")},
        {QStringLiteral("pptx"), QStringLiteral("Presentation")},
        {QStringLiteral("odp"), QStringLiteral("Presentation")},
        {QStringLiteral("epub"), QStringLiteral("E-book")},
        {QStringLiteral("iso"), QStringLiteral("Disk image")},
        {QStringLiteral("deb"), QStringLiteral("Package")},
        {QStringLiteral("rpm"), QStringLiteral("Package")},
        {QStringLiteral("appimage"), QStringLiteral("Application image")},
        {QStringLiteral("svg"), QStringLiteral("SVG image")},
    };
    return map;
}

Classification classify(const QString &name, bool isDir) {
    if (isDir)
        return {PreviewKind::Folder, QStringLiteral("Folder")};
    const QString ext = extensionOf(name);
    const auto imageIt = imageTypeLabels().constFind(ext);
    if (imageIt != imageTypeLabels().constEnd())
        return {PreviewKind::Image, imageIt.value()};
    if (ext == QLatin1String("pdf"))
        return {PreviewKind::Pdf, QStringLiteral("PDF document")};
    const auto videoIt = videoTypeLabels().constFind(ext);
    if (videoIt != videoTypeLabels().constEnd())
        return {PreviewKind::Video, videoIt.value()};
    const auto textIt = textTypeLabels().constFind(ext);
    if (textIt != textTypeLabels().constEnd())
        return {PreviewKind::Text, textIt.value()};
    if (ext.isEmpty() && isKnownTextBasename(name))
        return {PreviewKind::Text, QStringLiteral("Text file")};
    const auto otherIt = otherTypeLabels().constFind(ext);
    if (otherIt != otherTypeLabels().constEnd())
        return {PreviewKind::Unsupported, otherIt.value()};
    if (ext.isEmpty())
        return {PreviewKind::Unsupported, QStringLiteral("File")};
    return {PreviewKind::Unsupported, QStringLiteral("%1 file").arg(ext.toUpper())};
}

QString kindString(PreviewKind kind) {
    switch (kind) {
    case PreviewKind::None:
        return QStringLiteral("none");
    case PreviewKind::Folder:
        return QStringLiteral("folder");
    case PreviewKind::Image:
        return QStringLiteral("image");
    case PreviewKind::Pdf:
        return QStringLiteral("pdf");
    case PreviewKind::Video:
        return QStringLiteral("video");
    case PreviewKind::Text:
        return QStringLiteral("text");
    case PreviewKind::Unsupported:
        return QStringLiteral("unsupported");
    case PreviewKind::Unavailable:
        return QStringLiteral("unavailable");
    }
    return QStringLiteral("none");
}

QString shortenHomePath(const QString &path) {
    if (path.isEmpty())
        return {};
    const QString home = QDir::homePath();
    if (!home.isEmpty() && path == home)
        return QStringLiteral("~");
    if (!home.isEmpty() && path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~") + path.mid(home.size());
    return path;
}

QString parentDirOf(const QString &path) {
    const int slash = path.lastIndexOf(QLatin1Char('/'));
    if (slash <= 0)
        return {};
    return shortenHomePath(path.left(slash));
}

QString formatSize(qint64 bytes) {
    if (bytes < 0)
        return {};
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KiB").arg(QString::number(bytes / 1024.0, 'f', 1));
    if (bytes < 1024LL * 1024LL * 1024LL)
        return QStringLiteral("%1 MiB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
    return QStringLiteral("%1 GiB").arg(QString::number(bytes / (1024.0 * 1024.0 * 1024.0), 'f', 1));
}

QString formatModified(qint64 msecs) {
    if (msecs <= 0)
        return {};
    return QDateTime::fromMSecsSinceEpoch(msecs).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString formatCharCount(int count) {
    if (count <= 0)
        return {};
    return QStringLiteral("%1 chars").arg(count);
}

QString formatPageCount(int pages) {
    if (pages <= 0)
        return {};
    return pages == 1
        ? QStringLiteral("1 page")
        : QStringLiteral("%1 pages").arg(pages);
}

QString formatDuration(qint64 totalSeconds) {
    if (totalSeconds <= 0)
        return {};
    const qint64 hours = totalSeconds / 3600;
    const qint64 minutes = (totalSeconds % 3600) / 60;
    const qint64 seconds = totalSeconds % 60;
    if (hours > 0) {
        return QStringLiteral("%1:%2:%3")
            .arg(hours)
            .arg(minutes, 2, 10, QLatin1Char('0'))
            .arg(seconds, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2")
        .arg(minutes, 2, 10, QLatin1Char('0'))
        .arg(seconds, 2, 10, QLatin1Char('0'));
}

bool isCancelled(const std::shared_ptr<std::atomic<quint64>> &generation,
                 const std::shared_ptr<std::atomic<bool>> &stopping,
                 quint64 expectedGen) {
    if (!stopping || stopping->load(std::memory_order_relaxed))
        return true;
    if (!generation || generation->load(std::memory_order_relaxed) != expectedGen)
        return true;
    return false;
}

void ensureDecoderAllocationLimit() {
    static std::once_flag allocationLimitOnce;
    std::call_once(allocationLimitOnce, []() {
        QImageReader::setAllocationLimit(
            static_cast<int>(FilePreviewService::kMaxDecoderTempBytes / (1024 * 1024)));
    });
}

enum class DecodeStatus {
    Ok,
    Cancelled,
    TooLarge,
    Unreadable,
    DecodeFailed,
};

struct DecodeResult {
    DecodeStatus status = DecodeStatus::Unreadable;
    QImage image;
    QSize originalSize;
};

DecodeResult decodeImageFromReader(QImageReader &reader,
                                   const std::shared_ptr<std::atomic<quint64>> &generation,
                                   const std::shared_ptr<std::atomic<bool>> &stopping,
                                   quint64 expectedGen) {
    DecodeResult out;
    ensureDecoderAllocationLimit();
    reader.setAutoTransform(true);
    reader.setDecideFormatFromContent(true);
    const QSize original = reader.size();
    if (!original.isValid() || original.width() <= 0 || original.height() <= 0) {
        out.status = DecodeStatus::Unreadable;
        return out;
    }
    const qint64 pixels = static_cast<qint64>(original.width()) * original.height();
    if (original.width() > FilePreviewService::kMaxImageDimension ||
        original.height() > FilePreviewService::kMaxImageDimension ||
        pixels > FilePreviewService::kMaxImagePixels ||
        pixels * 4 > FilePreviewService::kMaxDecoderTempBytes) {
        out.status = DecodeStatus::TooLarge;
        return out;
    }
    out.originalSize = original;
    QSize target = original;
    if (target.width() > FilePreviewService::kThumbnailMaxDimension ||
        target.height() > FilePreviewService::kThumbnailMaxDimension) {
        target = target.scaled(FilePreviewService::kThumbnailMaxDimension,
                               FilePreviewService::kThumbnailMaxDimension,
                               Qt::KeepAspectRatio);
    }
    if (target != original)
        reader.setScaledSize(target);

    if (isCancelled(generation, stopping, expectedGen)) {
        out.status = DecodeStatus::Cancelled;
        return out;
    }
    QImage image = reader.read();
    if (isCancelled(generation, stopping, expectedGen)) {
        out.status = DecodeStatus::Cancelled;
        return out;
    }
    if (image.isNull()) {
        out.status = DecodeStatus::DecodeFailed;
        return out;
    }
    if (image.width() > FilePreviewService::kThumbnailMaxDimension ||
        image.height() > FilePreviewService::kThumbnailMaxDimension) {
        image = image.scaled(FilePreviewService::kThumbnailMaxDimension,
                             FilePreviewService::kThumbnailMaxDimension,
                             Qt::KeepAspectRatio,
                             Qt::SmoothTransformation);
    }
    out.image = std::move(image);
    out.status = DecodeStatus::Ok;
    return out;
}

DecodeResult decodeImageBytes(const QByteArray &bytes,
                              const std::shared_ptr<std::atomic<quint64>> &generation,
                              const std::shared_ptr<std::atomic<bool>> &stopping,
                              quint64 expectedGen) {
    QBuffer buffer;
    buffer.setData(bytes);
    if (!buffer.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&buffer);
    return decodeImageFromReader(reader, generation, stopping, expectedGen);
}

QString resolveThumbnailCacheRoot(const QString &overrideDir) {
    if (!overrideDir.isEmpty())
        return overrideDir;
    const QString xdgCache = qEnvironmentVariable("XDG_CACHE_HOME");
    if (!xdgCache.isEmpty())
        return QDir(xdgCache).filePath(QStringLiteral("thumbnails"));
    const QString home = QDir::homePath();
    if (home.isEmpty())
        return {};
    return QDir(home).filePath(QStringLiteral(".cache/thumbnails"));
}

struct CachedThumbnail {
    bool hit = false;
    bool cancelled = false;
    QImage image;
    QString metaLabel;
    int mediaWidth = 0;
    int mediaHeight = 0;
};

QHash<QString, QString> readPngTextChunks(const QString &path) {
    QHash<QString, QString> out;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return out;
    static constexpr uchar kPngSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
    const QByteArray sig = file.read(8);
    if (sig.size() != 8 || std::memcmp(sig.constData(), kPngSig, 8) != 0)
        return out;

    const qint64 fileSize = file.size();
    int totalMetaBytes = 0;
    for (int chunks = 0; chunks < 256; ++chunks) {
        const QByteArray header = file.read(8);
        if (header.size() != 8)
            break;
        const auto *h = reinterpret_cast<const uchar *>(header.constData());
        const quint32 len = (static_cast<quint32>(h[0]) << 24) |
                            (static_cast<quint32>(h[1]) << 16) |
                            (static_cast<quint32>(h[2]) << 8) |
                            static_cast<quint32>(h[3]);
        const QByteArray type = header.mid(4, 4);
        if (type == "IEND")
            break;

        const qint64 nextPos = file.pos() + static_cast<qint64>(len) + 4;
        if (nextPos < file.pos() || nextPos > fileSize)
            break;

        if (type == "tEXt" && len > 0 && len <= 16 * 1024 &&
            totalMetaBytes + static_cast<int>(len) <= 64 * 1024) {
            const QByteArray payload = file.read(len);
            if (payload.size() != static_cast<int>(len))
                break;
            totalMetaBytes += static_cast<int>(len);
            const int nul = payload.indexOf('\0');
            if (nul > 0) {
                const QString key = QString::fromLatin1(payload.constData(), nul);
                const QString val = QString::fromUtf8(payload.constData() + nul + 1,
                                                      payload.size() - nul - 1);
                if (key.startsWith(QLatin1String("Thumb::")))
                    out.insert(key, val);
            }
            if (!file.seek(nextPos))
                break;
        } else {
            if (!file.seek(nextPos))
                break;
        }
    }
    return out;
}

CachedThumbnail tryLoadFreedesktopThumbnail(const QFileInfo &sourceInfo,
                                            PreviewKind kind,
                                            const QString &overrideCacheDir,
                                            const std::shared_ptr<std::atomic<quint64>> &generation,
                                            const std::shared_ptr<std::atomic<bool>> &stopping,
                                            quint64 expectedGen) {
    CachedThumbnail out;
    const QString cacheRoot = resolveThumbnailCacheRoot(overrideCacheDir);
    if (cacheRoot.isEmpty())
        return out;

    const QString absPath = sourceInfo.absoluteFilePath();
    const QByteArray uriBytes = QUrl::fromLocalFile(absPath).toEncoded(QUrl::FullyEncoded);
    if (uriBytes.isEmpty())
        return out;
    const QString uriString = QString::fromUtf8(uriBytes);
    const QString md5Name =
        QString::fromLatin1(QCryptographicHash::hash(uriBytes, QCryptographicHash::Md5).toHex()) +
        QStringLiteral(".png");

    const qint64 sourceMtimeSecs = sourceInfo.lastModified().toSecsSinceEpoch();
    const qint64 sourceSize = sourceInfo.size();

    static const QStringList kSizes = {
        QStringLiteral("x-large"),
        QStringLiteral("large"),
        QStringLiteral("xx-large"),
        QStringLiteral("normal"),
    };

    for (const QString &sizeDir : kSizes) {
        if (isCancelled(generation, stopping, expectedGen)) {
            out.cancelled = true;
            return out;
        }
        const QString candidatePath = cacheRoot + QLatin1Char('/') + sizeDir + QLatin1Char('/') + md5Name;
        const QFileInfo cfi(candidatePath);
        if (!cfi.exists() || cfi.isSymLink() || !cfi.isFile())
            continue;
        if (cfi.size() <= 0 || cfi.size() > FilePreviewService::kMaxThumbnailCacheFileBytes)
            continue;

        // Validate Thumb::* metadata directly from PNG tEXt chunks before decoding any pixels.
        const QHash<QString, QString> meta = readPngTextChunks(candidatePath);
        bool mtimeOk = false;
        const qint64 thumbMtime = meta.value(QStringLiteral("Thumb::MTime")).toLongLong(&mtimeOk);
        if (!mtimeOk || thumbMtime != sourceMtimeSecs)
            continue;

        const QString sizeStr = meta.value(QStringLiteral("Thumb::Size"));
        if (!sizeStr.isEmpty()) {
            bool sizeOk = false;
            const qint64 thumbSize = sizeStr.toLongLong(&sizeOk);
            if (!sizeOk || thumbSize != sourceSize)
                continue;
        }

        const QString thumbUri = meta.value(QStringLiteral("Thumb::URI"));
        if (!thumbUri.isEmpty() && thumbUri != uriString)
            continue;

        QImageReader reader(candidatePath);
        const DecodeResult decoded = decodeImageFromReader(reader, generation, stopping, expectedGen);
        if (decoded.status == DecodeStatus::Cancelled) {
            out.cancelled = true;
            return out;
        }
        if (decoded.status != DecodeStatus::Ok || decoded.image.isNull())
            continue;

        if (kind == PreviewKind::Pdf) {
            bool ok = false;
            const int pages = meta.value(QStringLiteral("Thumb::Document::Pages")).toInt(&ok);
            if (ok && pages > 0)
                out.metaLabel = formatPageCount(pages);
        } else if (kind == PreviewKind::Video) {
            bool lenOk = false;
            const double lenSec = meta.value(QStringLiteral("Thumb::Movie::Length")).toDouble(&lenOk);
            if (lenOk && std::isfinite(lenSec) && lenSec > 0.0)
                out.metaLabel = formatDuration(static_cast<qint64>(std::llround(lenSec)));
            bool wOk = false;
            bool hOk = false;
            const int w = meta.value(QStringLiteral("Thumb::Image::Width")).toInt(&wOk);
            const int h = meta.value(QStringLiteral("Thumb::Image::Height")).toInt(&hOk);
            if (wOk && hOk && w > 0 && h > 0) {
                out.mediaWidth = w;
                out.mediaHeight = h;
            }
        }

        out.hit = true;
        out.image = decoded.image;
        return out;
    }
    return out;
}

QString cachedExecutablePath(const QString &name) {
    static QMutex mutex;
    static QHash<QString, QString> paths;
    QMutexLocker locker(&mutex);
    const auto it = paths.constFind(name);
    if (it != paths.constEnd())
        return it.value();
    const QString resolved = QStandardPaths::findExecutable(name);
    paths.insert(name, resolved);
    return resolved;
}

struct ProcessResult {
    bool ok = false;
    bool cancelled = false;
    bool timedOut = false;
    bool overflow = false;
    int exitCode = -1;
    QByteArray stdoutData;
    QByteArray stderrData;
};

bool drainProcessOutput(QProcess &proc,
                        ProcessResult &out,
                        int maxStdoutBytes,
                        int maxStderrBytes) {
    const QByteArray chunk = proc.readAllStandardOutput();
    if (!chunk.isEmpty()) {
        if (out.stdoutData.size() + chunk.size() > maxStdoutBytes)
            return false;
        out.stdoutData.append(chunk);
    }
    const QByteArray errChunk = proc.readAllStandardError();
    if (!errChunk.isEmpty() && out.stderrData.size() < maxStderrBytes) {
        const int room = maxStderrBytes - out.stderrData.size();
        out.stderrData.append(errChunk.constData(),
                              std::min<int>(room, static_cast<int>(errChunk.size())));
    }
    return true;
}

void killAndReap(QProcess &proc) {
    if (proc.state() != QProcess::NotRunning) {
        proc.kill();
        proc.waitForFinished(250);
    }
}

void runBoundedProcessPair(const QString &primaryExe,
                           const QStringList &primaryArgs,
                           int primaryTimeoutMs,
                           int primaryMaxStdout,
                           int primaryMaxStderr,
                           ProcessResult &primaryOut,
                           const QString &metaExe,
                           const QStringList &metaArgs,
                           int metaTimeoutMs,
                           int metaMaxStdout,
                           int metaMaxStderr,
                           ProcessResult &metaOut,
                           const std::shared_ptr<std::atomic<quint64>> &generation,
                           const std::shared_ptr<std::atomic<bool>> &stopping,
                           quint64 expectedGen,
                           const std::shared_ptr<std::atomic<int>> &subprocessCounter) {
    if (isCancelled(generation, stopping, expectedGen)) {
        primaryOut.cancelled = true;
        metaOut.cancelled = true;
        return;
    }

    QProcess primaryProc;
    QProcess metaProc;
    bool primaryActive = false;
    bool metaActive = false;

    if (!primaryExe.isEmpty()) {
        if (subprocessCounter)
            subprocessCounter->fetch_add(1, std::memory_order_relaxed);
        primaryProc.setStandardInputFile(QProcess::nullDevice());
        primaryProc.start(primaryExe, primaryArgs);
        primaryActive = primaryProc.waitForStarted(std::min(primaryTimeoutMs, 500));
    }
    if (!metaExe.isEmpty()) {
        if (subprocessCounter)
            subprocessCounter->fetch_add(1, std::memory_order_relaxed);
        metaProc.setStandardInputFile(QProcess::nullDevice());
        metaProc.start(metaExe, metaArgs);
        metaActive = metaProc.waitForStarted(std::min(metaTimeoutMs, 500));
    }

    QElapsedTimer timer;
    timer.start();

    while (primaryActive || metaActive) {
        if (isCancelled(generation, stopping, expectedGen)) {
            if (primaryActive) {
                killAndReap(primaryProc);
                primaryOut.cancelled = true;
            }
            if (metaActive) {
                killAndReap(metaProc);
                metaOut.cancelled = true;
            }
            return;
        }

        const qint64 elapsed = timer.elapsed();
        if (primaryActive) {
            if (elapsed >= primaryTimeoutMs) {
                killAndReap(primaryProc);
                primaryOut.timedOut = true;
                primaryActive = false;
            } else {
                // Worker threads have no Qt event loop: drive poll()/waitpid() explicitly.
                primaryProc.waitForReadyRead(metaActive ? 5 : 10);
                if (!drainProcessOutput(primaryProc, primaryOut, primaryMaxStdout, primaryMaxStderr)) {
                    killAndReap(primaryProc);
                    primaryOut.overflow = true;
                    primaryActive = false;
                } else if (primaryProc.state() == QProcess::NotRunning || primaryProc.waitForFinished(0)) {
                    if (!drainProcessOutput(primaryProc, primaryOut, primaryMaxStdout, primaryMaxStderr))
                        primaryOut.overflow = true;
                    primaryOut.exitCode = primaryProc.exitCode();
                    primaryOut.ok = !primaryOut.overflow &&
                                    primaryProc.exitStatus() == QProcess::NormalExit &&
                                    primaryOut.exitCode == 0;
                    primaryActive = false;
                }
            }
        }
        if (metaActive) {
            if (elapsed >= metaTimeoutMs) {
                killAndReap(metaProc);
                metaOut.timedOut = true;
                metaActive = false;
            } else {
                metaProc.waitForReadyRead(primaryActive ? 5 : 10);
                if (!drainProcessOutput(metaProc, metaOut, metaMaxStdout, metaMaxStderr)) {
                    killAndReap(metaProc);
                    metaOut.overflow = true;
                    metaActive = false;
                } else if (metaProc.state() == QProcess::NotRunning || metaProc.waitForFinished(0)) {
                    if (!drainProcessOutput(metaProc, metaOut, metaMaxStdout, metaMaxStderr))
                        metaOut.overflow = true;
                    metaOut.exitCode = metaProc.exitCode();
                    metaOut.ok = !metaOut.overflow &&
                                 metaProc.exitStatus() == QProcess::NormalExit &&
                                 metaOut.exitCode == 0;
                    metaActive = false;
                }
            }
        }
    }
}

ProcessResult runBoundedProcess(const QString &executable,
                                const QStringList &args,
                                int timeoutMs,
                                int maxStdoutBytes,
                                int maxStderrBytes,
                                const std::shared_ptr<std::atomic<quint64>> &generation,
                                const std::shared_ptr<std::atomic<bool>> &stopping,
                                quint64 expectedGen,
                                const std::shared_ptr<std::atomic<int>> &subprocessCounter) {
    ProcessResult out;
    ProcessResult unused;
    runBoundedProcessPair(executable, args, timeoutMs, maxStdoutBytes, maxStderrBytes, out,
                          {}, {}, 0, 0, 0, unused,
                          generation, stopping, expectedGen, subprocessCounter);
    return out;
}

int parsePdfPageCount(const QByteArray &pdfinfoStdout) {
    const QList<QByteArray> lines = pdfinfoStdout.split('\n');
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith("Pages:")) {
            bool ok = false;
            const int pages = line.mid(6).trimmed().toInt(&ok);
            if (ok && pages > 0)
                return pages;
        }
    }
    return 0;
}

struct VideoMetadata {
    int width = 0;
    int height = 0;
    qint64 durationSeconds = 0;
};

VideoMetadata parseFfprobeMetadata(const QByteArray &stdoutData) {
    VideoMetadata meta;
    const QList<QByteArray> lines = stdoutData.split('\n');
    for (const QByteArray &raw : lines) {
        const QByteArray line = raw.trimmed();
        if (line.startsWith("width=")) {
            bool ok = false;
            const int w = line.mid(6).trimmed().toInt(&ok);
            if (ok && w > 0)
                meta.width = w;
        } else if (line.startsWith("height=")) {
            bool ok = false;
            const int h = line.mid(7).trimmed().toInt(&ok);
            if (ok && h > 0)
                meta.height = h;
        } else if (line.startsWith("duration=")) {
            bool ok = false;
            const double d = line.mid(9).trimmed().toDouble(&ok);
            if (ok && std::isfinite(d) && d > 0.0)
                meta.durationSeconds = static_cast<qint64>(std::llround(d));
        }
    }
    return meta;
}

bool sameSelection(const PreviewSelection &a, const PreviewSelection &b) {
    return a.source == b.source &&
           a.itemId == b.itemId &&
           a.key == b.key &&
           a.path == b.path &&
           a.name == b.name &&
           a.text == b.text &&
           a.charCount == b.charCount &&
           a.historyIndex == b.historyIndex &&
           a.isDir == b.isDir;
}

QString decodeTextBytes(QByteArray bytes, bool truncated, bool *binaryOut) {
    *binaryOut = false;
    if (bytes.startsWith("\xEF\xBB\xBF"))
        bytes.remove(0, 3);
    if (bytes.size() >= 2 &&
        ((static_cast<uchar>(bytes.at(0)) == 0xFF && static_cast<uchar>(bytes.at(1)) == 0xFE) ||
         (static_cast<uchar>(bytes.at(0)) == 0xFE && static_cast<uchar>(bytes.at(1)) == 0xFF))) {
        const bool bigEndian = static_cast<uchar>(bytes.at(0)) == 0xFE;
        QStringDecoder decoder(bigEndian ? QStringDecoder::Utf16BE : QStringDecoder::Utf16LE);
        QString text = decoder.decode(bytes);
        text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
        return text;
    }
    if (bytes.contains('\0')) {
        *binaryOut = true;
        return {};
    }
    if (truncated) {
        int trailing = 0;
        int i = static_cast<int>(bytes.size()) - 1;
        while (i >= 0 && trailing < 4 && (static_cast<uchar>(bytes.at(i)) & 0xC0) == 0x80) {
            --i;
            ++trailing;
        }
        if (i >= 0) {
            const uchar lead = static_cast<uchar>(bytes.at(i));
            int expected = 0;
            if ((lead & 0x80) == 0)
                expected = 1;
            else if ((lead & 0xE0) == 0xC0)
                expected = 2;
            else if ((lead & 0xF0) == 0xE0)
                expected = 3;
            else if ((lead & 0xF8) == 0xF0)
                expected = 4;
            if (expected > 0 && bytes.size() - i < expected)
                bytes.truncate(i);
        }
    }
    QString text = QString::fromUtf8(bytes);
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    return text;
}

QString sanitizeSnippet(const QString &text, bool *truncatedOut) {
    *truncatedOut = false;
    QString snippet;
    snippet.reserve(std::min<qsizetype>(text.size(), FilePreviewService::kMaxDisplayChars));
    int lines = 1;
    for (qsizetype i = 0; i < text.size(); ++i) {
        if (snippet.size() >= FilePreviewService::kMaxDisplayChars) {
            *truncatedOut = true;
            break;
        }
        QChar ch = text.at(i);
        if (ch == QLatin1Char('\n')) {
            if (lines >= FilePreviewService::kMaxDisplayLines) {
                *truncatedOut = true;
                break;
            }
            ++lines;
        } else if ((ch.unicode() < 0x20 && ch != QLatin1Char('\t')) || ch.unicode() == 0x7f) {
            ch = QLatin1Char(' ');
        }
        snippet.append(ch);
    }
    return snippet;
}

struct PreviewBuildOptions {
    QString thumbnailCacheDir;
    bool externalThumbnailersEnabled = true;
    std::shared_ptr<std::atomic<int>> thumbnailCacheHits;
    std::shared_ptr<std::atomic<int>> subprocessRuns;
};

PreviewData buildPreviewData(const std::shared_ptr<std::atomic<quint64>> &generation,
                             const std::shared_ptr<std::atomic<bool>> &stopping,
                             quint64 expectedGen,
                             const PreviewSelection &selection,
                             const PreviewBuildOptions &options,
                             bool *cancelledOut) {
    *cancelledOut = false;
    PreviewData d;
    d.cacheKey = selection.key;
    d.path = selection.path;
    d.name = selection.name;
    d.context = selection.source == FilePreviewService::PreviewSource::File
        ? QStringLiteral("file")
        : QStringLiteral("clipboard");

    if (isCancelled(generation, stopping, expectedGen)) {
        *cancelledOut = true;
        return d;
    }

    if (selection.source == FilePreviewService::PreviewSource::ClipboardText) {
        bool snippetTruncated = false;
        const QString snippet = sanitizeSnippet(selection.text, &snippetTruncated);
        d.kind = PreviewKind::Text;
        d.typeLabel = QStringLiteral("Clipboard text");
        d.sizeBytes = -1;
        d.modifiedMs = 0;
        d.text = snippet;
        d.textTruncated = snippetTruncated;
        d.metricLabel = formatCharCount(selection.charCount);
        d.loaded = true;
        if (d.text.isEmpty())
            d.message = QStringLiteral("Empty text");
        if (isCancelled(generation, stopping, expectedGen)) {
            *cancelledOut = true;
            return d;
        }
        return d;
    }

    const bool isClipboardImage = selection.source == FilePreviewService::PreviewSource::ClipboardImage;
    const Classification cls = classify(selection.name, selection.isDir);
    if (isClipboardImage) {
        d.kind = PreviewKind::Image;
        d.typeLabel = cls.kind == PreviewKind::Image ? cls.typeLabel : QStringLiteral("Image");
    } else {
        d.kind = cls.kind;
        d.typeLabel = cls.typeLabel;
    }

    const QFileInfo fi(selection.path);
    if (!fi.exists()) {
        d.kind = PreviewKind::Unavailable;
        d.loaded = true;
        d.message = isClipboardImage
            ? QStringLiteral("Clipboard image is unavailable")
            : QStringLiteral("File is unavailable");
        return d;
    }
    if (fi.isSymLink()) {
        d.kind = PreviewKind::Unavailable;
        d.loaded = true;
        d.message = isClipboardImage
            ? QStringLiteral("Clipboard image is unavailable")
            : QStringLiteral("Symbolic links are not previewed");
        return d;
    }
    if (fi.isDir()) {
        if (isClipboardImage) {
            d.kind = PreviewKind::Unavailable;
            d.loaded = true;
            d.message = QStringLiteral("Clipboard image is unavailable");
            return d;
        }
        d.kind = PreviewKind::Folder;
        d.typeLabel = QStringLiteral("Folder");
        d.sizeBytes = -1;
        d.modifiedMs = fi.lastModified().toMSecsSinceEpoch();
        d.loaded = true;
        return d;
    }
    if (!fi.isFile()) {
        d.kind = PreviewKind::Unavailable;
        d.loaded = true;
        d.message = isClipboardImage
            ? QStringLiteral("Clipboard image is unavailable")
            : QStringLiteral("Not a regular file");
        return d;
    }

    d.sizeBytes = fi.size();
    d.modifiedMs = fi.lastModified().toMSecsSinceEpoch();

    if (isCancelled(generation, stopping, expectedGen)) {
        *cancelledOut = true;
        return d;
    }

    if (d.kind == PreviewKind::Image) {
        if (d.sizeBytes > FilePreviewService::kMaxImageFileBytes) {
            d.kind = PreviewKind::Unsupported;
            d.loaded = true;
            d.message = QStringLiteral("Image is too large to preview");
            return d;
        }
        QImageReader reader(selection.path);
        const DecodeResult decoded = decodeImageFromReader(reader, generation, stopping, expectedGen);
        if (decoded.status == DecodeStatus::Cancelled) {
            *cancelledOut = true;
            return d;
        }
        if (decoded.status == DecodeStatus::TooLarge) {
            d.kind = PreviewKind::Unsupported;
            d.loaded = true;
            d.message = QStringLiteral("Image is too large to preview");
            return d;
        }
        if (decoded.status == DecodeStatus::Unreadable) {
            d.kind = PreviewKind::Unsupported;
            d.loaded = true;
            d.message = isClipboardImage
                ? QStringLiteral("Clipboard image couldn't be read")
                : QStringLiteral("Couldn't read image");
            return d;
        }
        if (decoded.status == DecodeStatus::DecodeFailed) {
            d.kind = PreviewKind::Unsupported;
            d.loaded = true;
            d.message = isClipboardImage
                ? QStringLiteral("Clipboard image couldn't be decoded")
                : QStringLiteral("Couldn't decode image");
            return d;
        }
        d.imageWidth = decoded.originalSize.width();
        d.imageHeight = decoded.originalSize.height();
        d.image = decoded.image;
        d.kind = PreviewKind::Image;
        d.loaded = true;
        d.message.clear();
        return d;
    }

    if (d.kind == PreviewKind::Pdf || d.kind == PreviewKind::Video) {
        const QString absPath = fi.absoluteFilePath();
        const CachedThumbnail cached = tryLoadFreedesktopThumbnail(
            fi, d.kind, options.thumbnailCacheDir, generation, stopping, expectedGen);
        if (cached.cancelled) {
            *cancelledOut = true;
            return d;
        }
        if (cached.hit && !cached.image.isNull()) {
            if (options.thumbnailCacheHits)
                options.thumbnailCacheHits->fetch_add(1, std::memory_order_relaxed);
            d.image = cached.image;
            d.metaLabel = cached.metaLabel;
            if (d.kind == PreviewKind::Video && cached.mediaWidth > 0 && cached.mediaHeight > 0) {
                d.imageWidth = cached.mediaWidth;
                d.imageHeight = cached.mediaHeight;
            }
            d.loaded = true;
            d.message.clear();
            return d;
        }

        if (!options.externalThumbnailersEnabled) {
            d.loaded = true;
            d.message = d.kind == PreviewKind::Pdf
                ? QStringLiteral("No cached PDF preview available")
                : QStringLiteral("No cached video preview available");
            return d;
        }

        if (d.kind == PreviewKind::Pdf) {
            const QString pdftoppm = cachedExecutablePath(QStringLiteral("pdftoppm"));
            if (pdftoppm.isEmpty()) {
                d.loaded = true;
                d.message = QStringLiteral("PDF preview tool unavailable");
                return d;
            }
            const QStringList args = {
                QStringLiteral("-png"),
                QStringLiteral("-f"), QStringLiteral("1"),
                QStringLiteral("-l"), QStringLiteral("1"),
                QStringLiteral("-singlefile"),
                QStringLiteral("-scale-to"),
                QString::number(FilePreviewService::kThumbnailMaxDimension),
                QStringLiteral("--"),
                absPath,
            };
            const QString pdfinfo = cachedExecutablePath(QStringLiteral("pdfinfo"));
            ProcessResult proc;
            ProcessResult info;
            runBoundedProcessPair(
                pdftoppm, args,
                FilePreviewService::kThumbnailTimeoutMs,
                static_cast<int>(FilePreviewService::kMaxThumbnailOutputBytes),
                4096,
                proc,
                pdfinfo, {QStringLiteral("--"), absPath},
                FilePreviewService::kMetadataTimeoutMs,
                FilePreviewService::kMaxMetadataOutputBytes,
                2048,
                info,
                generation, stopping, expectedGen, options.subprocessRuns);
            if (proc.cancelled || info.cancelled) {
                *cancelledOut = true;
                return d;
            }
            if (info.ok) {
                const int pages = parsePdfPageCount(info.stdoutData);
                if (pages > 0)
                    d.metaLabel = formatPageCount(pages);
            }
            if (!proc.ok || proc.stdoutData.isEmpty()) {
                d.loaded = true;
                if (proc.timedOut) {
                    d.message = QStringLiteral("PDF preview timed out");
                } else if (proc.stderrData.contains("Password") || proc.stderrData.contains("password")) {
                    d.message = QStringLiteral("Password-protected PDF");
                } else {
                    d.message = QStringLiteral("Couldn't preview PDF");
                }
                return d;
            }
            const DecodeResult decoded = decodeImageBytes(proc.stdoutData, generation, stopping, expectedGen);
            if (decoded.status == DecodeStatus::Cancelled) {
                *cancelledOut = true;
                return d;
            }
            if (decoded.status != DecodeStatus::Ok || decoded.image.isNull()) {
                d.loaded = true;
                d.message = QStringLiteral("Couldn't preview PDF");
                return d;
            }
            d.image = decoded.image;
            d.loaded = true;
            d.message.clear();
            return d;
        }

        // Video: prefer fast ffmpegthumbnailer (10% seek) in parallel with ffprobe metadata,
        // falling back to ffmpeg frame 1 if ffmpegthumbnailer is missing or fails.
        const QString thumbBin = cachedExecutablePath(QStringLiteral("ffmpegthumbnailer"));
        const QString ffmpegBin = cachedExecutablePath(QStringLiteral("ffmpeg"));
        const QString ffprobeBin = cachedExecutablePath(QStringLiteral("ffprobe"));
        if (thumbBin.isEmpty() && ffmpegBin.isEmpty()) {
            d.loaded = true;
            d.message = QStringLiteral("Video preview tool unavailable");
            return d;
        }

        bool gotThumb = false;
        bool timedOut = false;
        bool metaDone = false;
        const QStringList ffprobeArgs = {
            QStringLiteral("-v"), QStringLiteral("error"),
            QStringLiteral("-select_streams"), QStringLiteral("v:0"),
            QStringLiteral("-show_entries"), QStringLiteral("stream=width,height:format=duration"),
            QStringLiteral("-of"), QStringLiteral("default=noprint_wrappers=1:nokey=0"),
            QStringLiteral("file:") + absPath,
        };
        auto applyVideoMeta = [&](const ProcessResult &info) {
            if (!info.ok)
                return;
            const VideoMetadata meta = parseFfprobeMetadata(info.stdoutData);
            if (meta.width > 0 && meta.height > 0) {
                d.imageWidth = meta.width;
                d.imageHeight = meta.height;
            }
            if (meta.durationSeconds > 0)
                d.metaLabel = formatDuration(meta.durationSeconds);
        };

        if (!thumbBin.isEmpty()) {
            const QStringList args = {
                QStringLiteral("-i"), absPath,
                QStringLiteral("-o"), QStringLiteral("-"),
                QStringLiteral("-c"), QStringLiteral("jpeg"),
                QStringLiteral("-q"), QStringLiteral("8"),
                QStringLiteral("-s"), QString::number(FilePreviewService::kThumbnailMaxDimension),
                QStringLiteral("-t"), QStringLiteral("10"),
            };
            ProcessResult proc;
            ProcessResult info;
            runBoundedProcessPair(
                thumbBin, args,
                FilePreviewService::kThumbnailTimeoutMs,
                static_cast<int>(FilePreviewService::kMaxThumbnailOutputBytes),
                4096,
                proc,
                ffprobeBin, ffprobeArgs,
                FilePreviewService::kMetadataTimeoutMs,
                16 * 1024,
                2048,
                info,
                generation, stopping, expectedGen, options.subprocessRuns);
            metaDone = !ffprobeBin.isEmpty();
            if (proc.cancelled || info.cancelled) {
                *cancelledOut = true;
                return d;
            }
            applyVideoMeta(info);
            timedOut = proc.timedOut;
            if (proc.ok && !proc.stdoutData.isEmpty()) {
                const DecodeResult decoded = decodeImageBytes(proc.stdoutData, generation, stopping, expectedGen);
                if (decoded.status == DecodeStatus::Cancelled) {
                    *cancelledOut = true;
                    return d;
                }
                if (decoded.status == DecodeStatus::Ok && !decoded.image.isNull()) {
                    d.image = decoded.image;
                    gotThumb = true;
                }
            }
        }

        if (!gotThumb && !ffmpegBin.isEmpty() && !timedOut) {
            const QString scaleExpr = QStringLiteral(
                "scale='min(%1,iw)':'min(%1,ih)':force_original_aspect_ratio=decrease")
                .arg(FilePreviewService::kThumbnailMaxDimension);
            const QStringList args = {
                QStringLiteral("-loglevel"), QStringLiteral("error"),
                QStringLiteral("-nostdin"),
                QStringLiteral("-i"), QStringLiteral("file:") + absPath,
                QStringLiteral("-frames:v"), QStringLiteral("1"),
                QStringLiteral("-vf"), scaleExpr,
                QStringLiteral("-f"), QStringLiteral("image2pipe"),
                QStringLiteral("-vcodec"), QStringLiteral("mjpeg"),
                QStringLiteral("-q:v"), QStringLiteral("5"),
                QStringLiteral("-"),
            };
            if (!metaDone && !ffprobeBin.isEmpty()) {
                ProcessResult proc;
                ProcessResult info;
                runBoundedProcessPair(
                    ffmpegBin, args,
                    FilePreviewService::kThumbnailTimeoutMs,
                    static_cast<int>(FilePreviewService::kMaxThumbnailOutputBytes),
                    4096,
                    proc,
                    ffprobeBin, ffprobeArgs,
                    FilePreviewService::kMetadataTimeoutMs,
                    16 * 1024,
                    2048,
                    info,
                    generation, stopping, expectedGen, options.subprocessRuns);
                if (proc.cancelled || info.cancelled) {
                    *cancelledOut = true;
                    return d;
                }
                applyVideoMeta(info);
                timedOut = proc.timedOut;
                if (proc.ok && !proc.stdoutData.isEmpty()) {
                    const DecodeResult decoded = decodeImageBytes(proc.stdoutData, generation, stopping, expectedGen);
                    if (decoded.status == DecodeStatus::Cancelled) {
                        *cancelledOut = true;
                        return d;
                    }
                    if (decoded.status == DecodeStatus::Ok && !decoded.image.isNull()) {
                        d.image = decoded.image;
                        gotThumb = true;
                    }
                }
            } else {
                const ProcessResult proc = runBoundedProcess(
                    ffmpegBin, args,
                    FilePreviewService::kThumbnailTimeoutMs,
                    static_cast<int>(FilePreviewService::kMaxThumbnailOutputBytes),
                    4096,
                    generation, stopping, expectedGen, options.subprocessRuns);
                if (proc.cancelled) {
                    *cancelledOut = true;
                    return d;
                }
                timedOut = proc.timedOut;
                if (proc.ok && !proc.stdoutData.isEmpty()) {
                    const DecodeResult decoded = decodeImageBytes(proc.stdoutData, generation, stopping, expectedGen);
                    if (decoded.status == DecodeStatus::Cancelled) {
                        *cancelledOut = true;
                        return d;
                    }
                    if (decoded.status == DecodeStatus::Ok && !decoded.image.isNull()) {
                        d.image = decoded.image;
                        gotThumb = true;
                    }
                }
            }
        }

        if (!gotThumb) {
            d.loaded = true;
            d.message = timedOut
                ? QStringLiteral("Video preview timed out")
                : QStringLiteral("Couldn't preview video");
            return d;
        }
        d.loaded = true;
        d.message.clear();
        return d;
    }

    if (d.kind == PreviewKind::Text) {
        QFile file(selection.path);
        if (!file.open(QIODevice::ReadOnly)) {
            d.kind = PreviewKind::Unavailable;
            d.loaded = true;
            d.message = QStringLiteral("Couldn't read file");
            return d;
        }
        const QByteArray bytes = file.read(FilePreviewService::kTextReadBytes);
        if (isCancelled(generation, stopping, expectedGen)) {
            *cancelledOut = true;
            return d;
        }
        const bool truncatedBySize = d.sizeBytes > bytes.size();
        bool binary = false;
        const QString decoded = decodeTextBytes(bytes, truncatedBySize, &binary);
        if (binary) {
            d.kind = PreviewKind::Unsupported;
            d.loaded = true;
            d.message = QStringLiteral("No preview for binary files");
            return d;
        }
        bool snippetTruncated = false;
        const QString snippet = sanitizeSnippet(decoded, &snippetTruncated);
        d.kind = PreviewKind::Text;
        d.loaded = true;
        d.text = snippet;
        d.textTruncated = truncatedBySize || snippetTruncated;
        if (d.text.isEmpty())
            d.message = QStringLiteral("Empty file");
        return d;
    }

    d.loaded = true;
    if (d.kind == PreviewKind::Unsupported)
        d.message = QStringLiteral("Preview not available for this file type");
    return d;
}

struct PreviewWorkerRequest {
    quint64 requestId = 0;
    quint64 expectedGen = 0;
    PreviewSelection selection;
    PreviewBuildOptions options;
    int delayMs = 0;
    std::shared_ptr<std::atomic<quint64>> generation;
    std::shared_ptr<std::atomic<bool>> stopping;
};

struct PreviewWorkerResult {
    quint64 requestId = 0;
    quint64 expectedGen = 0;
    bool cancelled = false;
    PreviewData data;
};

class PreviewRunnable : public QRunnable {
public:
    PreviewRunnable(QObject *context,
                    PreviewWorkerRequest request,
                    std::function<void(PreviewWorkerResult &&)> completion)
        : m_context(context)
        , m_request(std::move(request))
        , m_completion(std::move(completion)) {}

    void run() override {
        if (m_request.delayMs > 0)
            QThread::msleep(static_cast<unsigned long>(m_request.delayMs));

        PreviewWorkerResult out;
        out.requestId = m_request.requestId;
        out.expectedGen = m_request.expectedGen;
        if (isCancelled(m_request.generation, m_request.stopping, m_request.expectedGen)) {
            out.cancelled = true;
        } else {
            bool cancelled = false;
            out.data = buildPreviewData(m_request.generation,
                                        m_request.stopping,
                                        m_request.expectedGen,
                                        m_request.selection,
                                        m_request.options,
                                        &cancelled);
            out.cancelled = cancelled;
        }

        if (m_request.stopping && m_request.stopping->load(std::memory_order_relaxed))
            return;
        QMetaObject::invokeMethod(
            m_context,
            [completion = std::move(m_completion), out = std::move(out)]() mutable {
                completion(std::move(out));
            },
            Qt::QueuedConnection);
    }

private:
    QObject *m_context = nullptr;
    PreviewWorkerRequest m_request;
    std::function<void(PreviewWorkerResult &&)> m_completion;
};

} // namespace

class PreviewImageStore {
public:
    QString setImage(const QImage &image) {
        QMutexLocker locker(&m_mutex);
        m_token = QStringLiteral("v%1").arg(++m_serial);
        m_image = image;
        return m_token;
    }

    void clear() {
        QMutexLocker locker(&m_mutex);
        m_token.clear();
        m_image = QImage();
    }

    QImage imageForToken(const QString &token) const {
        QMutexLocker locker(&m_mutex);
        if (!m_image.isNull() && token == m_token)
            return m_image;
        return {};
    }

private:
    mutable QMutex m_mutex;
    quint64 m_serial = 0;
    QString m_token;
    QImage m_image;
};

FilePreviewImageProvider::FilePreviewImageProvider(std::shared_ptr<PreviewImageStore> store)
    : QQuickImageProvider(QQuickImageProvider::Image)
    , m_store(std::move(store)) {}

FilePreviewImageProvider::~FilePreviewImageProvider() = default;

QImage FilePreviewImageProvider::requestImage(const QString &id, QSize *size, const QSize &requestedSize) {
    Q_UNUSED(requestedSize);
    const QImage image = m_store ? m_store->imageForToken(id) : QImage();
    if (size)
        *size = image.size();
    return image;
}

struct FilePreviewService::Private {
    struct Pending {
        PreviewSelection selection;
        quint64 expectedGen = 0;
    };

    struct CacheEntry {
        PreviewData data;
        quint64 lastUsed = 0;
        qint64 imageBytes = 0;
        qint64 textChars = 0;
    };

    explicit Private(FilePreviewService *service)
        : q(service)
        , generation(std::make_shared<std::atomic<quint64>>(0))
        , stopping(std::make_shared<std::atomic<bool>>(false))
        , imageStore(std::make_shared<PreviewImageStore>())
        , thumbnailCacheHits(std::make_shared<std::atomic<int>>(0))
        , subprocessRuns(std::make_shared<std::atomic<int>>(0)) {
        pool.setMaxThreadCount(1);
        debounce.setSingleShot(true);
        debounce.setInterval(defaultDebounceMs);
    }

    FilePreviewService *q = nullptr;
    QThreadPool pool;
    QTimer debounce;
    int defaultDebounceMs = FilePreviewService::kDefaultDebounceMs;
    int workerDelayMsForTest = 0;
    QString thumbnailCacheDirForTest;
    bool externalThumbnailersEnabledForTest = true;
    bool visible = false;
    bool enabled = true;
    bool paneAvailable = true;
    std::shared_ptr<std::atomic<quint64>> generation;
    std::shared_ptr<std::atomic<bool>> stopping;
    std::shared_ptr<PreviewImageStore> imageStore;
    std::shared_ptr<std::atomic<int>> thumbnailCacheHits;
    std::shared_ptr<std::atomic<int>> subprocessRuns;

    PreviewSelection selection;
    bool hasSelection = false;
    QString emptyContext = QStringLiteral("file");
    QString emptyMessage;
    bool hasActiveState = false;
    QVariantMap preview;
    quint64 activeRequestId = 0;
    bool workerBusy = false;
    quint64 requestSerial = 0;
    int workerRuns = 0;
    std::optional<Pending> pending;
    qint64 selectionStartNs = 0;

    QHash<QString, CacheEntry> cache;
    quint64 useCounter = 0;
    qint64 cacheImageBytes = 0;
    qint64 cacheTextChars = 0;
    QVector<quint64> previewLatenciesUs;
    QVector<quint64> cachedLatenciesUs;

    bool workAllowed() const { return visible && enabled && paneAvailable; }

    QVariantMap toMap(const PreviewData &data, const QString &imageUrl) const {
        const bool isText = data.kind == PreviewKind::Text;
        const bool isVisual = isVisualKind(data.kind);
        const QString context = data.context.isEmpty() ? QStringLiteral("file") : data.context;
        QString sizeLabel;
        if (!data.metricLabel.isEmpty()) {
            sizeLabel = data.metricLabel;
        } else if (data.sizeBytes >= 0 && data.kind != PreviewKind::Folder &&
                   data.kind != PreviewKind::None) {
            sizeLabel = formatSize(data.sizeBytes);
        }
        const QString dimensionsLabel =
            data.imageWidth > 0 && data.imageHeight > 0
                ? QStringLiteral("%1 × %2").arg(data.imageWidth).arg(data.imageHeight)
                : QString();
        QVariantMap map;
        map.insert(QStringLiteral("kind"), kindString(data.kind));
        map.insert(QStringLiteral("context"), context);
        map.insert(QStringLiteral("path"), data.path);
        map.insert(QStringLiteral("name"), data.name);
        map.insert(QStringLiteral("displayPath"),
                   data.sourceLine.isEmpty() ? shortenHomePath(data.path) : data.sourceLine);
        map.insert(QStringLiteral("sourceLine"), data.sourceLine);
        map.insert(QStringLiteral("directory"), parentDirOf(data.path));
        map.insert(QStringLiteral("typeLabel"), data.typeLabel);
        map.insert(QStringLiteral("sizeBytes"), static_cast<qlonglong>(data.sizeBytes));
        map.insert(QStringLiteral("sizeLabel"), sizeLabel);
        map.insert(QStringLiteral("metaLabel"), data.metaLabel);
        map.insert(QStringLiteral("dimensionsLabel"), dimensionsLabel);
        map.insert(QStringLiteral("modifiedMs"), static_cast<qlonglong>(data.modifiedMs));
        map.insert(QStringLiteral("modifiedLabel"), formatModified(data.modifiedMs));
        map.insert(QStringLiteral("imageUrl"), imageUrl);
        map.insert(QStringLiteral("imageReady"), data.loaded && isVisual && !data.image.isNull());
        map.insert(QStringLiteral("text"), isText ? data.text : QString());
        map.insert(QStringLiteral("textReady"), data.loaded && isText);
        map.insert(QStringLiteral("textTruncated"), isText && data.textTruncated);
        map.insert(QStringLiteral("message"), data.message);
        map.insert(QStringLiteral("loading"), data.kind != PreviewKind::None && !data.loaded);
        return map;
    }

    PreviewData applySelectionContext(PreviewData data, const PreviewSelection &sel) const {
        data.cacheKey = sel.key;
        if (sel.source == FilePreviewService::PreviewSource::File) {
            data.context = QStringLiteral("file");
            data.path = sel.path;
            data.name = sel.name;
            data.sourceLine.clear();
            data.metricLabel.clear();
            return data;
        }
        data.context = QStringLiteral("clipboard");
        data.name = sel.name;
        data.modifiedMs = 0;
        data.sourceLine = QStringLiteral("Clipboard history · #%1").arg(sel.historyIndex + 1);
        data.metaLabel.clear();
        if (sel.source == FilePreviewService::PreviewSource::ClipboardImage) {
            data.path = sel.path;
            data.typeLabel = QStringLiteral("Clipboard image");
            data.metricLabel.clear();
        } else {
            data.path.clear();
            data.typeLabel = QStringLiteral("Clipboard text");
            data.metricLabel = formatCharCount(sel.charCount);
        }
        return data;
    }

    void recordLatency(bool cacheHit) {
        if (selectionStartNs <= 0)
            return;
        const qint64 now = monotonicNs();
        const qint64 delta = now - selectionStartNs;
        selectionStartNs = 0;
        if (delta < 0)
            return;
        const quint64 us = static_cast<quint64>(delta / 1000);
        QVector<quint64> &samples = cacheHit ? cachedLatenciesUs : previewLatenciesUs;
        if (samples.size() < kMaxLatencySamples)
            samples.push_back(us);
    }

    void emitIfChanged(const QVariantMap &next, bool active) {
        hasActiveState = active;
        if (preview == next)
            return;
        preview = next;
        emit q->previewChanged();
    }

    void publishLoaded(const PreviewData &data) {
        QString imageUrl;
        if (isVisualKind(data.kind) && !data.image.isNull()) {
            const QString token = imageStore->setImage(data.image);
            imageUrl = QStringLiteral("image://filepreview/%1").arg(token);
        } else {
            imageStore->clear();
        }
        recordLatency(data.cacheHit);
        emitIfChanged(toMap(data, imageUrl), true);
    }

    void publishImmediate(const PreviewData &data) {
        imageStore->clear();
        emitIfChanged(toMap(data, {}), true);
    }

    void publishNone() {
        imageStore->clear();
        PreviewData none;
        none.context = emptyContext;
        none.message = emptyMessage;
        emitIfChanged(toMap(none, {}), false);
    }

    void cancelWork() {
        generation->fetch_add(1, std::memory_order_relaxed);
        debounce.stop();
        pending.reset();
        activeRequestId = 0;
        imageStore->clear();
    }

    void removeCache(const QString &key) {
        auto it = cache.find(key);
        if (it == cache.end())
            return;
        cacheImageBytes -= it->imageBytes;
        cacheTextChars -= it->textChars;
        cache.erase(it);
    }

    void insertCache(const PreviewData &data) {
        if (data.cacheKey.isEmpty() || !data.loaded || data.kind == PreviewKind::None ||
            data.kind == PreviewKind::Unavailable) {
            return;
        }
        removeCache(data.cacheKey);
        CacheEntry entry;
        entry.data = data;
        entry.data.cacheHit = false;
        entry.lastUsed = ++useCounter;
        entry.imageBytes = data.image.isNull() ? 0 : static_cast<qint64>(data.image.sizeInBytes());
        entry.textChars = data.kind == PreviewKind::Text ? data.text.size() : 0;
        cache.insert(data.cacheKey, entry);
        cacheImageBytes += entry.imageBytes;
        cacheTextChars += entry.textChars;

        while (cache.size() > FilePreviewService::kMaxCacheEntries ||
               cacheImageBytes > FilePreviewService::kDecodedImageCacheBytes ||
               cacheTextChars > FilePreviewService::kTextCacheMaxChars) {
            QString victim;
            quint64 oldest = UINT64_MAX;
            for (auto it = cache.constBegin(); it != cache.constEnd(); ++it) {
                if (it.key() == data.cacheKey)
                    continue;
                if (it.value().lastUsed < oldest) {
                    oldest = it.value().lastUsed;
                    victim = it.key();
                }
            }
            if (victim.isEmpty())
                break;
            removeCache(victim);
        }
    }

    bool lookupCache(const QString &key, PreviewData *out) {
        auto it = cache.find(key);
        if (it == cache.end())
            return false;
        it->lastUsed = ++useCounter;
        *out = it->data;
        out->cacheHit = true;
        return true;
    }

    void beginCurrentSelection() {
        if (!workAllowed() || !hasSelection || selection.key.isEmpty()) {
            cancelWork();
            publishNone();
            return;
        }
        cancelWork();
        selectionStartNs = monotonicNs();

        PreviewData cached;
        if (lookupCache(selection.key, &cached)) {
            publishLoaded(applySelectionContext(cached, selection));
            return;
        }

        PreviewData immediate;
        if (selection.source == FilePreviewService::PreviewSource::ClipboardText) {
            immediate.kind = PreviewKind::Text;
        } else if (selection.source == FilePreviewService::PreviewSource::ClipboardImage) {
            immediate.kind = PreviewKind::Image;
        } else {
            const Classification cls = classify(selection.name, selection.isDir);
            immediate.kind = cls.kind;
            immediate.typeLabel = cls.typeLabel;
            if (immediate.kind == PreviewKind::Unsupported)
                immediate.message = QStringLiteral("Preview not available for this file type");
        }
        immediate = applySelectionContext(immediate, selection);
        immediate.loaded = false;
        publishImmediate(immediate);

        debounce.start(defaultDebounceMs);
    }

    void startWorker(const Pending &request) {
        if (workerBusy) {
            pending = request;
            return;
        }
        pending.reset();
        workerBusy = true;
        const quint64 requestId = ++requestSerial;
        activeRequestId = requestId;
        ++workerRuns;

        PreviewWorkerRequest workerRequest;
        workerRequest.requestId = requestId;
        workerRequest.expectedGen = request.expectedGen;
        workerRequest.selection = request.selection;
        workerRequest.options.thumbnailCacheDir = thumbnailCacheDirForTest;
        workerRequest.options.externalThumbnailersEnabled = externalThumbnailersEnabledForTest;
        workerRequest.options.thumbnailCacheHits = thumbnailCacheHits;
        workerRequest.options.subprocessRuns = subprocessRuns;
        workerRequest.delayMs = workerDelayMsForTest;
        workerRequest.generation = generation;
        workerRequest.stopping = stopping;

        auto completion = [this](PreviewWorkerResult &&result) {
            handleWorkerFinished(std::move(result));
        };
        pool.start(new PreviewRunnable(q, std::move(workerRequest), std::move(completion)));
    }

    void onDebounceTimeout() {
        if (!workAllowed() || !hasSelection || selection.key.isEmpty())
            return;
        Pending request;
        request.selection = selection;
        request.expectedGen = generation->load(std::memory_order_relaxed);
        if (workerBusy) {
            pending = request;
            return;
        }
        startWorker(request);
    }

    void handleWorkerFinished(PreviewWorkerResult &&result) {
        workerBusy = false;
        if (result.requestId == activeRequestId)
            activeRequestId = 0;
        if (!workAllowed()) {
            pending.reset();
            return;
        }
        const quint64 currentGen = generation->load(std::memory_order_relaxed);
        if (!result.cancelled &&
            result.expectedGen == currentGen &&
            hasSelection &&
            result.data.cacheKey == selection.key &&
            result.data.kind != PreviewKind::None) {
            publishLoaded(applySelectionContext(result.data, selection));
            insertCache(result.data);
        }
        if (pending && pending->expectedGen == currentGen &&
            hasSelection && sameSelection(pending->selection, selection)) {
            const Pending next = *pending;
            pending.reset();
            startWorker(next);
        }
    }

    void select(const PreviewSelection &next) {
        if (!visible || !enabled)
            return;
        if (hasSelection && sameSelection(next, selection)) {
            if (workAllowed() && !hasActiveState)
                beginCurrentSelection();
            return;
        }
        selection = next;
        hasSelection = !next.key.isEmpty();
        emptyContext = next.source == FilePreviewService::PreviewSource::File
            ? QStringLiteral("file")
            : QStringLiteral("clipboard");
        emptyMessage.clear();
        if (!hasSelection) {
            cancelWork();
            publishNone();
            return;
        }
        if (!workAllowed()) {
            cancelWork();
            publishNone();
            return;
        }
        beginCurrentSelection();
    }
};

FilePreviewService::FilePreviewService(QObject *parent)
    : QObject(parent)
    , d(std::make_unique<Private>(this)) {
    connect(&d->debounce, &QTimer::timeout, this, [this]() {
        d->onDebounceTimeout();
    });
}

FilePreviewService::~FilePreviewService() {
    if (!d)
        return;
    d->stopping->store(true, std::memory_order_relaxed);
    d->debounce.stop();
    d->pool.waitForDone();
}

QVariantMap FilePreviewService::preview() const {
    return d ? d->preview : QVariantMap{};
}

QQuickImageProvider *FilePreviewService::createImageProvider() {
    return new FilePreviewImageProvider(d->imageStore);
}

void FilePreviewService::setVisible(bool visible) {
    if (!d || d->visible == visible)
        return;
    d->visible = visible;
    if (!visible) {
        clearAll();
        return;
    }
    if (d->workAllowed() && d->hasSelection)
        d->beginCurrentSelection();
}

void FilePreviewService::setEnabled(bool enabled) {
    if (!d || d->enabled == enabled)
        return;
    d->enabled = enabled;
    if (!enabled) {
        clearAll();
        return;
    }
    if (d->workAllowed() && d->hasSelection)
        d->beginCurrentSelection();
}

void FilePreviewService::setPaneAvailable(bool available) {
    if (!d || d->paneAvailable == available)
        return;
    d->paneAvailable = available;
    if (!available) {
        d->cancelWork();
        d->publishNone();
        return;
    }
    if (d->workAllowed() && d->hasSelection && !d->hasActiveState)
        d->beginCurrentSelection();
}

void FilePreviewService::selectFile(const QString &path, const QString &name, bool isDir) {
    if (!d)
        return;
    PreviewSelection selection;
    selection.source = PreviewSource::File;
    selection.key = path;
    selection.path = path;
    selection.name = name;
    selection.isDir = isDir;
    d->select(selection);
}

void FilePreviewService::selectClipboardImage(const QString &id,
                                              const QString &path,
                                              const QString &name,
                                              int historyIndex) {
    if (!d)
        return;
    PreviewSelection selection;
    selection.source = PreviewSource::ClipboardImage;
    selection.itemId = id;
    selection.path = path;
    selection.key = path.isEmpty()
        ? QStringLiteral("clip:image:%1").arg(id)
        : path;
    selection.name = name;
    selection.historyIndex = historyIndex;
    d->select(selection);
}

void FilePreviewService::selectClipboardText(const QString &id,
                                             const QString &text,
                                             const QString &name,
                                             int charCount,
                                             int historyIndex) {
    if (!d)
        return;
    PreviewSelection selection;
    selection.source = PreviewSource::ClipboardText;
    selection.itemId = id;
    selection.key = QStringLiteral("clip:text:%1")
                        .arg(id.isEmpty() ? QString::number(historyIndex) : id);
    selection.text = text;
    selection.name = name;
    selection.charCount = charCount;
    selection.historyIndex = historyIndex;
    d->select(selection);
}

void FilePreviewService::clearSelection(const QString &context, const QString &message) {
    if (!d)
        return;
    if (!d->hasSelection && !d->hasActiveState) {
        d->emptyContext = context;
        d->emptyMessage = message;
        d->publishNone();
        return;
    }
    d->hasSelection = false;
    d->selection = PreviewSelection{};
    d->emptyContext = context;
    d->emptyMessage = message;
    d->cancelWork();
    d->publishNone();
}

void FilePreviewService::clearAll() {
    if (!d)
        return;
    d->cancelWork();
    d->hasSelection = false;
    d->selection = PreviewSelection{};
    d->emptyContext = QStringLiteral("file");
    d->emptyMessage.clear();
    d->cache.clear();
    d->cacheImageBytes = 0;
    d->cacheTextChars = 0;
    d->imageStore->clear();
    d->publishNone();
}

void FilePreviewService::setDebounceMsForTest(int ms) {
    if (!d)
        return;
    d->defaultDebounceMs = std::clamp(ms, 0, 5000);
}

void FilePreviewService::setWorkerDelayMsForTest(int ms) {
    if (!d)
        return;
    d->workerDelayMsForTest = std::clamp(ms, 0, 5000);
}

void FilePreviewService::setThumbnailCacheDirForTest(const QString &path) {
    if (!d)
        return;
    d->thumbnailCacheDirForTest = path;
}

void FilePreviewService::setExternalThumbnailersEnabledForTest(bool enabled) {
    if (!d)
        return;
    d->externalThumbnailersEnabledForTest = enabled;
}

int FilePreviewService::cacheImageBytesForTest() const {
    return d ? static_cast<int>(d->cacheImageBytes) : 0;
}

int FilePreviewService::cacheTextCharsForTest() const {
    return d ? static_cast<int>(d->cacheTextChars) : 0;
}

int FilePreviewService::cacheEntryCountForTest() const {
    return d ? static_cast<int>(d->cache.size()) : 0;
}

int FilePreviewService::workerRunCountForTest() const {
    return d ? d->workerRuns : 0;
}

int FilePreviewService::thumbnailCacheHitCountForTest() const {
    return d ? d->thumbnailCacheHits->load(std::memory_order_relaxed) : 0;
}

int FilePreviewService::subprocessRunCountForTest() const {
    return d ? d->subprocessRuns->load(std::memory_order_relaxed) : 0;
}

QVector<quint64> FilePreviewService::previewLatencySamplesUs() const {
    return d ? d->previewLatenciesUs : QVector<quint64>{};
}

QVector<quint64> FilePreviewService::cachedPreviewLatencySamplesUs() const {
    return d ? d->cachedLatenciesUs : QVector<quint64>{};
}

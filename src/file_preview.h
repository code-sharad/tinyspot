#pragma once

#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QString>
#include <QVariantMap>
#include <QVector>
#include <memory>

class PreviewImageStore;

class FilePreviewImageProvider : public QQuickImageProvider {
public:
    explicit FilePreviewImageProvider(std::shared_ptr<PreviewImageStore> store);
    ~FilePreviewImageProvider() override;

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

private:
    std::shared_ptr<PreviewImageStore> m_store;
};

// Shared desktop previews for dedicated file and clipboard search.
// One worker at a time, one latest-wins pending request, bounded in-memory cache,
// no disk cache, and no work while the panel is hidden.
class FilePreviewService : public QObject {
    Q_OBJECT
public:
    enum class PreviewSource {
        File,
        ClipboardImage,
        ClipboardText,
    };

    static constexpr int kThumbnailMaxDimension = 384;
    static constexpr qint64 kDecodedImageCacheBytes = 2 * 1024 * 1024;
    static constexpr int kTextCacheMaxChars = 64 * 1024;
    static constexpr int kMaxCacheEntries = 128;
    static constexpr int kTextReadBytes = 16 * 1024;
    static constexpr int kMaxDisplayChars = 4096;
    static constexpr int kMaxDisplayLines = 120;
    static constexpr qint64 kMaxImageFileBytes = 32 * 1024 * 1024;
    static constexpr int kMaxImageDimension = 10000;
    static constexpr qint64 kMaxImagePixels = 12 * 1024 * 1024;
    static constexpr qint64 kMaxDecoderTempBytes = 64 * 1024 * 1024;
    static constexpr qint64 kMaxThumbnailCacheFileBytes = 8 * 1024 * 1024;
    static constexpr qint64 kMaxThumbnailOutputBytes = 8 * 1024 * 1024;
    static constexpr int kMaxMetadataOutputBytes = 64 * 1024;
    static constexpr int kThumbnailTimeoutMs = 4000;
    static constexpr int kMetadataTimeoutMs = 1500;
    static constexpr int kDefaultDebounceMs = 70;

    explicit FilePreviewService(QObject *parent = nullptr);
    ~FilePreviewService() override;

    QVariantMap preview() const;
    QQuickImageProvider *createImageProvider();

    void setVisible(bool visible);
    void setEnabled(bool enabled);
    void setPaneAvailable(bool available);
    void selectFile(const QString &path, const QString &name, bool isDir);
    void selectClipboardImage(const QString &id,
                              const QString &path,
                              const QString &name,
                              int historyIndex);
    void selectClipboardText(const QString &id,
                             const QString &text,
                             const QString &name,
                             int charCount,
                             int historyIndex);
    void clearSelection(const QString &context = QStringLiteral("file"),
                        const QString &message = QString());
    void clearAll();

    void setDebounceMsForTest(int ms);
    void setWorkerDelayMsForTest(int ms);
    void setThumbnailCacheDirForTest(const QString &path);
    void setExternalThumbnailersEnabledForTest(bool enabled);
    int cacheImageBytesForTest() const;
    int cacheTextCharsForTest() const;
    int cacheEntryCountForTest() const;
    int workerRunCountForTest() const;
    int thumbnailCacheHitCountForTest() const;
    int subprocessRunCountForTest() const;
    QVector<quint64> previewLatencySamplesUs() const;
    QVector<quint64> cachedPreviewLatencySamplesUs() const;

signals:
    void previewChanged();

private:
    struct Private;
    std::unique_ptr<Private> d;
};

#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>

class QNetworkAccessManager;
class QNetworkReply;

// Opt-in HTTPS client for Google search URLs and autocomplete suggestions.
// Suggestions are debounced, bounded, timeout-limited and cancelled when stale.
// Queries are never logged or persisted by this class.
class GoogleSearchClient : public QObject {
    Q_OBJECT
public:
    static constexpr int kDebounceMs = 160;
    static constexpr int kTimeoutMs = 2500;
    static constexpr qsizetype kMaxResponseBytes = 64 * 1024;
    static constexpr int kMaxSuggestions = 8;
    static constexpr int kMaxSuggestionChars = 256;

    explicit GoogleSearchClient(QObject *parent = nullptr);
    ~GoogleSearchClient() override;

    // Test hook: overrides the suggest endpoint and optionally the debounce interval.
    void setEndpointForTest(const QUrl &url, int debounceMs = 0);

    static QUrl suggestUrl(const QString &query, const QUrl &endpoint = QUrl());
    static QUrl searchUrl(const QString &query);
    static QStringList parseSuggestions(const QByteArray &payload,
                                        int maxCount = kMaxSuggestions);

public slots:
    void request(const QString &query);
    void cancel();

signals:
    void suggestionsReady(const QString &query, const QStringList &suggestions);
    void suggestionsFailed(const QString &query);

private slots:
    void dispatch();
    void onReplyReadyRead();
    void onReplyFinished();

private:
    void abortActive();
    bool appendChunk(const QByteArray &chunk);

    QNetworkAccessManager *m_network = nullptr;
    QTimer m_debounce;
    QUrl m_endpoint;
    QString m_pendingQuery;
    QString m_activeQuery;
    QPointer<QNetworkReply> m_reply;
    QByteArray m_buffer;
    qsizetype m_maxResponseBytes = kMaxResponseBytes;
};

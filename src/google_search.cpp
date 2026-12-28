#include "google_search.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSet>
#include <QUrlQuery>

namespace {

QUrl defaultSuggestEndpoint() {
    return QUrl(QStringLiteral("https://suggestqueries.google.com/complete/search"));
}

QStringList parseSuggestionsImpl(const QByteArray &payload, int maxCount, bool *validOut) {
    if (validOut)
        *validOut = false;
    QStringList out;
    if (payload.isEmpty() || payload.size() > GoogleSearchClient::kMaxResponseBytes || maxCount <= 0)
        return out;

    QByteArray trimmed = payload.trimmed();
    if (!trimmed.startsWith('[')) {
        const qsizetype firstArray = trimmed.indexOf('[');
        if (firstArray < 0)
            return out;
        trimmed = trimmed.mid(firstArray);
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(trimmed, &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isArray())
        return out;

    const QJsonArray root = doc.array();
    if (root.size() < 2 || !root.at(1).isArray())
        return out;

    if (validOut)
        *validOut = true;

    QSet<QString> seen;
    for (const QJsonValue &value : root.at(1).toArray()) {
        if (!value.isString())
            continue;
        const QString suggestion = value.toString().simplified();
        if (suggestion.isEmpty() || suggestion.size() > GoogleSearchClient::kMaxSuggestionChars)
            continue;
        if (seen.contains(suggestion))
            continue;
        seen.insert(suggestion);
        out.push_back(suggestion);
        if (out.size() >= maxCount)
            break;
    }
    return out;
}

} // namespace

GoogleSearchClient::GoogleSearchClient(QObject *parent)
    : QObject(parent) {
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(kDebounceMs);
    connect(&m_debounce, &QTimer::timeout, this, &GoogleSearchClient::dispatch);
}

GoogleSearchClient::~GoogleSearchClient() {
    cancel();
}

void GoogleSearchClient::setEndpointForTest(const QUrl &url, int debounceMs) {
    cancel();
    m_endpoint = url;
    m_debounce.setInterval(debounceMs < 0 ? 0 : debounceMs);
}

QUrl GoogleSearchClient::suggestUrl(const QString &query, const QUrl &endpoint) {
    QUrl url = endpoint.isValid() && !endpoint.isEmpty() ? endpoint : defaultSuggestEndpoint();
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("client"), QStringLiteral("firefox"));
    params.addQueryItem(QStringLiteral("q"), query);
    url.setQuery(params);
    return url;
}

QUrl GoogleSearchClient::searchUrl(const QString &query) {
    QUrl url(QStringLiteral("https://www.google.com/search"));
    QUrlQuery params;
    params.addQueryItem(QStringLiteral("q"), query);
    url.setQuery(params);
    return url;
}

QStringList GoogleSearchClient::parseSuggestions(const QByteArray &payload, int maxCount) {
    return parseSuggestionsImpl(payload, maxCount, nullptr);
}

void GoogleSearchClient::request(const QString &query) {
    const QString clean = query.trimmed();
    if (clean.isEmpty()) {
        cancel();
        return;
    }
    if (clean == m_pendingQuery && m_debounce.isActive())
        return;
    if (clean == m_activeQuery && m_reply)
        return;

    abortActive();
    m_pendingQuery = clean;
    m_debounce.start();
}

void GoogleSearchClient::cancel() {
    m_debounce.stop();
    m_pendingQuery.clear();
    abortActive();
    m_activeQuery.clear();
    m_buffer.clear();
}

void GoogleSearchClient::abortActive() {
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    disconnect(reply, nullptr, this, nullptr);
    reply->abort();
    reply->deleteLater();
}

bool GoogleSearchClient::appendChunk(const QByteArray &chunk) {
    if (chunk.isEmpty())
        return true;
    if (m_buffer.size() + chunk.size() > m_maxResponseBytes)
        return false;
    m_buffer.append(chunk);
    return true;
}

void GoogleSearchClient::dispatch() {
    if (m_pendingQuery.isEmpty())
        return;
    const QString query = m_pendingQuery;
    m_pendingQuery.clear();

    abortActive();
    m_activeQuery = query;
    m_buffer.clear();

    if (!m_network)
        m_network = new QNetworkAccessManager(this);

    QNetworkRequest req(suggestUrl(query, m_endpoint));
    req.setHeader(QNetworkRequest::UserAgentHeader, QByteArrayLiteral("omarchy-launcher/0.1"));
    req.setTransferTimeout(kTimeoutMs);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                     QNetworkRequest::ManualRedirectPolicy);

    QNetworkReply *reply = m_network->get(req);
    reply->setReadBufferSize(m_maxResponseBytes + 1024);
    m_reply = reply;
    connect(reply, &QNetworkReply::readyRead, this, &GoogleSearchClient::onReplyReadyRead);
    connect(reply, &QNetworkReply::finished, this, &GoogleSearchClient::onReplyFinished);
}

void GoogleSearchClient::onReplyReadyRead() {
    if (!m_reply)
        return;
    const QByteArray chunk = m_reply->readAll();
    if (!appendChunk(chunk)) {
        const QString failedQuery = m_activeQuery;
        abortActive();
        m_activeQuery.clear();
        m_buffer.clear();
        m_pendingQuery.clear();
        if (!failedQuery.isEmpty())
            emit suggestionsFailed(failedQuery);
    }
}

void GoogleSearchClient::onReplyFinished() {
    QNetworkReply *reply = qobject_cast<QNetworkReply *>(sender());
    if (!reply)
        return;
    if (reply != m_reply) {
        reply->deleteLater();
        return;
    }

    m_reply = nullptr;
    const QString query = m_activeQuery;
    m_activeQuery.clear();

    bool withinLimit = appendChunk(reply->readAll());
    const QVariant statusAttr = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
    const int status = statusAttr.isValid() ? statusAttr.toInt() : 0;
    const bool ok = withinLimit && reply->error() == QNetworkReply::NoError && status == 200;
    const QByteArray payload = m_buffer;
    m_buffer.clear();
    reply->deleteLater();

    if (!ok || query.isEmpty() || payload.size() > m_maxResponseBytes) {
        if (!query.isEmpty())
            emit suggestionsFailed(query);
        return;
    }

    bool validJson = false;
    const QStringList suggestions = parseSuggestionsImpl(payload, kMaxSuggestions, &validJson);
    if (!validJson) {
        emit suggestionsFailed(query);
        return;
    }
    if (!suggestions.isEmpty())
        emit suggestionsReady(query, suggestions);
}

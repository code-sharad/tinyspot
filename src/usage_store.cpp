#include "usage_store.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QVector>
#include <algorithm>
#include <cmath>

UsageStore::UsageStore(const QString &statePath, QObject *parent)
    : QObject(parent)
    , m_statePath(statePath.isEmpty() ? defaultStatePath() : statePath) {
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(2000);
    connect(&m_saveTimer, &QTimer::timeout, this, [this]() {
        if (m_dirty && m_autoSave)
            saveNow();
    });
}

UsageStore::~UsageStore() {
    if (m_dirty && m_autoSave)
        saveNow();
}

QString UsageStore::defaultStatePath() {
    const QString xdgState = qEnvironmentVariable("XDG_STATE_HOME");
    const QString base = xdgState.isEmpty()
                             ? (QDir::homePath() + QStringLiteral("/.local/state"))
                             : xdgState;
    return QDir::cleanPath(base + QStringLiteral("/omarchy-launcher/usage.json"));
}

bool UsageStore::isSafeOpaqueId(const QString &id) {
    if (id.isEmpty() || id.size() > 256)
        return false;
    // Never persist usage for private clipboard items or transient calculator rows.
    if (id.startsWith(QLatin1String("clip:")) || id.startsWith(QLatin1String("calc:")))
        return false;
    return true;
}

QString UsageStore::normalizeQueryKey(const QString &queryLower) {
    const QString trimmed = queryLower.trimmed().toLower();
    if (trimmed.isEmpty() || trimmed.size() > 32)
        return {};
    return trimmed;
}

bool UsageStore::load(QString *errorOut) {
    QFile f(m_statePath);
    if (!f.exists()) {
        m_records.clear();
        m_dirty = false;
        return true;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to read usage store");
        return false;
    }
    if (f.size() > kMaxFileBytes) {
        if (errorOut)
            *errorOut = QStringLiteral("Usage store exceeds maximum allowed size");
        return false;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid usage JSON");
        return false;
    }

    const QJsonObject root = doc.object();
    const int version = root.value(QStringLiteral("version")).toInt(1);
    if (version != 1) {
        if (errorOut)
            *errorOut = QStringLiteral("Unsupported usage version");
        return false;
    }

    const QJsonObject itemsObj = root.value(QStringLiteral("items")).toObject();
    QHash<QString, UsageRecord> loaded;
    for (auto it = itemsObj.constBegin(); it != itemsObj.constEnd(); ++it) {
        const QString id = it.key();
        if (!isSafeOpaqueId(id) || !it.value().isObject())
            continue;
        const QJsonObject recObj = it.value().toObject();
        UsageRecord rec;
        rec.count = std::clamp(recObj.value(QStringLiteral("count")).toInt(0), 0, 100000);
        rec.lastUsedSec = recObj.value(QStringLiteral("lastUsed")).toInteger(0);
        if (rec.count <= 0 || rec.lastUsedSec <= 0)
            continue;

        const QJsonObject qObj = recObj.value(QStringLiteral("queries")).toObject();
        for (auto qt = qObj.constBegin(); qt != qObj.constEnd(); ++qt) {
            if (rec.queryHits.size() >= kMaxQueriesPerItem)
                break;
            const QString qk = normalizeQueryKey(qt.key());
            const int hits = std::clamp(qt.value().toInt(0), 0, 10000);
            if (!qk.isEmpty() && hits > 0)
                rec.queryHits.insert(qk, hits);
        }
        loaded.insert(id, std::move(rec));
    }

    m_records = std::move(loaded);
    pruneIfNeeded(QDateTime::currentSecsSinceEpoch());
    m_dirty = false;
    return true;
}

bool UsageStore::saveNow(QString *errorOut) const {
    const QFileInfo fi(m_statePath);
    const QString parentDir = fi.absolutePath();
    if (!parentDir.isEmpty() && !QDir().mkpath(parentDir)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to create usage directory");
        return false;
    }

    QJsonObject itemsObj;
    for (auto it = m_records.constBegin(); it != m_records.constEnd(); ++it) {
        if (!isSafeOpaqueId(it.key()))
            continue;
        const UsageRecord &rec = it.value();
        QJsonObject recObj;
        recObj.insert(QStringLiteral("count"), rec.count);
        recObj.insert(QStringLiteral("lastUsed"), rec.lastUsedSec);
        if (!rec.queryHits.isEmpty()) {
            QJsonObject qObj;
            for (auto qt = rec.queryHits.constBegin(); qt != rec.queryHits.constEnd(); ++qt)
                qObj.insert(qt.key(), qt.value());
            recObj.insert(QStringLiteral("queries"), qObj);
        }
        itemsObj.insert(it.key(), recObj);
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("items"), itemsObj);

    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);

    QSaveFile file(m_statePath);
    if (!file.open(QIODevice::WriteOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Failed to write usage store");
        return false;
    }
    constexpr QFileDevice::Permissions ownerOnly =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    file.setPermissions(ownerOnly);
    if (file.write(payload) != payload.size() || !file.commit()) {
        file.cancelWriting();
        if (errorOut)
            *errorOut = QStringLiteral("Failed to commit usage store");
        return false;
    }
    QFile::setPermissions(m_statePath, ownerOnly);
    const_cast<UsageStore *>(this)->m_dirty = false;
    return true;
}

void UsageStore::reset() {
    m_saveTimer.stop();
    m_records.clear();
    m_dirty = false;
    if (m_autoSave && QFile::exists(m_statePath))
        QFile::remove(m_statePath);
}

void UsageStore::recordActivation(const QString &opaqueId,
                                  const QString &queryLower,
                                  qint64 nowSec) {
    if (!isSafeOpaqueId(opaqueId))
        return;
    const qint64 ts = nowSec > 0 ? nowSec : QDateTime::currentSecsSinceEpoch();

    UsageRecord &rec = m_records[opaqueId];
    rec.count = std::min(rec.count + 1, 100000);
    rec.lastUsedSec = ts;

    const QString qk = normalizeQueryKey(queryLower);
    if (!qk.isEmpty()) {
        if (rec.queryHits.contains(qk)) {
            rec.queryHits[qk] = std::min(rec.queryHits[qk] + 1, 10000);
        } else {
            if (rec.queryHits.size() >= kMaxQueriesPerItem) {
                // Evict lowest-hit query key.
                auto victim = rec.queryHits.begin();
                for (auto it = rec.queryHits.begin(); it != rec.queryHits.end(); ++it) {
                    if (it.value() < victim.value())
                        victim = it;
                }
                rec.queryHits.erase(victim);
            }
            rec.queryHits.insert(qk, 1);
        }
    }

    pruneIfNeeded(ts);
    m_dirty = true;
    scheduleSave();
}

int UsageStore::scoreBoost(const QString &opaqueId,
                           const QString &queryLower,
                           qint64 nowSec) const {
    const auto it = m_records.constFind(opaqueId);
    if (it == m_records.constEnd())
        return 0;

    const UsageRecord &rec = it.value();
    const qint64 ts = nowSec > 0 ? nowSec : QDateTime::currentSecsSinceEpoch();
    const double ageDays = std::max(0.0, static_cast<double>(ts - rec.lastUsedSec) / 86400.0);
    const double decay = std::exp(-ageDays / kHalfLifeDays * 0.69314718056);

    // Smooth sublinear frequency score + recency bonus.
    const double frecency = std::log2(1.0 + static_cast<double>(rec.count)) * 38.0 * decay;
    double boost = frecency;

    const QString qk = normalizeQueryKey(queryLower);
    if (!qk.isEmpty() && !rec.queryHits.isEmpty()) {
        int bestHits = 0;
        for (auto qt = rec.queryHits.constBegin(); qt != rec.queryHits.constEnd(); ++qt) {
            if (qt.key() == qk) {
                bestHits = std::max(bestHits, qt.value() * 2);
            } else if (qt.key().startsWith(qk) || qk.startsWith(qt.key())) {
                bestHits = std::max(bestHits, qt.value());
            }
        }
        if (bestHits > 0)
            boost += std::min(90.0, std::log2(1.0 + bestHits) * 32.0 * decay);
    }

    return std::clamp(static_cast<int>(std::llround(boost)), 0, 220);
}

void UsageStore::pruneIfNeeded(qint64 nowSec) {
    if (m_records.size() <= kMaxItems)
        return;

    struct ScoredId {
        QString id;
        int score;
        qint64 lastUsed;
    };
    QVector<ScoredId> all;
    all.reserve(m_records.size());
    for (auto it = m_records.constBegin(); it != m_records.constEnd(); ++it)
        all.push_back({it.key(), scoreBoost(it.key(), {}, nowSec), it.value().lastUsedSec});

    std::sort(all.begin(), all.end(), [](const ScoredId &a, const ScoredId &b) {
        if (a.score != b.score)
            return a.score > b.score;
        return a.lastUsed > b.lastUsed;
    });

    for (qsizetype i = kMaxItems; i < all.size(); ++i)
        m_records.remove(all.at(i).id);
}

void UsageStore::scheduleSave() {
    if (!m_autoSave)
        return;
    if (!m_saveTimer.isActive())
        m_saveTimer.start();
}

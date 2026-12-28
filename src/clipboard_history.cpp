#include "clipboard_history.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>

QString ClipboardHistory::defaultHistoryPath() {
    const QString xdgState = qEnvironmentVariable("XDG_STATE_HOME");
    const QString base = xdgState.isEmpty()
                             ? (QDir::homePath() + QStringLiteral("/.local/state"))
                             : xdgState;
    return QDir::cleanPath(base + QStringLiteral("/omarchy/clipboard-history.json"));
}

QString ClipboardHistory::makePreview(const QString &text, int maxLen) {
    if (maxLen <= 0)
        return {};
    QString out;
    out.reserve(qMin(static_cast<int>(text.size()), maxLen + 4));
    bool pendingSpace = false;
    for (QChar ch : text) {
        if (ch == QLatin1Char('\n') || ch == QLatin1Char('\r') || ch == QLatin1Char('\t') || ch.isSpace()) {
            if (!out.isEmpty())
                pendingSpace = true;
        } else if (ch.unicode() >= 32) {
            if (pendingSpace) {
                if (out.size() + 1 >= maxLen) {
                    out.append(QChar(0x2026)); // …
                    return out;
                }
                out.append(QLatin1Char(' '));
                pendingSpace = false;
            } else if (out.size() >= maxLen) {
                out.append(QChar(0x2026)); // …
                return out;
            }
            out.append(ch);
        }
    }
    return out;
}

bool ClipboardHistory::parseJson(const QByteArray &json,
                                 QVector<ClipboardItem> *out,
                                 QString *errorOut,
                                 int maxItems) {
    if (!out)
        return false;
    out->clear();

    if (json.size() > kMaxHistoryBytes) {
        if (errorOut)
            *errorOut = QStringLiteral("Clipboard history exceeds size limit");
        return false;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray()) {
        if (errorOut)
            *errorOut = QStringLiteral("Invalid clipboard history format");
        return false;
    }

    const QJsonArray arr = doc.array();
    out->reserve(qMin(static_cast<int>(arr.size()), maxItems));
    for (int i = 0; i < arr.size() && out->size() < maxItems; ++i) {
        if (!arr.at(i).isObject())
            continue;
        const QJsonObject obj = arr.at(i).toObject();
        const QString type = obj.value(QStringLiteral("type")).toString();
        if (type == QLatin1String("text")) {
            const QString text = obj.value(QStringLiteral("text")).toString();
            if (text.isEmpty())
                continue;
            ClipboardItem item;
            item.historyIndex = i;
            item.type = QStringLiteral("text");
            item.text = text;
            item.charCount = static_cast<int>(text.size());
            item.preview = makePreview(text);
            if (item.preview.isEmpty())
                item.preview = QStringLiteral("(whitespace)");
            out->push_back(std::move(item));
        } else if (type == QLatin1String("image")) {
            const QString path = obj.value(QStringLiteral("path")).toString();
            if (path.isEmpty() || !QDir::isAbsolutePath(path))
                continue;
            ClipboardItem item;
            item.historyIndex = i;
            item.type = QStringLiteral("image");
            item.imagePath = QDir::cleanPath(path);
            item.preview = QFileInfo(item.imagePath).fileName();
            if (item.preview.isEmpty())
                item.preview = QStringLiteral("Image");
            out->push_back(std::move(item));
        }
    }
    return true;
}

QVector<ClipboardItem> ClipboardHistory::loadFromFile(const QString &path,
                                                      QString *errorOut,
                                                      int maxItems) {
    QVector<ClipboardItem> items;
    const QString target = path.isEmpty() ? defaultHistoryPath() : path;
    QFile f(target);
    if (!f.exists()) {
        if (errorOut)
            *errorOut = QStringLiteral("No Omarchy clipboard history found");
        return items;
    }
    if (!f.open(QIODevice::ReadOnly)) {
        if (errorOut)
            *errorOut = QStringLiteral("Unable to read clipboard history");
        return items;
    }
    if (f.size() > kMaxHistoryBytes) {
        if (errorOut)
            *errorOut = QStringLiteral("Clipboard history exceeds size limit");
        return items;
    }
    parseJson(f.readAll(), &items, errorOut, maxItems);
    return items;
}

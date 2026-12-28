#pragma once

#include <QString>
#include <QVector>

struct ClipboardItem {
    int historyIndex = -1; // original index inside clipboard-history.json
    QString type;          // "text" or "image"
    QString text;          // raw text (never logged or persisted by launcher!)
    QString preview;       // single-line truncated preview for rendering
    QString imagePath;     // absolute image path when type == "image"
    int charCount = 0;
};

class ClipboardHistory {
public:
    static constexpr qint64 kMaxHistoryBytes = 4 * 1024 * 1024;
    static constexpr int kMaxItems = 200;

    static QString defaultHistoryPath();
    static bool parseJson(const QByteArray &json,
                          QVector<ClipboardItem> *out,
                          QString *errorOut = nullptr,
                          int maxItems = kMaxItems);
    static QVector<ClipboardItem> loadFromFile(const QString &path = {},
                                               QString *errorOut = nullptr,
                                               int maxItems = kMaxItems);
    static QString makePreview(const QString &text, int maxLen = 120);
};

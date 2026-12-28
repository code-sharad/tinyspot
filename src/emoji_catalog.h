#pragma once

#include <QString>
#include <QVector>

struct EmojiEntry {
    const char *emoji;     // UTF-8 emoji sequence
    const char *label;     // short display label shown under the emoji in grid
    const char *keywords;  // space-separated search keywords
    const char *category;  // Smileys, Gestures, Symbols, Tech, Nature, Food, Travel
};

class EmojiCatalog {
public:
    static const QVector<EmojiEntry> &all();
    static QString stableId(const char *emojiUtf8);
    // Fast search returning indices into all() sorted by match quality (empty query preserves order).
    static QVector<int> search(const QString &query, int maxResults = 150);
};

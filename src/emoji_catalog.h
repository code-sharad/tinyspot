#pragma once

#include <QString>
#include <QVector>

struct EmojiEntry {
    const char *emoji;     // UTF-8 emoji sequence
    const char *label;     // short display label shown in hover preview
    const char *keywords;  // space-separated search keywords
    const char *category;  // Smileys, Hearts, Gestures, Nature, Food, Tech, Travel, Symbols
};

struct EmojiCategory {
    const char *id;
    const char *title;
    const char *icon;      // UTF-8 Nerd Font / MDI glyph for category tabs
};

class EmojiCatalog {
public:
    static const QVector<EmojiEntry> &all();
    static const QVector<EmojiCategory> &categories();
    static QString categoryTitle(const QString &categoryId);
    static QString stableId(const char *emojiUtf8);
    // Fast search returning indices into all() sorted by match quality (empty query preserves order).
    // Passing a category restricts results to that category.
    static QVector<int> search(const QString &query, int maxResults = 150, const QString &category = {});
};

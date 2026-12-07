#ifndef BIGEMOJI_H
#define BIGEMOJI_H

#include "stickers/emojiTable.h"

#include <QSet>
#include <QString>
#include <QVector>

// 1 to 3 when text is only that many emoji (spaces aside); 0 otherwise. A flag and a keycap count as one.
inline int bigEmoji(const QString &text)
{
    // The first code point of each emoji in the picker's table. ASCII ones (a keycap's digit, # or *) count only before
    // U+20E3.
    static QSet<uint> starts;
    if (starts.isEmpty()) {
        for (unsigned g = 0; g < sizeof kEmojiTable / sizeof kEmojiTable[0]; ++g) {
            foreach (const QString &e, QString::fromUtf8(kEmojiTable[g].emoji).split(' ', QString::SkipEmptyParts)) {
                const uint first = e.toUcs4().value(0);
                if (first > 0x7F)
                    starts.insert(first);
            }
        }
    }
    // Not toUcs4(): the phone's Qt leaves a 0 after each surrogate pair, so every emoji past U+FFFF also read as a stray
    // character.
    QVector<uint> cps;
    for (int i = 0; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c.isHighSurrogate() && i + 1 < text.size() && text.at(i + 1).isLowSurrogate()) {
            cps << QChar::surrogateToUcs4(c, text.at(i + 1));
            ++i;
        } else {
            cps << c.unicode();
        }
    }
    int n = 0;
    bool joined = false;
    bool flagOpen = false;
    for (int i = 0; i < cps.size(); ++i) {
        const uint c = cps.at(i);
        if (c == 0x200D) {
            if (n == 0)
                return 0;
            joined = true;
            continue;
        }
        if (c == 0xFE0F || c == 0xFE0E || (c >= 0x1F3FB && c <= 0x1F3FF) || (c >= 0xE0020 && c <= 0xE007F)) {
            if (n == 0)
                return 0;
            continue;
        }
        if (c < 0x10000 && QChar(ushort(c)).isSpace()) {
            joined = flagOpen = false;
            continue;
        }
        if (c >= 0x1F1E6 && c <= 0x1F1FF) {
            flagOpen = !flagOpen;
            if (!flagOpen)
                continue;
        } else if ((c >= '0' && c <= '9') || c == '#' || c == '*') {
            int j = i + 1;
            if (j < cps.size() && cps.at(j) == 0xFE0F)
                ++j;
            if (j >= cps.size() || cps.at(j) != 0x20E3)
                return 0;
            i = j;
        } else if (!starts.contains(c)) {
            return 0;
        }
        if (!joined && ++n > 3)
            return 0;
        joined = false;
    }
    return n;
}

#endif

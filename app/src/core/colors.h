#ifndef COLORS_H
#define COLORS_H

#include <QString>
#include <QStringList>

// Same colour on every run. Not qHash: Qt 4's string hash keeps the last character in its low bits, so keys with a common
// suffix got one colour.
inline const char *pickColor(const QString &key, const char *const *colors, int n)
{
    uint h = 2166136261u;
    for (int i = 0; i < key.size(); ++i) {
        h ^= key.at(i).unicode();
        h *= 16777619u;
    }
    return colors[h % n];
}

// Telegram's seven peer colours in accent id order (0 red, 1 orange, 2 violet, 3 green, 4 cyan, 5 blue, 6 pink), so the
// engine's senders.get names one by index.
static const char *const kSenders[] = { "#E17076", "#FAA774", "#A695E7", "#7BC862", "#6EC9CB", "#65AADD",
                                        "#EE7AAE" };
static const int kSenderCount = sizeof kSenders / sizeof *kSenders;

inline QString firstChar(const QString &word)
{
    return word.left(word.at(0).isHighSurrogate() ? 2 : 1).toUpper();
}

// "#" for a bare number.
inline QString initials(const QString &name)
{
    const QStringList words = name.split(' ', QString::SkipEmptyParts);
    if (words.isEmpty() || name.startsWith('+'))
        return "#";
    QString s = firstChar(words.first());
    if (words.size() > 1 && words.last().at(0).isLetter())
        s += firstChar(words.last());
    return s;
}

#endif

// EmojiSearch: the emoji a typed name or shortcode finds, and drawable's flags
#include "core/drawable.h"
#include "stickers/EmojiSearch.h"
#include "stickers/emojiTable.h"

#include <QSet>
#include <QStringList>
#include <assert.h>
#include <stdio.h>

static QStringList find(const char *typed, int limit = 300)
{
    QStringList out;
    const std::vector<int> found = EmojiSearch::find(typed, limit);
    for (unsigned i = 0; i < found.size(); ++i)
        out << QString::fromUtf8(kEmojiNames[found[i]].emoji);
    return out;
}

static QString u(const char *s) { return QString::fromUtf8(s); }

static QString flag(int n)
{
    const uint cp = 0xF0000 + n;
    return QString(QChar(QChar::highSurrogate(cp))) + QChar(QChar::lowSurrogate(cp));
}

int main()
{
    // Every emoji of the picker, in its order.
    QStringList table;
    for (unsigned g = 0; g < sizeof kEmojiTable / sizeof *kEmojiTable; ++g)
        table += u(kEmojiTable[g].emoji).split(' ');
    assert(table.size() == int(sizeof kEmojiNames / sizeof *kEmojiNames));
    for (int i = 0; i < table.size(); ++i)
        assert(table[i] == u(kEmojiNames[i].emoji));

    // The shortcode itself first, then those that start with it, then a word of a name.
    QStringList r = find("heart");
    assert(r.first() == u("❤️"));
    assert(r.indexOf(u("😍")) > 0 && r.indexOf(u("😍")) < r.indexOf(u("💖"))); // heart_eyes, sparkling_heart
    assert(find("HEART") == r && find("heart ") == r);
    assert(find("hear").contains(u("❤️")));
    assert(find("red hea").first() == u("❤️"));
    assert(find("thumbs up").first() == u("👍") && find("thumbs_up").first() == u("👍") && find("+1").first() == u("👍"));
    assert(find("love").contains(u("❤️"))); // one of its other words
    assert(!find("eart").contains(u("❤️")) && find("eart").contains(u("🌍"))); // a word's start ("earth"), not its middle
    assert(find("").isEmpty() && find(" _ ").isEmpty() && find("zzzz").isEmpty() && find("\xC3\xA8").isEmpty());
    assert(find("a", 5).size() == 5);
    // Flags, by country, by letters, and all of them.
    assert(find("italy").first() == u("🇮🇹") && find("it").first() == u("🇮🇹") && find("england").first() == u("🏴󠁧󠁢󠁥󠁮󠁧󠁿"));
    assert(find("flag").size() >= 262);

    assert(u(EmojiSearch::byCode("heart")) == u("❤️") && u(EmojiSearch::byCode("Joy")) == u("😂"));
    assert(u(EmojiSearch::byCode("thumbsup")) == u("👍"));
    assert(!*EmojiSearch::byCode("hear") && !*EmojiSearch::byCode(""));

    // Drawing: a flag is one private code point; anything else as it was.
    assert(drawable(u("ciao 🇮🇹!")) == u("ciao ") + flag(8 * 26 + 19) + "!");
    assert(drawable(u("🇮🇹🇫🇷")) == flag(8 * 26 + 19) + flag(5 * 26 + 17));
    assert(drawable(u("🇿🇿🇮🇹")) == u("🇿🇿") + flag(8 * 26 + 19)); // no such country: both letters stay, the next pair is whole
    assert(drawable(u("🇮")) == u("🇮") && drawable(u("a🇮 🇹")) == u("a🇮 🇹"));
    assert(drawable(u("🏴󠁧󠁢󠁥󠁮󠁧󠁿🏴󠁧󠁢󠁷󠁬󠁳󠁿")) == flag(676) + flag(678));
    assert(drawable(u("🏴")) == u("🏴") && drawable(u("🏴‍☠️")) == u("🏴‍☠️"));
    assert(drawable(u("1️⃣")) == u("1️") && drawable(u("")) == u("") && drawable(u("😂 text")) == u("😂 text"));
    // Every flag of the picker is drawn as its own.
    QSet<QString> flags;
    foreach (const QString &e, table) {
        const QString d = drawable(e);
        if (d != e)
            flags << d;
    }
    assert(flags.size() == 262);
    return 0;
}

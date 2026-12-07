// colors.h (pickColor, kSenders, firstChar, initials): run with tests/ui/run.sh
#include "colors.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static QString U(const char *s) { return QString::fromUtf8(s); }

static const char *const kPalette[] = { "c0", "c1", "c2", "c3", "c4", "c5", "c6" };

static const char *pick(const char *key, int n = 7) { return pickColor(U(key), kPalette, n); }

int main()
{
    // pickColor: FNV-1a over the UTF-16 units, modulo n; stable across runs.
    assert(!strcmp(pick(""), "c2")); // the empty key is the offset basis, 2166136261 % 7
    assert(!strcmp(pick("a"), "c5"));
    assert(!strcmp(pick("Anna"), "c1"));
    assert(!strcmp(pick("\xC3\xA9"), "c0"));          // a non-ASCII unit
    assert(!strcmp(pick("\xF0\x9F\x98\x80"), "c2"));  // a surrogate pair hashes as two units
    assert(!strcmp(pick("a"), pick("a")));
    assert(!strcmp(pick("anything", 1), "c0"));       // one colour: always the first
    assert(!strcmp(pick("", 1), "c0"));
    // The bug the comment names: keys that differ only in their last character must not all share one colour.
    const char *tail[] = { "12345@s.whatsapp.net", "12346@s.whatsapp.net", "12347@s.whatsapp.net", "12348@s.whatsapp.net" };
    assert(!strcmp(pick(tail[0]), "c3") && !strcmp(pick(tail[1]), "c0"));
    assert(!strcmp(pick(tail[2]), "c0") && !strcmp(pick(tail[3]), "c3"));
    // Always a member of the palette, for every n.
    for (int n = 1; n <= 7; ++n) {
        const char *c = pick("someone@x", n);
        bool in = false;
        for (int i = 0; i < n; ++i)
            in = in || c == kPalette[i];
        assert(in);
    }

    // kSenders: Telegram's seven peer colours in accent-id order.
    assert(kSenderCount == 7);
    assert(!strcmp(kSenders[0], "#E17076") && !strcmp(kSenders[1], "#FAA774") && !strcmp(kSenders[2], "#A695E7"));
    assert(!strcmp(kSenders[3], "#7BC862") && !strcmp(kSenders[4], "#6EC9CB") && !strcmp(kSenders[5], "#65AADD"));
    assert(!strcmp(kSenders[6], "#EE7AAE"));
    assert(pickColor(U("x"), kSenders, kSenderCount)[0] == '#');

    // firstChar: the first character upper-cased; a surrogate pair stays whole.
    assert(firstChar(U("anna")) == U("A"));
    assert(firstChar(U("Anna")) == U("A"));
    assert(firstChar(U("7up")) == U("7"));
    assert(firstChar(U("\xC3\xA9mile")) == U("\xC3\x89"));       // é -> É
    assert(firstChar(U("\xF0\x9F\x98\x80x")) == U("\xF0\x9F\x98\x80"));
    assert(firstChar(U("\xF0\x9F\x98\x80")) == U("\xF0\x9F\x98\x80"));
    assert(firstChar(QString(QChar(0xD83D))) == QString(QChar(0xD83D))); // a lone high surrogate: one unit
    // Not pinned: firstChar("") (never called with one) and a sharp s, which Qt 5 upper-cases to "SS" and Qt 4 does not.

    // initials: up to two, first and last word; "#" for a number or nothing.
    assert(initials(U("John Smith")) == U("JS"));
    assert(initials(U("John")) == U("J"));
    assert(initials(U("john smith")) == U("JS"));
    assert(initials(U("anna maria rossi")) == U("AR"));          // first and last, not the middle
    assert(initials(U("  John   Smith ")) == U("JS"));           // extra spaces
    assert(initials(U("\xC3\x9Cnal \xC3\x87" "elik")) == U("\xC3\x9C\xC3\x87")); // ÜÇ
    assert(initials(U("John 3rd")) == U("J"));                   // a last word that starts with a digit adds nothing
    assert(initials(U("John \xF0\x9F\x98\x80")) == U("J"));      // nor an emoji
    assert(initials(U("\xF0\x9F\x98\x80 Smith")) == U("\xF0\x9F\x98\x80S")); // an emoji first stays whole
    assert(initials(U("+39 333 1234567")) == U("#"));
    assert(initials(U("+")) == U("#"));
    assert(initials(U("")) == U("#"));
    assert(initials(U("   ")) == U("#"));
    assert(initials(U(" +39")) == U("+"));                       // apparent bug: only a leading '+' at once is "#"; a space before it gives "+"
    puts("colors_test: ok");
    return 0;
}

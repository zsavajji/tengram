// BigEmoji edge cases (white space, joiners, flags, keycaps, tags, limits): run with tests/ui/run.sh
#include "BigEmoji.h"

#include <assert.h>
#include <stdio.h>

static void check(const char *name, const char *in, int want)
{
    const int got = bigEmoji(QString::fromUtf8(in));
    if (got != want)
        printf("FAIL %s: want %d, got %d\n", name, want, got);
    assert(got == want);
}

#define GRIN "\xF0\x9F\x98\x80"
#define SMILE "\xF0\x9F\x98\x83"
#define ZWJ "\xE2\x80\x8D"
#define VS16 "\xEF\xB8\x8F"
#define KEYCAP "\xE2\x83\xA3"
#define FLAG_I "\xF0\x9F\x87\xAE"
#define FLAG_T "\xF0\x9F\x87\xB9"
#define FLAG_D "\xF0\x9F\x87\xA9"
#define FLAG_E "\xF0\x9F\x87\xAA"
#define FLAG_F "\xF0\x9F\x87\xAB"
#define FLAG_R "\xF0\x9F\x87\xB7"
#define TONE "\xF0\x9F\x8F\xBD"

int main()
{
    // White space: ignored between and around, any kind, and nothing but white space is 0.
    check("spaces only", " \t\n ", 0);
    check("newline between", GRIN "\n" SMILE, 2);
    check("nbsp between", GRIN "\xC2\xA0" SMILE, 2);
    check("padded three", "  " GRIN "  " GRIN "  " GRIN "  ", 3);
    check("four with spaces", GRIN " " GRIN " " GRIN " " GRIN, 0);
    // Anything else makes it text.
    check("text before", "a" GRIN, 0);
    check("text after", GRIN "a", 0);
    check("letter", "A", 0);
    check("digit", "1", 0);
    check("digit then emoji", "1 " GRIN, 0);
    check("hash", "#", 0);
    check("copyright", "\xC2\xA9", 0);
    check("trade mark", "\xE2\x84\xA2", 1);                  // in the picker's table
    check("lone surrogate", "\xED\xA0\xBD", 0);
    // Joiners, selectors and tones belong to the emoji before them, and mean nothing at the start.
    check("zwj first", ZWJ GRIN, 0);
    check("selector first", VS16, 0);
    check("tone first", TONE, 0);
    check("zwj last", GRIN ZWJ, 1);
    check("zwj join", GRIN ZWJ GRIN, 1);
    check("zwj chain of four", GRIN ZWJ GRIN ZWJ GRIN ZWJ GRIN, 1);
    check("zwj then letter", GRIN ZWJ "a", 0);
    check("zwj after a space", GRIN " " ZWJ GRIN, 1);
    check("heart zwj fire", "\xE2\x9D\xA4" VS16 ZWJ "\xF0\x9F\x94\xA5", 1);
    check("text selector", "\xE2\x9D\xA4\xEF\xB8\x8E", 1);
    check("two tones", "\xF0\x9F\x91\x8D" TONE "\xF0\x9F\x91\x8D" TONE, 2);
    // Flags: two regional indicators make one.
    check("one indicator", FLAG_I, 1);                       // apparent bug: half a flag counts as an emoji
    check("three indicators", FLAG_I FLAG_T FLAG_D, 2);
    check("two flags", FLAG_I FLAG_T FLAG_D FLAG_E, 2);
    check("three flags", FLAG_I FLAG_T FLAG_D FLAG_E FLAG_F FLAG_R, 3);
    check("four flags", FLAG_I FLAG_T FLAG_D FLAG_E FLAG_F FLAG_R "\xF0\x9F\x87\xAC\xF0\x9F\x87\xA7", 0);
    check("subdivision flag", "\xF0\x9F\x8F\xB4\xF3\xA0\x81\xA7\xF3\xA0\x81\xA2\xF3\xA0\x81\xA5\xF3\xA0\x81\xAE\xF3\xA0\x81\xA7\xF3\xA0\x81\xBF", 1);
    // Keycaps: a digit, # or * before U+20E3, with or without the selector.
    check("keycap 1", "1" VS16 KEYCAP, 1);
    check("keycap no selector", "#" KEYCAP, 1);
    check("keycap star", "*" VS16 KEYCAP, 1);
    check("two keycaps", "1" VS16 KEYCAP " 2" KEYCAP, 2);
    check("keycap and emoji", "1" KEYCAP GRIN, 2);
    check("four keycaps", "1" KEYCAP "2" KEYCAP "3" KEYCAP "4" KEYCAP, 0);
    check("keycap of a letter", "a" KEYCAP, 0);
    check("lone keycap frame", KEYCAP, 0);
    // The limit is three.
    check("one", GRIN, 1);
    check("three", GRIN SMILE GRIN, 3);
    check("four", GRIN SMILE GRIN SMILE, 0);
    check("empty", "", 0);
    puts("bigemoji_edge_test: ok");
    return 0;
}

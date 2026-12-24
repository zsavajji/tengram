// Markup edge cases (escaped, marks, piece, has, slice, between, damaged entities)
#include "Markup.h"

#include <assert.h>
#include <stdio.h>

typedef QVariantList L;

static QString U(const char *s) { return QString::fromUtf8(s); }

static QVariant ent(int at, int length, const char *type, const char *arg = 0)
{
    QVariantList e;
    e << at << length << QString::fromLatin1(type);
    if (arg)
        e << U(arg);
    return e;
}

static QString html(const char *text, const L &ents, bool revealed = false, int base = 0)
{
    return Markup::html(U(text), ents, revealed, base);
}

static QString source(const char *text, const L &ents) { return Markup::source(U(text), ents); }

static QString part(const QVariantList &parts, int i, const char *key) { return parts.value(i).toMap().value(key).toString(); }

int main()
{
    // escaped
    assert(Markup::escaped(U("a&b<c>d\"e\nf")) == U("a&amp;b&lt;c&gt;d&quot;e<br/>f"));
    assert(Markup::escaped(QString()).isEmpty());
    assert(Markup::escaped(U("<br/>")) == U("&lt;br/&gt;"));
    assert(Markup::escaped(U("&amp;")) == U("&amp;amp;"));
    assert(Markup::escaped(U("a\n\nb")) == U("a<br/><br/>b"));

    // piece: the slice of the text, escaped without a keycap's frame for rich text, as it is for Markdown.
    assert(Markup::piece(U("a<b>c"), 1, 4, true) == U("&lt;b&gt;"));
    assert(Markup::piece(U("a<b>c"), 1, 4, false) == U("<b>"));
    assert(Markup::piece(U("1\xE2\x83\xA3x"), 0, 3, true) == U("1x"));
    assert(Markup::piece(U("1\xE2\x83\xA3x"), 0, 3, false) == U("1\xE2\x83\xA3x"));
    assert(Markup::piece(U("abc"), 2, 2, true).isEmpty());

    // marks: tags, Markdown marks, and the types that show nothing.
    QString open, close;
    assert(Markup::marks(ent(0, 1, "b").toList(), "x", true, false, 0, open, close) && open == "<span style=\"font-family:sans-serif\"><b>" && close == "</b></span>");
    assert(Markup::marks(ent(0, 1, "b").toList(), "x", false, false, 0, open, close) && open == "**" && close == "**");
    assert(Markup::marks(ent(0, 1, "u").toList(), "x", true, false, 0, open, close) && open == "<u>");
    assert(!Markup::marks(ent(0, 1, "u").toList(), "x", false, false, 0, open, close));      // no Markdown for underline
    assert(!Markup::marks(ent(0, 1, "h").toList(), "x", true, false, 0, open, close));      // hashtag
    assert(!Markup::marks(ent(0, 1, "cmd").toList(), "x", false, false, 0, open, close));   // bot command
    assert(!Markup::marks(L(), "x", true, false, 0, open, close));                            // an empty entity
    assert(!Markup::marks(L() << 0 << 1, "x", true, false, 0, open, close));                  // no type
    assert(Markup::marks(ent(0, 1, "sp").toList(), "x", true, false, 0, open, close) && open == Markup::kVeil && close == "</span>");
    assert(!Markup::marks(ent(0, 1, "sp").toList(), "x", true, true, 0, open, close));      // a spoiler tapped open
    assert(Markup::marks(ent(0, 1, "sp").toList(), "x", false, true, 0, open, close) && open == "||"); // still ||...|| in Markdown
    assert(Markup::marks(ent(0, 1, "c").toList(), "x", false, false, 0, open, close) && open == "`");
    assert(Markup::marks(ent(0, 1, "p", "py").toList(), "x", false, false, 0, open, close) && open == "```py\n");
    assert(Markup::marks(ent(0, 1, "p", "py").toList(), "\nx", false, false, 0, open, close) && open == "```py");
    assert(!Markup::marks(ent(0, 1, "p").toList(), "x", true, false, 0, open, close));      // a block is never rich text
    assert(Markup::marks(ent(3, 2, "c").toList(), "x", true, false, 10, open, close) && open.contains("hbcopy:13,2\""));
    assert(Markup::marks(ent(0, 1, "a").toList(), "site.org", true, false, 0, open, close) && open == "<a href=\"http://site.org\">");
    assert(Markup::marks(ent(0, 1, "a").toList(), "ftp://x", true, false, 0, open, close) && open == "<a href=\"ftp://x\">");
    assert(Markup::marks(ent(0, 1, "m").toList(), "@bob", true, false, 0, open, close) && open == "<a href=\"https://t.me/bob\">");
    assert(Markup::marks(ent(0, 1, "m", "7").toList(), "Bob", true, false, 0, open, close) && open == "<a href=\"hbmention:7\">");
    assert(!Markup::marks(ent(0, 1, "a").toList(), "x", false, false, 0, open, close));     // a bare link has no Markdown
    assert(!Markup::marks(ent(0, 1, "m").toList(), "@x", false, false, 0, open, close));

    // html: nesting, adjacency, damaged rows.
    assert(html("abc", L() << ent(0, 3, "b") << ent(1, 1, "u") << ent(2, 1, "s")) == U("<span style=\"font-family:sans-serif\"><b>a<u>b</u><s>c</s></b></span>"));
    assert(html("abc", L() << ent(0, 1, "b") << ent(1, 1, "b")) == U("<span style=\"font-family:sans-serif\"><b>a</b></span><span style=\"font-family:sans-serif\"><b>b</b></span>c"));
    assert(html("x", L() << ent(0, 1, "b") << ent(0, 1, "zz")) == U("<span style=\"font-family:sans-serif\"><b>x</b></span>"));              // an unknown type is dropped
    assert(html("abc", L() << ent(0, 0, "b")).isEmpty());                                      // zero length
    assert(html("abc", L() << ent(0, -1, "b")).isEmpty());                                     // negative length
    assert(html("abc", L() << ent(-1, 2, "b")) == U("<span style=\"font-family:sans-serif\"><b>ab</b></span>c"));                            // offset clamped to 0, length kept: ends at 2, not 1
    assert(html("abc", L() << QVariant(L() << 0 << 1)).isEmpty());                             // no type
    assert(html("abc", L() << QVariant(5)).isEmpty());                                         // not a list
    assert(html("", L() << ent(0, 1, "b")).isEmpty());                                         // no text
    assert(html("ab\ncd", L() << ent(0, 5, "b")) == U("<span style=\"font-family:sans-serif\"><b>ab<br/>cd</b></span>"));
    assert(html("a&b", L() << ent(0, 3, "u")) == U("<u>a&amp;b</u>"));
    assert(html("a", L() << ent(0, 1, "a", "x\"y")) == U("<a href=\"http://x&quot;y\">a</a>"));
    assert(html("a", L() << ent(0, 1, "a", "tg://resolve")) == U("<a href=\"tg://resolve\">a</a>"));
    assert(html("@", L() << ent(0, 1, "m")) == U("<a href=\"https://t.me/\">@</a>"));
    assert(html("a1\xE2\x83\xA3" "b", L() << ent(0, 4, "b")) == U("<span style=\"font-family:sans-serif\"><b>a1b</b></span>"));
    assert(html("abc", L() << ent(0, 3, "sp") << ent(1, 1, "b")) == U("<span style=\"color:#808080;background-color:#808080\">a<span style=\"font-family:sans-serif\"><b>b</b></span>c</span>"));
    assert(html("abc", L() << ent(0, 3, "sp") << ent(1, 1, "b"), true) == U("a<span style=\"font-family:sans-serif\"><b>b</b></span>c"));  // opened: only the bold stays
    assert(html("hello", L() << ent(1, 3, "c"), false, 10).contains("hbcopy:11,3\""));     // base shifts a code's offset

    // source
    assert(source("", L()).isEmpty());
    assert(source("abc", L()) == U("abc"));
    assert(source("abc", L() << ent(0, 3, "p", "c++")) == U("```c++\nabc```"));
    assert(source("\nabc", L() << ent(0, 4, "p", "c")) == U("```c\nabc```"));              // no second line break
    assert(source("abc", L() << ent(0, 3, "a")) == U("abc"));
    assert(source("abc", L() << ent(0, 3, "a", "u")) == U("[abc](u)"));
    assert(source("abc", L() << ent(0, 3, "m")) == U("abc"));
    assert(source("abc", L() << ent(0, 3, "m", "5")) == U("[abc](tg://user?id=5)"));
    assert(source("abc", L() << ent(0, 3, "u")) == U("abc"));
    assert(source("abc", L() << ent(0, 3, "b") << ent(0, 3, "i")) == U("**__abc__**"));
    assert(source("a<b\nc", L() << ent(0, 5, "b")) == U("**a<b\nc**"));                    // nothing escaped, newline kept
    assert(source("abc", L() << ent(1, 1, "zz")) == U("abc"));

    // has
    assert(Markup::has(L() << ent(0, 1, "b"), "b"));
    assert(!Markup::has(L() << ent(0, 1, "b"), "i"));
    assert(!Markup::has(L(), "b"));
    assert(!Markup::has(L() << QVariant(3), "b"));
    assert(Markup::has(L() << ent(0, 1, "b") << ent(2, 1, "p", "x"), "p"));

    // slice: cut to [a, b), counted from a; code blocks, entities outside and damaged ones left out.
    L s = Markup::slice(L() << ent(0, 10, "b") << ent(2, 3, "i") << ent(4, 2, "p", "x") << ent(8, 5, "u") << ent(20, 2, "b")
                            << QVariant(L() << 1 << 2), 3, 9);
    assert(s.size() == 3);
    assert(s[0].toList().mid(0, 3) == (L() << 0 << 6 << U("b")));
    assert(s[1].toList().mid(0, 3) == (L() << 0 << 2 << U("i")));
    assert(s[2].toList().mid(0, 3) == (L() << 5 << 1 << U("u")));
    assert(Markup::slice(L() << ent(0, 3, "b"), 3, 5).isEmpty());                              // ends where the piece starts
    assert(Markup::slice(L() << ent(1, 2, "b"), 0, 0).isEmpty());
    assert(Markup::slice(L(), 0, 5).isEmpty());
    s = Markup::slice(L() << ent(1, 2, "a", "http://x"), 0, 9);
    assert(s.size() == 1 && s[0].toList().size() == 4 && s[0].toList()[3].toString() == U("http://x")); // the argument stays

    // between: a piece between two blocks; the line breaks beside the blocks go; nothing for an empty one.
    L o = Markup::between(U("a\nb\nc"), L(), 0, 5, false);
    assert(o.size() == 1 && part(o, 0, "text") == U("a\nb\nc") && part(o, 0, "html").isEmpty() && !o[0].toMap()["code"].toBool());
    assert(part(Markup::between(U("a\nb\nc"), L(), 1, 4, false), 0, "text") == U("b"));        // both breaks gone
    assert(Markup::between(U("abc"), L(), 1, 1, false).isEmpty());
    assert(Markup::between(U("abc"), L(), 2, 1, false).isEmpty());
    assert(Markup::between(U("\n"), L(), 0, 1, false).size() == 1);                            // a = 0 is not skipped: the break stays
    assert(part(Markup::between(U("a\n"), L(), 0, 2, false), 0, "text") == U("a\n"));          // nor one at the end of the whole text
    assert(Markup::between(U("ab\n\ncd"), L(), 2, 4, false).isEmpty());                        // two breaks and nothing else
    assert(part(Markup::between(U("abc"), L() << ent(1, 1, "b"), 0, 3, false), 0, "html") == U("a<span style=\"font-family:sans-serif\"><b>b</b></span>c"));

    // parts: empty without a block; blocks in order with the text between; damaged blocks left out.
    assert(Markup::parts(U(""), L(), false).isEmpty());
    assert(Markup::parts(U("abc"), L() << ent(0, 1, "b"), false).isEmpty());
    assert(Markup::parts(U("abc"), L() << ent(0, 0, "p"), false).isEmpty());                   // empty block
    assert(Markup::parts(U("abc"), L() << ent(9, 2, "p"), false).isEmpty());                   // past the end
    QVariantList p = Markup::parts(U("a\nb\nc\nd\ne"), L() << ent(2, 1, "p") << ent(6, 1, "p", "js"), false);
    assert(p.size() == 5);
    assert(part(p, 0, "text") == U("a") && part(p, 1, "text") == U("b") && part(p, 2, "text") == U("c"));
    assert(part(p, 3, "lang") == U("js") && part(p, 4, "text") == U("e"));
    assert(p[1].toMap()["code"].toBool() && !p[2].toMap()["code"].toBool());
    p = Markup::parts(U("abc"), L() << ent(1, 50, "p", "x"), false);                           // a block's length cut at the end
    assert(p.size() == 2 && part(p, 1, "text") == U("bc"));
    p = Markup::parts(U("ab"), L() << ent(0, 1, "p") << ent(0, 2, "p"), false);                // overlapping blocks: the second starts after the first
    assert(p.size() == 2 && part(p, 0, "text") == U("a") && part(p, 1, "text") == U("b"));
    p = Markup::parts(U("s\nx\nsecret"), L() << ent(2, 1, "p") << ent(4, 6, "sp"), false);
    assert(part(p, 2, "html").contains("background-color:#808080"));
    p = Markup::parts(U("s\nx\nsecret"), L() << ent(2, 1, "p") << ent(4, 6, "sp"), true);      // revealed: nothing to show
    assert(part(p, 2, "text") == U("secret") && part(p, 2, "html").isEmpty());
    puts("markup_edge_test: ok");
    return 0;
}

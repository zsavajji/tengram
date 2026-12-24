#ifndef MARKUP_H
#define MARKUP_H

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

#include <climits>

// Telegram's formatting of a text (extra.ent: [offset, length, type(, argument)] in UTF-16 units; sorted, nested or apart, never
// crossing) as rich text (html), as Markdown for editing (source), and cut at its code blocks (parts). Only QtCore.
namespace Markup {

// What covers a spoiler: grey on grey, until a tap reads the row again uncovered (MessageModel::unspoil). Not a link of ours: its tap never came.
const char *const kVeil = "<span style=\"color:#808080;background-color:#808080\">";

inline QString escaped(QString s)
{
    s.replace('&', "&amp;").replace('<', "&lt;").replace('>', "&gt;").replace('"', "&quot;");
    return s.replace('\n', "<br/>");
}

inline QString markdownMark(const QString &type)
{
    return type == "b" ? "**" : type == "i" ? "__" : type == "s" ? "~~" : type == "sp" ? "||"
           : type == "c" ? "`" : type == "p" ? "```" : "";
}

// Wrap the selection one line at a time, keeping edge spaces and blank lines outside the marks.
// Monospace uses one Telegram inline code span, which can include line breaks.
inline QString marked(const QString &selection, const QString &type)
{
    const QString mark = markdownMark(type);
    QStringList lines = type == "c" ? QStringList(selection) : selection.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        QString &line = lines[i];
        const QString core = line.trimmed();
        if (!core.isEmpty())
            line.replace(line.indexOf(core), core.size(), mark + core + mark);
    }
    return lines.join("\n");
}

// What opens and closes entity `e` around `covered`: tags (rich) or Markdown marks. False for a type that shows nothing (hashtag,
// quote, e-mail or phone number, which the Label links itself; in Markdown also underline, a bare link and a bot command; in rich
// text a spoiler tapped open). `base` is where the rendered text starts in the row's whole text (see parts).
inline bool marks(const QVariantList &e, const QString &covered, bool rich, bool revealed, int base, QString &open,
                  QString &close)
{
    const QString type = e.value(2).toString();
    const QString arg = e.value(3).toString();
    if (!rich) {
        const QString mark = markdownMark(type);
        if (!mark.isEmpty()) {
            open = close = mark;
            // As TDLib's getMarkdownText: the language, then the code from a line of its own.
            if (type == "p")
                open += arg + (covered.startsWith('\n') ? "" : "\n");
        } else if ((type == "a" || type == "m") && !arg.isEmpty()) {
            open = "[";
            close = "](" + (type == "m" ? "tg://user?id=" + arg : arg) + ")";
        } else {
            return false;
        }
        return true;
    }
    const char *tag = type == "b" ? "b" : type == "i" ? "i" : type == "u" ? "u" : type == "s" ? "s" : 0;
    QString href;
    if (tag) {
        open = QString("<%1>").arg(QString::fromLatin1(tag));
        close = QString("</%1>").arg(QString::fromLatin1(tag));
        // In the body's fonts (ChatPane's emoji style) a Label draws an <i> upright once anything follows it, the time's blanks too, and a <b>
        // smeared and too wide; a span of sans-serif gets the real faces, any list with HBEmoji in it doesn't. Measured by width, ../hyperberry/debug/italic.
        // ponytail: an emoji inside either is the phone's own, not ours; close the span around emoji if that shows.
        if (type == "i" || type == "b") {
            open.prepend("<span style=\"font-family:sans-serif\">");
            close += "</span>";
        }
        return true;
    } else if (type == "c") {
        // The phone's own monospace fonts by name, bare, as the body's "sans-serif, HBEmoji": a <tt> is drawn in the body's font and a quoted
        // name fails. DejaVu Sans Mono is wider and taller, so it goes smaller in a span of its own: a size the Label can't read costs the
        // size alone. A link of ours inside makes a tap copy the code (MessageCard::onLink). A code block (p) never comes here.
        open = "<span style=\"font-family:DejaVu Sans Mono, Andale Mono, monospace\"><span style=\"font-size:85%\">"
               "<a href=\"hbcopy:" + QString::number(base + e.value(0).toInt()) + "," + QString::number(e.value(1).toInt())
               + "\" style=\"text-decoration:none\">";
        close = "</a></span></span>";
        return true;
    } else if (type == "sp") {
        if (revealed)
            return false;
        open = QString::fromLatin1(kVeil);
        close = "</span>";
        return true;
    } else if (type == "a") {
        // The link's address, else the text itself: Telegram also links "example.com", which the Label alone would not.
        href = arg.isEmpty() ? covered : arg;
        if (!href.contains("://"))
            href.prepend("http://");
    } else if (type == "m") {
        // By id: the person's page (MessageCard::onLink). "@name": Telegram's link, which Invites opens.
        href = arg.isEmpty() ? "https://t.me/" + covered.mid(1) : "hbmention:" + arg;
    } else if (type == "cmd") {
        // A bot command ("/start", "/help@bot"): a tap sends it (MessageCard::onLink).
        href = "hbcmd:" + covered;
    } else {
        return false;
    }
    open = "<a href=\"" + escaped(href) + "\">";
    close = "</a>";
    return true;
}

// text[from, to) as it goes out: escaped, and for rich text without U+20E3 (a keycap's frame, which the Label's plain text drops).
inline QString piece(const QString &text, int from, int to, bool rich)
{
    const QString s = text.mid(from, to - from);
    return rich ? escaped(s).remove(QChar(0x20E3)) : s;
}

// Rich: "" when none of the entities shows (the Label then takes the plain text).
inline QString render(const QString &text, const QVariantList &ents, bool rich, bool revealed, int base)
{
    QString out;
    QList<int> ends;    // where each open entity closes, the innermost last
    QStringList closes; // and with what
    int pos = 0, next = 0;
    bool any = false;
    while (next < ents.size() || !ends.isEmpty()) {
        const QVariantList e = next < ents.size() ? ents.at(next).toList() : QVariantList();
        const int opens = next < ents.size() ? qBound(pos, e.value(0).toInt(), text.size()) : INT_MAX;
        if (!ends.isEmpty() && ends.last() <= opens) {
            out += piece(text, pos, ends.last(), rich) + closes.takeLast();
            pos = ends.takeLast();
            continue;
        }
        ++next;
        // An entity ends inside the one that holds it: Telegram's never cross, and a damaged row's must not either.
        const int end = qMin(opens + qMin(e.value(1).toInt(), text.size()), ends.isEmpty() ? text.size() : ends.last());
        QString open, close;
        if (end <= opens || !marks(e, text.mid(opens, end - opens), rich, revealed, base, open, close))
            continue;
        any = true;
        out += piece(text, pos, opens, rich) + open;
        pos = opens;
        ends << end;
        closes << close;
    }
    out += piece(text, pos, text.size(), rich);
    return any || !rich ? out : QString();
}

inline QString html(const QString &text, const QVariantList &ents, bool revealed = false, int base = 0)
{
    return ents.isEmpty() ? QString() : render(text, ents, true, revealed, base);
}

inline QString source(const QString &text, const QVariantList &ents)
{
    return render(text, ents, false, false, 0);
}

inline bool has(const QVariantList &ents, const char *type)
{
    foreach (const QVariant &v, ents) {
        if (v.toList().value(2).toString() == QLatin1String(type))
            return true;
    }
    return false;
}

inline QVariantList slice(const QVariantList &ents, int a, int b)
{
    QVariantList out;
    foreach (const QVariant &v, ents) {
        QVariantList e = v.toList();
        if (e.size() < 3 || e.at(2).toString() == "p")
            continue;
        const int from = qMax(e.at(0).toInt(), a);
        const int to = qMin(e.at(0).toInt() + qMin(e.at(1).toInt(), b), b);
        if (to <= from)
            continue;
        e[0] = from - a;
        e[1] = to - from;
        out << QVariant(e);
    }
    return out;
}

// text[a, b), the text between two code blocks, as {code: false, text, html} ("" html without formatting). The line break that set it
// apart from a block goes. Nothing for an empty one.
inline QVariantList between(const QString &text, const QVariantList &ents, int a, int b, bool revealed)
{
    if (a > 0 && a < b && text.at(a) == '\n')
        ++a;
    if (b < text.size() && b > a && text.at(b - 1) == '\n')
        --b;
    QVariantList out;
    if (b > a) {
        QVariantMap part;
        part["code"] = false;
        part["text"] = text.mid(a, b - a);
        part["html"] = html(text.mid(a, b - a), slice(ents, a, b), revealed, a);
        out << QVariant(part);
    }
    return out;
}

// The text cut at its code blocks: each block {code: true, text, lang} and the text around them from between(). Empty when it has
// no block: then the whole text is html()'s.
inline QVariantList parts(const QString &text, const QVariantList &ents, bool revealed)
{
    QVariantList out;
    int pos = 0;
    foreach (const QVariant &v, ents) {
        const QVariantList e = v.toList();
        const int from = qBound(pos, e.value(0).toInt(), text.size());
        const int to = qMin(from + qMin(e.value(1).toInt(), text.size()), text.size());
        if (e.value(2).toString() != "p" || to <= from)
            continue;
        out += between(text, ents, pos, from, revealed);
        QVariantMap block;
        block["code"] = true;
        block["text"] = text.mid(from, to - from);
        block["lang"] = e.value(3).toString();
        out << QVariant(block);
        pos = to;
    }
    if (!out.isEmpty())
        out += between(text, ents, pos, text.size(), revealed);
    return out;
}

} // namespace Markup

#endif

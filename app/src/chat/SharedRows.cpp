#include "chat/SharedRows.h"

#include <QUrl>
#include <QVariantList>

// A scheme is "://", or the two that have none: mailto: and tg:.
static QString withScheme(const QString &url)
{
    if (url.contains("://") || url.startsWith("mailto:") || url.startsWith("tg:"))
        return url;
    return "http://" + url;
}

static void add(QStringList &out, const QString &url)
{
    const QString link = withScheme(url.trimmed());
    if (link != "http://" && !out.contains(link))
        out << link;
}

QStringList SharedRows::links(const QString &text, const QVariantMap &extra)
{
    QStringList out;
    const QVariant ent = extra.value("ent");
    if (ent.type() == QVariant::List) {
        foreach (const QVariant &v, ent.toList()) {
            if (v.type() != QVariant::List)
                continue;
            const QVariantList e = v.toList();
            if (e.size() < 3 || e.at(2).toString() != "a")
                continue;
            const int offset = e.at(0).toInt(), length = e.at(1).toInt();
            if (offset < 0 || length <= 0 || offset + length > text.size())
                continue;
            const QString argument = e.size() > 3 ? e.at(3).toString() : QString();
            add(out, argument.isEmpty() ? text.mid(offset, length) : argument);
        }
    }
    if (out.isEmpty())
        add(out, extra.value("url").toString());
    return out;
}

QString SharedRows::host(const QString &url)
{
    const QUrl parsed(url);
    QString host = parsed.scheme().startsWith("http") ? parsed.host() : QString();
    if (host.startsWith("www."))
        host = host.mid(4);
    return host.isEmpty() ? url : host;
}

QStringList SharedRows::withHead(const QStringList &order, const QStringList &page)
{
    QStringList out = order;
    int at = 0;
    foreach (const QString &id, page) {
        const int i = out.indexOf(id);
        if (i >= 0)
            at = i + 1;
        else
            out.insert(at++, id);
    }
    return out;
}

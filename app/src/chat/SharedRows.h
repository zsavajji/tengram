#ifndef SHAREDROWS_H
#define SHAREDROWS_H

#include <QString>
#include <QStringList>
#include <QVariantMap>

// What the shared media's Links tab needs from a message row. Qt core only, so a host test runs it.
namespace SharedRows {
// The links of a message in the text's order, each once: the link entities ("a") of extra.ent, one with no argument being the text it
// covers; extra.url, the link preview's, when the entities give none. A link with no scheme gets "http://". text is what the entities
// are of: a document's or an audio file's caption (extra.caption), not its name.
QStringList links(const QString &text, const QVariantMap &extra);

// A web link's host without "www.", for a row with no title of its own: "github.com" for "https://www.github.com/x"; the link
// itself for any other (tg:, mailto:) and when it has none.
QString host(const QString &url);
}

#endif

#ifndef MESSAGEKINDS_H
#define MESSAGEKINDS_H

#include <QLocale>
#include <QString>
#include <QVariantMap>

namespace MessageKinds {
// The `extra` column's JSON as a map: empty for "" (NULL) or a damaged one.
QVariantMap parse(const QString &json);

// Words a message of messages.kind `kind`. chat, text, extra (parse()'s map), out and sender (name, "" when none) are the row's; time is
// the message's time as the model words it. Sets label (the card's grey line) and shown (the text under it) for kinds 7, 9 to 12
// and 14, and leaves them for the others (shown starts as text). A location (9) also puts lat, lon and place in data, for
// MapChooser; a live one has the label "Live location" until MessageModel::data() words it. live, liveUntil, liveAt, liveAlert and
// liveOn are set for every kind. A contact (10): no label, empty shown; data gets vcard and contactInfo (the first number, "N
// contacts"). A poll (11) keeps the question as shown; its label says whether one or several options can be chosen; data gets
// Polls::fill's keys. poll, linkTitle, linkDesc, linkUrl are set for every kind, so QML never reads undefined. Returns true for a
// service line (kinds 6 and 13): shown is the whole line and label is unused.
bool fill(int kind, const QString &chat, const QString &text,
          const QVariantMap &extra, bool out, const QString &sender, const QString &time,
          const QLocale &locale, QVariantMap &data, QString &label, QString &shown);
}

#endif

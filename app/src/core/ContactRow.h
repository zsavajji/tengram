#ifndef CONTACTROW_H
#define CONTACTROW_H

#include <QRegExp>
#include <QString>

// What a tapped row of ours on a contact's page sends (engine/contact_rows.cpp): "TEL:" and the number as it is saved, and on a
// second line X-TENGRAM-CALL:audio or video for a row that calls. Nothing else is taken: a contact file (BEGIN:VCARD…) that
// somebody sent must never place a call.
struct ContactRow
{
    QString phone; // empty when the data isn't a row's
    QString call;  // "audio", "video" or ""

    explicit ContactRow(const QString &data)
    {
        QRegExp row("TEL:([^\\n]*[0-9][^\\n]*)(?:\\nX-TENGRAM-CALL:(audio|video))?");
        if (!row.exactMatch(data))
            return;
        phone = row.cap(1).trimmed();
        call = row.cap(2);
    }
};

#endif

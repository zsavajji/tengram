#include "chat/Pins.h"

#include "media/MediaData.h"

#include <QCoreApplication>
#include <QVariantMap>

QString Pins::summary(int kind, const QString &text)
{
    QString line = text.trimmed().section('\n', 0, 0).trimmed();
    if (line.isEmpty())
        line = kind == 3 ? QCoreApplication::translate("Pins", "Voice message") : MediaData::kindName(kind);
    if (line.isEmpty())
        line = QCoreApplication::translate("MessageKinds", "Message"); // never "": that means not here
    if (line.size() > 60) {
        int n = 59;
        if (line.at(n - 1).unicode() >= 0xD800 && line.at(n - 1).unicode() < 0xDC00)
            --n; // not between the halves of an emoji
        line = line.left(n) + QString::fromUtf8("…");
    }
    return line;
}

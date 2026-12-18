#ifndef PINS_H
#define PINS_H

#include <QString>
#include <QStringList>
#include <QVariantList>

// A chat's pinned messages: Telegram's list comes from the engine (chat.pins); their previews are read by MessageModel::askPins.
namespace Pins {
// The first line of the text cut to about 60 characters, else the kind's name (Photo, Voice message, ...), else "Message".
QString summary(int kind, const QString &text);
}

#endif

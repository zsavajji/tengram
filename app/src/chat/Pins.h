#ifndef PINS_H
#define PINS_H

#include <QString>
#include <QStringList>
#include <QVariantList>

// A chat's pinned messages: Telegram's list comes from the engine (chat.pins); previews are read from MessageModel's "chats" connection.
namespace Pins {
// In the order of `ids`, each {id, preview}: preview is summary(), "" when chats.db doesn't hold the message.
QVariantList previews(const QString &chat, const QStringList &ids);

// The first line of the text cut to about 60 characters, else the kind's name (Photo, Voice message, ...), else "Message".
QString summary(int kind, const QString &text);
}

#endif

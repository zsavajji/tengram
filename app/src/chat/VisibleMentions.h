#ifndef VISIBLEMENTIONS_H
#define VISIBLEMENTIONS_H

#include <QHash>
#include <QStringList>

namespace VisibleMentions {

// Cascades gives only the lowest visible row. Count the measured cards above it, including
// dividers, until the viewport is full. At the top of history the last row is visible too.
// The list also prepares offscreen cards, so a card being created alone cannot mark it read.
template <typename Entries, typename Messages>
QStringList find(const Entries &entries, const Messages &messages, int first, float height, bool atEnd,
                 const QHash<QString, float> &heights)
{
    QStringList ids;
    if (first < 0 || height <= 0)
        return ids;
    for (int i = first; i < entries.size() && (height > 0 || atEnd); ++i) {
        const auto &entry = entries.at(i);
        if (entry.members.isEmpty()) {
            if (entry.msg >= 0 && messages.at(entry.msg).unreadMention)
                ids << messages.at(entry.msg).id;
        } else {
            foreach (int member, entry.members) {
                if (messages.at(member).unreadMention)
                    ids << messages.at(member).id;
            }
        }
        const float row = heights.value(entry.key);
        if (!atEnd && row <= 0)
            break;
        height -= row;
    }
    return ids;
}

} // namespace VisibleMentions

#endif

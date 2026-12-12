#ifndef PINMOVE_H
#define PINMOVE_H

#include <QList>

// The rule for dragging a chat in the chat list's pinned group (ChatListModel::movePinned), apart from Cascades so a host test runs it.
namespace PinMove {
// pinned: the `pinned` flag of each row of one group, top first. A row moves only to another place of a group whose every row is
// pinned: the pinned group, never the others and never between groups.
inline bool allowed(const QList<bool> &pinned, int from, int to)
{
    if (from == to || from < 0 || to < 0 || from >= pinned.size() || to >= pinned.size())
        return false;
    foreach (bool p, pinned) {
        if (!p)
            return false;
    }
    return true;
}
}

#endif

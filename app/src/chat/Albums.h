#ifndef ALBUMS_H
#define ALBUMS_H

#include <string>
#include <vector>

// Which shown messages are one album: Telegram's own, by the album id the engine keeps (extra.album). Plain C++ and no Qt.
namespace Albums {
struct Row
{
    int kind;           // messages.kind
    bool deleted;
    bool spoiler;       // under its cover: never in an album
    std::string album;  // Telegram's album id, "" for none
};
struct Run
{
    int start; // index of its first row in the rows given
    int count;
};
// Runs of 2 or more consecutive rows (shown messages, oldest first) of one album id that are all pictures (kind 1 or 2) or all
// files (kind 4 or 8), not deleted, not under a spoiler. Anything else breaks the run. Oldest first, no overlap.
std::vector<Run> find(const std::vector<Row> &rows);
}

#endif

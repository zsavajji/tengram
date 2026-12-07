#ifndef POLLS_H
#define POLLS_H

#include <QVariantList>
#include <QVariantMap>

namespace Polls {
// Sets in data from the poll row's extra: max (0 any number, 1 one), mine (our chosen option indices), voted (how many voted),
// pollClosed, pollFixed, options ({name, count, voters}; voters "": the polls are anonymous here) and votesText, the long-press
// menu's View votes ("Yes (2)", one option a line).
void fill(const QVariantMap &extra, QVariantMap &data);
}

#endif

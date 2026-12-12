// PinMove::allowed: where a chat may be dragged in the chat list's pinned group
#include "PinMove.h"

#include <assert.h>
#include <stdio.h>

static QList<bool> flags(const char *s)
{
    QList<bool> out;
    for (; *s; ++s)
        out << (*s == 'p');
    return out;
}

int main()
{
    assert(PinMove::allowed(flags("ppp"), 0, 2));
    assert(PinMove::allowed(flags("ppp"), 2, 1));
    assert(!PinMove::allowed(flags("ppp"), 1, 1));   // nothing to move
    assert(!PinMove::allowed(flags("ppp"), 0, 3));   // past the end
    assert(!PinMove::allowed(flags("ppp"), -1, 1));
    assert(!PinMove::allowed(flags("ppx"), 0, 1));   // a group that is not all pinned
    assert(!PinMove::allowed(flags("xxx"), 0, 1));
    assert(!PinMove::allowed(QList<bool>(), 0, 0));
    puts("pinmove_test: ok");
    return 0;
}

// Pins::summary (the pins' rows are read by MessageReader: messagereader_test)
// uses: Pins.cpp
// MediaData::kindName (MediaData.cpp includes bb/cascades/Image) is stubbed here, so the kind names below are the stub's.
#include "Pins.h"

#include "MediaData.h"

#include <assert.h>
#include <stdio.h>

QString MediaData::kindName(int kind)
{
    return kind == 1 ? "Photo" : kind == 4 ? "Document" : QString();
}

static QString U(const char *s) { return QString::fromUtf8(s); }

int main()
{
    // summary: the first line of the text, trimmed.
    assert(Pins::summary(0, U("hello")) == U("hello"));
    assert(Pins::summary(0, U("  hi  \nsecond line")) == U("hi"));
    assert(Pins::summary(0, U("\n\n  hi\nsecond")) == U("hi"));       // leading blank lines are trimmed away first
    assert(Pins::summary(0, U("a\r\nb")) == U("a"));                  // the \r is trimmed
    assert(Pins::summary(1, U("caption")) == U("caption"));           // the text wins over the kind
    // Without text: the kind's name, the voice message, else "Message".
    assert(Pins::summary(1, U("")) == U("Photo"));
    assert(Pins::summary(1, U("  \n ")) == U("Photo"));
    assert(Pins::summary(4, U("")) == U("Document"));
    assert(Pins::summary(3, U("")) == U("Voice message"));
    assert(Pins::summary(0, U("")) == U("Message"));
    assert(Pins::summary(99, U("")) == U("Message"));
    assert(Pins::summary(-1, U("")) == U("Message"));
    // Cut at 60: up to 60 stays, longer is 59 characters and an ellipsis.
    const QString a60(60, 'a'), a61(61, 'a');
    assert(Pins::summary(0, a60) == a60);
    assert(Pins::summary(0, a61) == QString(59, 'a') + U("\xE2\x80\xA6"));
    assert(Pins::summary(0, a61).size() == 60);
    // Not between the halves of an emoji: the 59th unit being a high surrogate, the cut is one earlier.
    const QString emoji = U("\xF0\x9F\x98\x80");
    assert(Pins::summary(0, QString(58, 'a') + emoji + U("bbb")) == QString(58, 'a') + U("\xE2\x80\xA6"));
    assert(Pins::summary(0, QString(57, 'a') + emoji + U("bbbb")) == QString(57, 'a') + emoji + U("\xE2\x80\xA6"));
    assert(Pins::summary(0, QString(59, 'a') + emoji) == QString(59, 'a') + U("\xE2\x80\xA6"));
    // The cut is of the first line only.
    assert(Pins::summary(0, a61 + U("\nb")) == QString(59, 'a') + U("\xE2\x80\xA6"));

    puts("pins_test: ok");
    return 0;
}

// ContactRow: only what our own rows in the phone's Contacts send is a number, and only their call line is a call.
#include "ContactRow.h"

#include <assert.h>
#include <stdio.h>

int main()
{
    ContactRow chat("TEL:+39 333 123-4567");
    assert(chat.phone == "+39 333 123-4567" && chat.call.isEmpty());
    ContactRow audio("TEL:333 1234567\nX-TENGRAM-CALL:audio");
    assert(audio.phone == "333 1234567" && audio.call == "audio");
    assert(ContactRow("TEL:06 1\nX-TENGRAM-CALL:video").call == "video");

    const char *others[] = { "", "TEL:", "TEL:abc", "333 1234567", "TEL:1\nX-TENGRAM-CALL:", "TEL:1\nX-TENGRAM-CALL:audiox", "TEL:1\nTEL:2",
                             "BEGIN:VCARD\nTEL:1\nX-TENGRAM-CALL:audio\nEND:VCARD", "BEGIN:VCARD\r\nTEL:1\r\nEND:VCARD",
                             "NOTE:x\nTEL:1\nX-TENGRAM-CALL:audio", "TEL:1\nX-TENGRAM-CALL:audio\nX-TENGRAM-CALL:video" };
    for (unsigned i = 0; i < sizeof others / sizeof *others; ++i) {
        const ContactRow none(others[i]);
        assert(none.phone.isEmpty() && none.call.isEmpty());
    }
    puts("contactrow_test: ok");
    return 0;
}

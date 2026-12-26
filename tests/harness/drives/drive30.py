"""Our rows on a contact's page in the phone's Contacts (contact_rows.cpp): the PPS object, the numbers without the rows, and contact.lookup.
In the fake a number with 999 is nobody's at an import; +39 999 111 has joined since; +39 333 1234567 and +39 06 1234567 can be looked up."""
from harness import *
import stat

ROOTDIR = os.path.join(HERE, "phone")
OBJECT = ROOTDIR + "/pps/services/contactrows/com.zsavajji.tengram"
LIST = ROOTDIR + "/var/contact-rows/numbers/com.zsavajji.tengram"
ENV = {"TG_ROWS_ROOT": ROOTDIR}


def wait(what):
    end = time.time() + 5
    while not what():
        assert time.time() < end, "waited in vain"
        time.sleep(0.02)


def mode(path):
    return stat.S_IMODE(os.stat(path).st_mode)


def asked(e, since):
    """The numbers searched since then, and how many there are now."""
    all_ = [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if "searchUserByPhoneNumber" in l]
    return len(all_) - since, len(all_)


# before the login, and without the addon: no folder is made
e0 = Eng("0", data_dir("out"), extra=ENV)
try:
    for cmd in ("contact.lookup", "contacts.rows"):
        r, _ = e0.req(cmd, phone="+391")
        assert r["error"]["code"] == "unlinked", r
    e0.stop()
finally:
    e0.stop(check=False)
assert not os.path.exists(ROOTDIR)

e = Eng("1", data_dir("data"), ready=True, extra=ENV)
try:
    e.events(0.8)
    assert not os.path.exists(ROOTDIR) and "contact rows: cannot" not in e.logtext()

    # the addon is installed: contacts.rows (Sync contacts is off) shows the rows for everybody
    os.makedirs(os.path.dirname(OBJECT))
    os.makedirs(os.path.dirname(LIST))
    assert e.req("contacts.rows")[0]["ok"]
    text = open(OBJECT).read()
    assert text.startswith("rows:json:[") and text.endswith("]\n") and text.count("\n") == 1, text
    rows = json.loads(text[len("rows:json:"):])
    assert [(r["title"], r["under"], r["data"]) for r in rows] == [
        ("Tengram voice call", "call", "TEL:%n\nX-TENGRAM-CALL:audio"), ("Tengram video call", "call", "TEL:%n\nX-TENGRAM-CALL:video"),
        ("Tengram chat", "message", "TEL:%n")], rows
    folder = os.path.basename(os.path.realpath(HERE))
    for r in rows:
        assert (r["target"], r["hide"], r["icon"]) == ("com.zsavajji.tengram.contact", "com.zsavajji.tengram",
                                                       "/apps/" + folder + "/public/native/icon-90.png"), r
    assert mode(OBJECT) == 0o644 and not os.path.exists(LIST)

    # Sync contacts is on: a number with its country code that is nobody's gets no rows. One saved without the code, and one who joined since, keep them.
    r, _ = e.req("contacts.book", entries=[{"number": "+39 999 222", "name": "A"}, {"number": "0044 999 333", "name": "B"}, {"number": "999 444", "name": "C"},
                                           {"number": "+39 999 111", "name": "D"}, {"number": "+39 333 123 4567", "name": "E"}, {"number": "00", "name": "F"}])
    assert r["result"] == {"imported": 2}, r
    wait(lambda: os.path.exists(LIST) and open(LIST).read())
    assert open(LIST).read() == " +39999222 +44999333 ", open(LIST).read()
    assert mode(LIST) == 0o640
    # and off again
    assert e.req("contacts.rows")[0]["ok"]
    assert not os.path.exists(LIST) and os.path.exists(OBJECT)

    # contact.lookup: as saved; without a country code the account's own is tried
    _, n = asked(e, 0)
    e.cmd("me 1")  # our number is +39 0000000
    time.sleep(0.2)
    for phone, tries in (("+39 333 123-4567", 1), ("0039 333 1234567", 1), ("333 123 4567", 1), ("393331234567", 1), ("06 1234567", 2)):
        r, _ = e.req("contact.lookup", phone=phone)
        assert r["result"] == {"jid": "1", "name": "Anna"}, (phone, r)
        k, n = asked(e, n)
        assert k == tries, (phone, k)
    for phone, tries in (("+39 999 222", 1), ("999 222", 1), ("0 999 222", 2)):
        r, _ = e.req("contact.lookup", phone=phone)
        assert r["error"]["code"] == "not_on_telegram", (phone, r)
        k, n = asked(e, n)
        assert k == tries, (phone, k)
    for f in ({}, {"phone": ""}, {"phone": "+"}, {"phone": 39}):
        assert e.req("contact.lookup", **f)[0]["error"]["code"] == "bad_request", f
    e.cmd("me 2")  # our own number isn't known: no guess
    time.sleep(0.2)
    assert e.req("contact.lookup", phone="333 123 4567")[0]["error"]["code"] == "not_on_telegram"
    assert asked(e, n)[0] == 0
    e.cmd("afail searchUserByPhoneNumber 429 Too Many Requests: retry after 38")  # not taken for "nobody"
    time.sleep(0.2)
    r, _ = e.req("contact.lookup", phone="+39 333 1234567")
    assert r["error"]["code"] == "td" and "retry after 38" in r["error"]["message"], r

    # the logout takes the rows and the list away; the fake logs in again at once, which makes the object anew
    e.req("contacts.book", entries=[{"number": "+39 999 222", "name": "A"}])
    wait(lambda: os.path.exists(LIST))
    os.link(OBJECT, OBJECT + ".before")
    assert e.req("link.logout")[0]["ok"]
    wait(lambda: not os.path.exists(LIST) and os.path.exists(OBJECT) and not os.path.samefile(OBJECT, OBJECT + ".before"))
    e.stop()
finally:
    e.stop(check=False)
print("drive30: ok")

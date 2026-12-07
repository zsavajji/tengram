"""People pages (engine/pages.cpp): contact.info, channel.info, channel.discuss, group.info, contacts.list, senders.get, chat.clear,
chat.delete and channel.unfollow, with the `photo` events that follow the pages and the `people` rows. The people, groups and channels
are the fake's own (fake_people.cpp, ids 6000 to 6999; `pboot` announces them); a TDLib error of the next request of a kind is
`pfail`. group.participants and the rest of the group management are drive20b's."""
from harness import *

OK = lambda r: r["ok"] is True
def bad(r, code, part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r

def pc(e, line):
    """A command to the fake's people group; returns once it has run (its ack is in the engine's log)."""
    n = e.logtext().count("FAKE people ack")
    e.cmd(line)
    end = time.time() + 10
    while e.logtext().count("FAKE people ack") <= n:
        assert time.time() < end, line
        time.sleep(0.01)

def fail(e, req, code, message, nth=1):
    pc(e, "pfail %s %d %d %s" % (req, nth, code, message))

def photos(evs):
    return {x["jid"]: x["photo"] for x in evs if x.get("ev") == "photo"}

def ask(e, cmd, **f):
    """The reply and the events of the 0.5 s after it (the photos that were asked for)."""
    r, evs = e.req(cmd, **f)
    return r, evs + e.events(0.5)

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    pc(e, "pboot")
    e.events(0.8)
    CHAT = ["contact.info", "channel.info", "channel.discuss", "group.info", "senders.get", "chat.clear", "chat.delete", "channel.unfollow"]

    # ---- a request without a usable chat
    for cmd in CHAT:
        bad(e.req(cmd)[0], "bad_request", "chat")
        bad(e.req(cmd, chat=6001)[0], "bad_request", "chat")
        bad(e.req(cmd, chat="6x")[0], "bad_request", "chat")
        bad(e.req(cmd, chat="999999", **({"users": ["6001"]} if cmd == "senders.get" else {}))[0], "bad_chat", "no such chat")

    # ---- contact.info
    r, _ = e.req("contact.info", chat="6001")
    assert OK(r) and r["result"] == {"phone": "+391110001", "about": "Dora's bio", "blocked": False, "picture": "/files/dl6201",
                                     "groups": [{"jid": "-6100", "name": "Family"}, {"jid": "-1000000006200", "name": "Supergroup"}]}, r
    r, _ = e.req("contact.info", chat="6001")  # the picture is here now
    assert r["result"]["picture"] == "/files/dl6201", r
    r, _ = e.req("contact.info", chat="6002"); assert r["result"]["blocked"] is True and r["result"]["picture"] == "" and r["result"]["groups"], r
    r, _ = e.req("contact.info", chat="6009"); assert r["result"]["phone"] == "" and r["result"]["about"] == "Hidden number", r
    r, _ = e.req("contact.info", chat="6004"); assert r["result"]["about"] == "I am a bot", r
    r, _ = e.req("contact.info", chat="6003"); assert r["result"]["groups"] == [] and r["result"]["about"] == "cleo", r
    r, _ = e.req("contact.info", chat="123456789012345")  # Saved Messages: no groups in common asked
    assert OK(r) and r["result"]["groups"] == [] and r["result"]["about"] == "About me" and r["result"]["phone"] == "+390000000", r
    r, _ = e.req("contact.info", chat="6010"); assert OK(r) and r["result"]["picture"] == "", r            # the download fails
    r, _ = e.req("contact.info", chat="6012"); assert OK(r) and r["result"]["picture"] == "", r            # and one that never finishes
    r, _ = e.req("contact.info", chat="6011"); assert OK(r) and r["result"]["picture"] == "/files/big6211.jpg", r  # here already
    r, _ = e.req("contact.info", chat="-2000000006400"); assert OK(r) and r["result"]["about"] == "Dora's bio", r  # a secret chat
    for chat, part in (("6666", "User not found"), ("6667", "USER_FULL_INFO_FAILED"), ("6668", "GROUPS_FAILED")):
        bad(e.req("contact.info", chat=chat)[0], "td", part)
    for chat in ("-6100", "-1000000006200", "-1000000006300"):
        bad(e.req("contact.info", chat=chat)[0], "bad_chat", "not a chat with a person")
    e.events(0.4)

    # ---- channel.info
    r, _ = e.req("channel.info", chat="-1000000006300")
    assert OK(r) and r["result"] == {"followers": 12345, "description": "About News/Wire: live", "picture": "/files/dl6311"}, r
    r, _ = e.req("channel.info", chat="-1000000006301"); assert r["result"]["picture"] == "" and r["result"]["followers"] == 7, r
    bad(e.req("channel.info", chat="-1000000006303")[0], "td", "SUPERGROUP_FULL_FAILED")
    for chat in ("-6100", "6001", "-1000000006200"):
        bad(e.req("channel.info", chat=chat)[0], "bad_chat", "not a channel")

    # ---- channel.discuss
    r, _ = e.req("channel.discuss", chat="-1000000006300"); assert r["result"] == {"jid": "-1000000006200", "name": "Supergroup"}, r
    r, _ = e.req("channel.discuss", chat="-1000000006301"); assert r["result"] == {"jid": "", "name": ""}, r      # none
    r, _ = e.req("channel.discuss", chat="-1000000006302"); assert r["result"] == {"jid": "", "name": ""}, r      # its group is not known
    bad(e.req("channel.discuss", chat="-1000000006303")[0], "td", "SUPERGROUP_FULL_FAILED")
    bad(e.req("channel.discuss", chat="-6100")[0], "bad_chat", "not a channel")

    # ---- group.info: the members' photos are asked for after the reply, and come as `photo` events
    r, evs = ask(e, "group.info", chat="-6100")
    res = r["result"]
    assert OK(r) and res["subject"] == "Family" and res["description"] == "Family chat" and res["count"] == 8 and res["membersAdd"] is True, r
    assert res["picture"] == "/files/dl6301", r
    assert [(p["jid"], p["name"], p["admin"], p["me"]) for p in res["participants"]] == [
        ("123456789012345", "Ann B", True, True), ("6001", "Dora Dunn", True, False), ("6002", "bob Bell", False, False),
        ("6003", "Cleo Cruz", False, False), ("6012", "Jack", False, False)], r  # a member with no status is no admin; one with no id is left out
    assert all("photo" not in p for p in res["participants"])
    assert photos(evs) == {"6001": "/files/photo6101.jpg", "6012": "/files/photo6112.jpg"}, evs
    r, evs = ask(e, "group.info", chat="-6100")  # the photos are here: in the reply, nothing to ask
    assert {p["jid"]: p["photo"] for p in r["result"]["participants"] if "photo" in p} == {"6001": "/files/photo6101.jpg", "6012": "/files/photo6112.jpg"}, r
    assert not photos(evs)
    r, _ = ask(e, "group.info", chat="-1000000006200")  # a supergroup: its recent members, a chat among them left out
    assert [p["jid"] for p in r["result"]["participants"]] == ["6002", "6001", "6003", "123456789012345", "6012"], r
    assert r["result"]["count"] == 5000 and r["result"]["membersAdd"] is False and r["result"]["picture"] == "", r
    r, _ = ask(e, "group.info", chat="-1000000006201")  # one that lists no members: its administrators
    assert [p["jid"] for p in r["result"]["participants"]] == ["6002", "6001"], r
    r, _ = ask(e, "group.info", chat="-6104")  # a group with no title and no permissions
    assert r["result"]["subject"] == "" and r["result"]["membersAdd"] is False, r
    r, _ = ask(e, "group.info", chat="-1000000006206")  # more members than a call gives: 200 are listed, the count is TDLib's
    assert len(r["result"]["participants"]) == 200 and r["result"]["count"] == 202, r
    bad(e.req("group.info", chat="-6101")[0], "td", "BASIC_FULL_FAILED")
    bad(e.req("group.info", chat="-1000000006202")[0], "td", "SUPERGROUP_FULL_FAILED")
    bad(e.req("group.info", chat="-1000000006203")[0], "td", "CHAT_ADMIN_REQUIRED")
    for chat in ("6001", "-1000000006300"):
        bad(e.req("group.info", chat=chat)[0], "bad_chat", "not a group")

    # ---- contacts.list
    r, evs = ask(e, "contacts.list")
    assert [(p["jid"], p["name"]) for p in r["result"]] == [("6998", ""), ("6002", "bob Bell"), ("6003", "Cleo Cruz"), ("6001", "Dora Dunn"),
                                                          ("6006", "Eve"), ("6007", "eve"), ("6005", "Zed")], r
    assert photos(evs) == {"6005": "/files/photo6105.jpg", "6007": "/files/photo6107.jpg"}, evs
    r, evs = ask(e, "contacts.list")
    assert [p["jid"] for p in r["result"] if "photo" in p] == ["6001", "6007", "6005"] and not photos(evs), r
    fail(e, "getContacts", 500, "CONTACTS_FAILED")
    bad(e.req("contacts.list")[0], "td", "CONTACTS_FAILED")

    # ---- senders.get
    users = ["6001", "6002", "6003", "6005", "6006", "6007", "6998", "6001"]
    r, evs = ask(e, "senders.get", chat="-1000000006200", users=users)  # 6998 is not known: left out; 6001 twice: once
    assert OK(r) and sorted(r["result"]) == ["6001", "6002", "6003", "6005", "6006", "6007"], r
    assert [(u, r["result"][u]["color"], r["result"][u]["tag"]) for u in sorted(r["result"])] == [
        ("6001", 3, "Boss"), ("6002", 4, "admin"), ("6003", 5, ""), ("6005", 5, ""), ("6006", 5, ""), ("6007", 0, "")], r
    assert "photo" in r["result"]["6001"] and "photo" in r["result"]["6005"] and "photo" not in r["result"]["6002"], r
    fail(e, "getChatAdministrators", 403, "CHAT_ADMIN_REQUIRED")
    r, _ = ask(e, "senders.get", chat="-6100", users=["6001", "6002"])  # no tags then
    assert OK(r) and [r["result"][u]["tag"] for u in ("6001", "6002")] == ["", ""], r
    r, _ = ask(e, "senders.get", chat="-6100", users=["%d" % (6000 + i) for i in range(100)])  # the most: 100
    assert OK(r) and sorted(r["result"]) == ["6001", "6002", "6003", "6004", "6005", "6006", "6007", "6008", "6009", "6010", "6011", "6012"], r
    for bodies in ({}, {"users": "6001"}, {"users": []}, {"users": [6001]}, {"users": ["x"]}, {"users": [""]}, {"users": [None]},
                   {"users": ["%d" % (6000 + i) for i in range(101)]}):
        bad(e.req("senders.get", chat="-6100", **bodies)[0], "bad_request")
    for chat in ("6001", "-1000000006300"):
        bad(e.req("senders.get", chat=chat, users=["6001"])[0], "bad_chat", "not a group")

    # ---- chat.clear
    def rows(chat):
        return [r[0] for r in e.q("select id from messages where chat='%s' order by id" % chat)]
    assert rows("6001") and rows("-6100"), (rows("6001"), rows("-6100"))
    r, evs = ask(e, "chat.clear", chat="6001")
    assert OK(r) and rows("6001") == [], r
    assert [x for x in evs if x.get("ev") == "chats" and "6001" in x.get("jids", [])], evs
    r, _ = ask(e, "chat.clear", chat="-6100"); assert OK(r) and rows("-6100") == [], r
    r, _ = ask(e, "chat.clear", chat="-2000000006400"); assert OK(r), r      # an active secret chat: deleted for both
    r, _ = ask(e, "chat.clear", chat="-2000000006401"); assert OK(r), r      # a closed one, for us
    for chat in ("-1000000006204", "-1000000006300"):
        bad(e.req("chat.clear", chat=chat)[0], "cant_clear", "no clearing")
    fail(e, "deleteChatHistory", 400, "CLEAR_FAILED")
    bad(e.req("chat.clear", chat="6002")[0], "td", "CLEAR_FAILED")

    # ---- chat.delete: a person's, a secret chat's (active: deleteChat; closed: its history), a basic group's (leave, then its history),
    #      a supergroup's (leave only), and the TDLib errors of each step
    chats = lambda: sorted(r[0] for r in e.q("select jid from chats"))
    r, _ = ask(e, "chat.delete", chat="6003"); assert OK(r) and "6003" not in chats(), r
    r, _ = ask(e, "chat.delete", chat="-2000000006400"); assert OK(r) and "-2000000006400" not in chats(), r
    r, _ = ask(e, "chat.delete", chat="-2000000006401"); assert OK(r) and "-2000000006401" not in chats(), r
    r, _ = ask(e, "chat.delete", chat="-6103"); assert OK(r) and "-6103" not in chats(), r
    r, _ = ask(e, "chat.delete", chat="-1000000006205"); assert OK(r) and "-1000000006205" not in chats(), r
    r, _ = ask(e, "chat.delete", chat="-1000000006302"); assert OK(r) and "-1000000006302" not in chats(), r
    fail(e, "leaveChat", 403, "CHAT_LEAVE_FORBIDDEN")
    bad(e.req("chat.delete", chat="-6104")[0], "td", "CHAT_LEAVE_FORBIDDEN")
    fail(e, "deleteChatHistory", 400, "DELETE_FAILED")
    bad(e.req("chat.delete", chat="-6104")[0], "td", "DELETE_FAILED")
    fail(e, "deleteChatHistory", 400, "DELETE_FAILED")
    bad(e.req("chat.delete", chat="6005")[0], "td", "DELETE_FAILED")

    # ---- channel.unfollow
    r, _ = ask(e, "channel.unfollow", chat="-1000000006304"); assert OK(r) and "-1000000006304" not in chats(), r
    fail(e, "leaveChat", 400, "UNFOLLOW_FAILED")
    bad(e.req("channel.unfollow", chat="-1000000006301")[0], "td", "UNFOLLOW_FAILED")
    for chat in ("-6100", "6001", "-1000000006200"):
        bad(e.req("channel.unfollow", chat=chat)[0], "bad_chat", "not a channel")

    people = e.q("select user, color, photo from people order by user")
    assert ["6001", "3", "/files/photo6101.jpg"] in people and ["6002", "4", "NULL"] in people, people
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

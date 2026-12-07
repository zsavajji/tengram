"""Group management, links and search (engine/manage.cpp): contact.block, group.participants, group.create, poll.create, invite.info,
invite.accept, link.open, group.join, secret.start, chat.ttl, chat.export, chat.pinOrder, chat.readAll, search.chats, search.messages,
search.recentAdd and search.recentClear, and every request that is refused while the account is not logged in. The world is the
fake's own (fake_people.cpp, ids 6000 to 6999)."""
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
    r, evs = e.req(cmd, **f)
    return r, evs + e.events(0.5)

# ---- not logged in: everything is `unlinked`
UNLINKED = DATA = data_dir("unlinked")
u = Eng("u", UNLINKED)
try:
    for cmd, f in (("contacts.list", {}), ("group.create", {}), ("invite.info", {}), ("invite.accept", {}), ("link.open", {}), ("secret.start", {}),
                   ("chat.pinOrder", {}), ("search.chats", {}), ("search.messages", {}), ("search.recentClear", {}), ("chat.readAll", {}),
                   ("contact.info", {"chat": "1"}), ("contact.block", {"chat": "1"}), ("group.participants", {"chat": "1"}), ("poll.create", {"chat": "1"}),
                   ("group.join", {"chat": "1"}), ("chat.ttl", {"chat": "1"}), ("chat.export", {"chat": "1"}), ("search.recentAdd", {"chat": "1"}),
                   ("senders.get", {"chat": "1"}), ("chat.clear", {"chat": "1"}), ("chat.delete", {"chat": "1"}), ("channel.info", {"chat": "1"})):
        bad(u.req(cmd, **f)[0], "unlinked", "not logged in")
    u.stop()
finally:
    u.stop(check=False)

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    pc(e, "pboot")
    e.events(0.8)
    chats = lambda: sorted(r[0] for r in e.q("select jid from chats"))

    # ---- contact.block
    for f in ({}, {"chat": "6001"}, {"chat": "6001", "block": "true"}, {"chat": "6001", "block": 1}):
        bad(e.req("contact.block", **f)[0], "bad_request")
    bad(e.req("contact.block", chat="-6100", block=True)[0], "bad_chat", "not a chat with a person")
    bad(e.req("contact.block", chat="999999", block=True)[0], "bad_chat", "no such chat")
    r, _ = e.req("contact.block", chat="6001", block=True); assert OK(r), r
    assert e.req("contact.info", chat="6001")[0]["result"]["blocked"] is True
    r, _ = e.req("contact.block", chat="6001", block=False); assert OK(r), r
    assert e.req("contact.info", chat="6001")[0]["result"]["blocked"] is False
    r, _ = e.req("contact.block", chat="-2000000006400", block=True); assert OK(r), r  # a secret chat's person
    fail(e, "setMessageSenderBlockList", 400, "BLOCK_FAILED")
    bad(e.req("contact.block", chat="6003", block=True)[0], "td", "BLOCK_FAILED")
    e.events(0.4)

    # ---- group.participants
    G, SG, CH = "-6100", "-1000000006200", "-1000000006300"
    for f in ({"action": "add"}, {"jid": 6001, "action": "add"}, {"jid": "x", "action": "add"}, {"jid": "0", "action": "add"},
              {"jid": "-5", "action": "add"}, {"jid": "6001"}, {"jid": "6001", "action": "kick"}, {"jid": "6001", "action": 1}):
        bad(e.req("group.participants", chat=G, **f)[0], "bad_request")
    bad(e.req("group.participants", jid="6001", action="add")[0], "bad_request", "chat")
    for chat in ("6001", CH):
        bad(e.req("group.participants", chat=chat, jid="6001", action="add")[0], "bad_chat", "not a group")
    bad(e.req("group.participants", chat="999999", jid="6001", action="add")[0], "bad_chat", "no such chat")
    for chat in (G, SG):
        for action in ("add", "remove", "promote", "demote"):
            r, _ = e.req("group.participants", chat=chat, jid="6003", action=action); assert OK(r), (chat, action, r)
    bad(e.req("group.participants", chat=G, jid="6008", action="add")[0], "refused", "403")  # Telegram's list of who failed
    fail(e, "addChatMember", 403, "USER_PRIVACY_RESTRICTED")
    bad(e.req("group.participants", chat=G, jid="6003", action="add")[0], "refused", "403")
    fail(e, "addChatMember", 400, "USER_ALREADY_PARTICIPANT")
    bad(e.req("group.participants", chat=G, jid="6003", action="add")[0], "refused", "409")
    fail(e, "addChatMember", 400, "CHAT_ADMIN_REQUIRED")
    bad(e.req("group.participants", chat=G, jid="6003", action="add")[0], "td", "CHAT_ADMIN_REQUIRED")
    fail(e, "banChatMember", 400, "USER_PRIVACY_RESTRICTED")
    bad(e.req("group.participants", chat=SG, jid="6003", action="remove")[0], "refused", "403")
    fail(e, "setChatMemberStatus", 400, "USER_ALREADY_PARTICIPANT")
    bad(e.req("group.participants", chat=SG, jid="6003", action="promote")[0], "refused", "409")
    fail(e, "setChatMemberStatus", 400, "USER_NOT_PARTICIPANT")
    bad(e.req("group.participants", chat=SG, jid="6003", action="demote")[0], "td", "USER_NOT_PARTICIPANT")

    # ---- group.create
    for f in ({}, {"name": "x"}, {"participants": []}, {"name": 1, "participants": []}, {"name": "x", "participants": "6001"},
              {"name": "x", "participants": [6001]}, {"name": "x", "participants": ["z"]}, {"name": "x", "participants": ["0"]},
              {"name": "x", "participants": ["-4"]}, {"name": " \t\n", "participants": []}, {"name": "", "participants": ["6001"]}):
        bad(e.req("group.create", **f)[0], "bad_request")
    bad(e.req("group.create", name="a" * 129, participants=["6001"])[0], "name_too_long", "128")
    bad(e.req("group.create", name="é" * 129, participants=[])[0], "name_too_long", "128")
    r, evs = e.req("group.create", name="  Trip  ", participants=["6001", "6002"])
    assert OK(r) and r["result"] == {"jid": "-6900", "refused": 0}, r
    assert e.q("select name from chats where jid='-6900'") == [["Trip"]]  # the row was there before the reply
    r, _ = e.req("group.create", name="é" * 128, participants=["6008", "6003"])  # 128 characters of two bytes each
    assert OK(r) and r["result"] == {"jid": "-6901", "refused": 1}, r
    r, _ = e.req("group.create", name="\U0001F600 emoji", participants=[]); assert OK(r) and r["result"]["jid"] == "-6902", r
    fail(e, "createNewBasicGroupChat", 400, "USERS_TOO_FEW")
    bad(e.req("group.create", name="Few", participants=["6001"])[0], "td", "USERS_TOO_FEW")
    e.events(0.4)

    # ---- poll.create
    P = dict(question="Lunch?", options=["Pizza", "Pasta"])
    for f in ({"options": ["a", "b"]}, {"question": "", "options": ["a", "b"]}, {"question": "q"}, {"question": "q", "options": "ab"},
              {"question": "q", "options": ["a"]}, {"question": "q", "options": ["a", ""]}, {"question": "q", "options": ["a", 2]},
              {"question": "q", "options": ["o%d" % i for i in range(13)]}, dict(P, multiple="yes"), dict(P, topic=0), dict(P, thread="x"),
              dict(P, topic=2, thread="9")):
        bad(e.req("poll.create", chat=G, **f)[0], "bad_request")
    bad(e.req("poll.create", chat="999999", **P)[0], "bad_chat", "no such chat")
    r, _ = e.req("poll.create", chat=G, **P); assert OK(r) and r["result"]["id"] == "7000", r
    r, _ = e.req("poll.create", chat=G, multiple=True, question="Many?", options=["o%d" % i for i in range(12)]); assert OK(r), r
    r, _ = e.req("poll.create", chat=SG, topic=3, **P); assert OK(r), r
    r, _ = e.req("poll.create", chat=CH, thread="77", **P); assert OK(r), r
    r, _ = e.req("poll.create", chat="6004", multiple=False, **P); assert OK(r), r  # in a chat with a person: not anonymous
    e.events(0.4)

    # ---- invite.info and invite.accept
    for f in ({}, {"url": ""}, {"url": 1}):
        bad(e.req("invite.info", **f)[0], "bad_request", "url")
        bad(e.req("invite.accept", **{"code": f["url"]} if "url" in f else {})[0], "bad_request", "code")
    def info(link):
        return e.req("invite.info", url=link)[0]
    r = info("https://t.me/+member"); assert r["result"] == {"member": True, "jid": "-6100"}, r
    r = info("https://t.me/joinchat/newgroup"); assert r["result"] == {"member": False, "jid": "", "kind": "group", "code": "https://t.me/joinchat/newgroup", "name": "Invited group", "count": 7}, r
    r = info("https://t.me/+newsuper"); assert r["result"]["kind"] == "group" and r["result"]["count"] == 4000, r
    r = info("https://t.me/+newchan"); assert r["result"]["kind"] == "channel" and r["result"]["name"] == "Invited channel", r
    r = info("https://t.me/+preview"); assert r["result"]["member"] is False and r["result"]["jid"] == "-1000000006501" and r["result"]["kind"] == "channel", r
    for link, why in (("https://t.me/+expired", "INVITE_HASH_EXPIRED"), ("https://t.me/+invalid", "INVITE_HASH_INVALID"),
                      ("https://t.me/+empty", "INVITE_HASH_EMPTY"), ("some text", "Wrong invite link")):
        bad(info(link), "invite_invalid", why)
    bad(info("https://t.me/+boom"), "td", "500")
    def accept(code):
        return e.req("invite.accept", code=code, kind="group", jid="", name="x")[0]
    r = accept("https://t.me/+joinok"); assert OK(r) and r["result"] == {"jid": "-1000000006600"}, r
    assert "-1000000006600" in chats()
    bad(accept("https://t.me/+request"), "request_sent", "admin")
    bad(accept("https://t.me/+declined"), "invite_not_allowed", "doesn't let")
    bad(accept("https://t.me/+guard"), "invite_not_allowed", "doesn't let")
    bad(accept("https://t.me/+expired"), "invite_invalid", "INVITE_HASH_EXPIRED")
    bad(accept("https://t.me/+banned"), "invite_not_allowed", "USER_BANNED_IN_CHANNEL")
    bad(accept("https://t.me/+private"), "invite_not_allowed", "CHANNEL_PRIVATE")
    bad(accept("https://t.me/+toomany"), "td", "CHANNELS_TOO_MUCH")
    e.events(0.4)

    # ---- link.open
    for f in ({}, {"url": ""}, {"url": 3}):
        bad(e.req("link.open", **f)[0], "bad_request", "url")
    def link(url):
        r, _ = e.req("link.open", url=url)
        return r
    for url in ("https://example.com/page", "https://t.me/botty_bot?start=go", "https://t.me/addstickers/Pack", "https://t.me/c/999/1"):
        assert link(url)["result"] == {"open": "browser"}, url
    assert link("https://t.me/+member")["result"] == {"member": True, "jid": "-6100"}
    assert link("t.me/joinchat/newgroup")["result"]["kind"] == "group"
    assert link("tg:join?invite=newchan")["result"]["kind"] == "channel"
    assert link("https://t.me/dora_d")["result"] == {"person": "6001", "name": "Dora Dunn"}
    assert link("https://telegram.me/botty_bot")["result"] == {"person": "6004", "name": "Botty"}
    assert link("https://telegram.dog/supergrp")["result"] == {"member": True, "jid": SG, "msg": ""}
    assert link("tg://resolve?domain=newswire")["result"] == {"member": True, "jid": CH, "msg": ""}
    assert link("https://t.me/famgroup")["result"] == {"member": False, "join": "-1000000006500", "kind": "group", "name": "Family public", "count": 321}
    assert link("https://t.me/pubchan")["result"] == {"member": False, "join": "-1000000006501", "kind": "channel", "name": "Public channel", "count": 99}
    assert link("https://t.me/nocount")["result"]["count"] == 0
    assert link("https://t.me/oldclub")["result"] == {"member": False, "join": "-6102", "kind": "group", "name": "Old club", "count": 0}
    assert link("https://t.me/supergrp/12")["result"] == {"member": True, "jid": SG, "msg": "12"}
    assert link("https://t.me/newswire/45")["result"] == {"member": True, "jid": CH, "msg": "45"}
    assert link("https://t.me/newswire/0")["result"]["msg"] == ""
    assert link("https://t.me/famgroup/3")["result"]["member"] is False
    assert link("https://t.me/dora_d/4")["result"] == {"person": "6001", "name": "Dora Dunn"}
    for url, why in (("https://t.me/nobody_here", "404 USERNAME_NOT_OCCUPIED"), ("https://t.me/bad_name", "406 USERNAME_INVALID"),
                     ("https://t.me/odd400", "400 Something else"), ("https://t.me/nochat/9", "USERNAME_NOT_OCCUPIED")):
        bad(link(url), "link_invalid", why)
    bad(link("https://t.me/flood"), "td", "429")
    bad(link("https://t.me/flood/1"), "td", "500")
    bad(link("https://t.me/ghost/5"), "bad_chat", "no such chat")
    bad(link("https://t.me/+expired"), "invite_invalid")
    e.events(0.4)

    # ---- group.join
    bad(e.req("group.join")[0], "bad_request", "chat")
    for chat in ("-1000000006500", "-1000000006501"):
        r, _ = e.req("group.join", chat=chat); assert OK(r) and r["result"] == {"jid": chat}, r
    assert "-1000000006500" in chats() and "-1000000006501" in chats()
    for chat, code in (("-1000000006510", "request_sent"), ("-1000000006514", "request_sent"), ("-1000000006511", "invite_not_allowed"),
                       ("-1000000006512", "invite_not_allowed"), ("-1000000006513", "invite_not_allowed"), ("-1000000006515", "invite_not_allowed")):
        bad(e.req("group.join", chat=chat)[0], code)
    fail(e, "joinChat", 500, "JOIN_FAILED")
    bad(e.req("group.join", chat="-1000000006502")[0], "td", "JOIN_FAILED")
    e.events(0.4)

    # ---- secret.start
    for f in ({}, {"user": 6003}, {"user": "x"}, {"user": "0"}, {"user": "-5"}, {"chat": 6001}, {"chat": "x"}, {"chat": "6001", "user": 7}):
        bad(e.req("secret.start", **f)[0], "bad_request", "user")
    bad(e.req("secret.start", chat="-6100")[0], "bad_chat", "not a chat with a person")
    bad(e.req("secret.start", chat="999999")[0], "bad_chat", "no such chat")
    r, _ = e.req("secret.start", user="6003"); assert OK(r) and r["result"] == {"jid": "-2000000006402"}, r
    assert e.q("select secret from chats where jid='-2000000006402'") == [["1"]]
    r, _ = e.req("secret.start", chat="6001"); assert OK(r) and r["result"]["jid"] == "-2000000006403", r
    r, _ = e.req("secret.start", chat="-2000000006400"); assert OK(r) and r["result"]["jid"] == "-2000000006404", r
    r, _ = e.req("secret.start", user="6004", chat="6001"); assert OK(r) and r["result"]["jid"] == "-2000000006405", r  # user wins
    for user, why in (("6980", "User not found"), ("6981", "Have no access to the user"), ("6982", "Can't create secret chat"), ("123456789012345", "Can't create secret chat")):
        bad(e.req("secret.start", user=user)[0], "bad_request", why)
    bad(e.req("secret.start", user="6983")[0], "td", "500")
    e.events(0.4)

    # ---- chat.ttl
    SEC = "-2000000006400"
    for f in ({}, {"secs": "5"}, {"secs": -1}, {"secs": 1.5}, {"secs": 1e30}, {"secs": None}):
        bad(e.req("chat.ttl", chat=SEC, **f)[0], "bad_request", "secs")
    bad(e.req("chat.ttl", secs=5)[0], "bad_request", "chat")
    bad(e.req("chat.ttl", chat="999999", secs=5)[0], "bad_chat", "no such chat")
    for secs in (5, 604800, 0):
        r, _ = e.req("chat.ttl", chat=SEC, secs=secs); assert OK(r), r
    bad(e.req("chat.ttl", chat=SEC, secs=604801)[0], "bad_request", "604800")
    for chat in (G, "6001", CH):
        for secs in (86400, 0, 365 * 86400):
            r, _ = e.req("chat.ttl", chat=chat, secs=secs); assert OK(r), r
        for secs in (3600, 86401, 366 * 86400):
            bad(e.req("chat.ttl", chat=chat, secs=secs)[0], "bad_request", "days")
    fail(e, "setChatMessageAutoDeleteTime", 400, "TTL_FAILED")
    bad(e.req("chat.ttl", chat=G, secs=86400)[0], "td", "TTL_FAILED")

    # ---- chat.pinOrder and chat.readAll
    for f in ({}, {"ids": "6001"}, {"ids": [6001]}, {"ids": ["x"]}, {"ids": []}):
        bad(e.req("chat.pinOrder", **f)[0], "bad_request", "ids")
    r, evs = ask(e, "chat.pinOrder", ids=["6001", G, "999999"])
    assert OK(r) and e.q("select jid from chats where pinned > 0 order by pinned desc") == [["6001"], ["-6100"], ["1"]], (r, e.q("select jid, pinned from chats"))
    fail(e, "setPinnedChats", 400, "PIN_FAILED")
    bad(e.req("chat.pinOrder", ids=["6001"])[0], "td", "PIN_FAILED")
    r, _ = e.req("chat.readAll"); assert OK(r), r
    fail(e, "readChatList", 400, "READ_FAILED")
    bad(e.req("chat.readAll")[0], "td", "READ_FAILED")
    fail(e, "readChatList", 400, "READ_ARCHIVE_FAILED", 2)
    bad(e.req("chat.readAll")[0], "td", "READ_ARCHIVE_FAILED")

    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

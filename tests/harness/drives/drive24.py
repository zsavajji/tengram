"""Bots, part two: the reply keyboard (the `keyboard` event after chat.open and at each change: a keyboard, a forced reply,
none), bot.keyboard.done, bot.phone, bot.share, poll.create's quiz, and inline mode (bot.inline with its pages, a bot that
wants the user's position, names that are no inline bot; the `inline.thumb` events; bot.inline.send). The bots are the
fake's (fake_bots.cpp, ids 7700 to 7799)."""
from harness import *

OK = lambda r: r["ok"] is True
def bad(r, code, part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r

def fc(e, who, line):
    """A command to the fake's group `who`; returns once it has run (its ack is in the engine's log)."""
    n = e.logtext().count("FAKE %s ack" % who)
    e.cmd(line)
    end = time.time() + 10
    while e.logtext().count("FAKE %s ack" % who) <= n:
        assert time.time() < end, line
        time.sleep(0.01)

def only(evs, ev):
    return [x for x in evs if x.get("ev") == ev]

def td_lines(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]

def row(e, chat, id, cols="kind, text, quote_id, extra"):
    return e.q("select %s from messages where chat='%s' and id='%s'" % (cols, chat, id))

# the fake's reply keyboard `rk`: its web app button and its row of a request-managed-bot button are left out
RK = [[["Hello", "t"], ["Send phone", "ph"], ["Where", "loc"]], [["Quiz", "poll", "quiz"], ["Poll", "poll"], ["Regular", "poll", "regular"]],
      [["Friends", "users", 3], ["A group", "chat", "group"], ["A channel", "chat", "channel"], ["Anyone", "users", 1]]]
KEYBOARD = {"ev": "keyboard", "chat": "7701", "id": "12", "rows": RK, "resize": True, "once": True, "personal": False, "placeholder": "Pick one"}
NONE = {"ev": "keyboard", "chat": "7701", "id": ""}

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    fc(e, "account", "me 5")  # our profile has a phone number
    # each command's updates flush before the next command: the transcript's events are the same every run
    for line in ("bboot", "bmsg 7701 12 7701 rk 0 Use the keyboard", "bmsg 7701 13 7701 force 0 What is your name?",
                 "bmsg -7710 20 7701 rk 0 Group keyboard"):
        fc(e, "bots", line)
        e.events(0.3)
    fc(e, "bots", "bkb 7701 12")  # the chat is not open: no event
    assert only(e.events(0.4), "keyboard") == []
    assert row(e, "7701", "12", "extra") == [["NULL"]]  # a reply keyboard is no extra.kb

    # the `keyboard` event: after chat.open, then at each change while the chat is open
    r, evs = e.req("chat.open", chat="7701"); assert OK(r), r
    assert only(evs + e.events(0.3), "keyboard") == [KEYBOARD]
    fc(e, "bots", "bkb 7701 13")
    assert only(e.events(0.3), "keyboard") == [{"ev": "keyboard", "chat": "7701", "id": "13", "force": True, "placeholder": "Your name?"}]
    fc(e, "bots", "bkb 7701 0")
    assert only(e.events(0.3), "keyboard") == [NONE]
    fc(e, "bots", "bkb 7701 12")
    assert only(e.events(0.3), "keyboard") == [KEYBOARD]
    # bot.keyboard.done: a one-time keyboard was used, TDLib takes it away
    bad(e.req("bot.keyboard.done", chat="7701")[0], "bad_request", "id")
    r, evs = e.req("bot.keyboard.done", chat="7701", id="12"); assert OK(r), r
    assert only(evs + e.events(0.3), "keyboard") == [NONE]
    fc(e, "bots", "bkb 7701 12")
    assert only(e.events(0.3), "keyboard") == [KEYBOARD]

    # bot.phone: our own contact; in a group it answers the keyboard's message
    def phone(chat, id, row_, col, text):
        return e.req("bot.phone", chat=chat, id=id, row=row_, col=col, text=text)[0]
    r = phone("7701", "12", 0, 1, "Send phone"); assert OK(r) and r["result"] == {"id": "7000"}, r
    assert row(e, "7701", "7000") == [["10", "Ann", "NULL", '{"contacts":[{"name":"Ann","tel":["390000000"]}]}']], row(e, "7701", "7000")
    r = phone("-7710", "20", 0, 1, "Send phone"); assert OK(r), r
    assert row(e, "-7710", "7000", "kind, quote_id") == [["10", "20"]]
    bad(phone("7701", "12", 0, 0, "Hello"), "bad_request", "phone")
    bad(phone("7701", "12", 0, 1, "Phone"), "changed")
    bad(phone("7701", "13", 0, 0, "Your name?"), "changed")  # a forced reply has no buttons
    bad(e.req("bot.phone", chat="7701", id="12")[0], "bad_request", "row")

    # bot.share: users for a pick-users button, a chat for a pick-chat one; TDLib checks the button's limits
    def share(row_, col, text, **f):
        return e.req("bot.share", chat="7701", id="12", row=row_, col=col, text=text, **f)[0]
    assert OK(share(2, 0, "Friends", users=["6001", "6002"]))
    bad(share(2, 0, "Friends", users=["6001", "6002", "6003", "6004"]), "td", "Too many")
    bad(share(2, 0, "Friends"), "bad_request", "users")
    for users in ([], [6001], ["x"], ["-5"], "6001"):
        bad(share(2, 0, "Friends", users=users), "bad_request", "users")
    assert OK(share(2, 1, "A group", to="-6100"))
    bad(share(2, 2, "A channel", to="999"), "td", "Chat not found")
    bad(share(2, 1, "A group"), "bad_request", "to")
    bad(share(2, 1, "A group", to=5), "bad_request", "to")
    bad(share(2, 1, "A group", users=["6001"]), "bad_request", "to")
    bad(share(0, 0, "Hello", to="1"), "bad_request", "share")
    bad(share(2, 1, "Group", to="1"), "changed")
    assert len(td_lines(e, "shareUsersWithBot")) == 2 and len(td_lines(e, "shareChatWithBot")) == 2

    # poll.create: a quiz has one correct option and is never multiple; quote answers a message
    P = {"question": "Capital?", "options": ["Rome", "Paris", "Oslo"]}
    r, _ = e.req("poll.create", chat="7701", multiple=False, quiz=1, quote="12", **P); assert OK(r), r
    assert row(e, "7701", "7000", "kind, text, quote_id") == [["11", "Capital?", "12"]]
    for f in ({"multiple": True, "quiz": 1}, {"multiple": False, "quiz": 3}, {"multiple": False, "quiz": 12}, {"multiple": False, "quiz": "1"},
              {"multiple": False, "quiz": -1}):
        bad(e.req("poll.create", chat="7701", **dict(P, **f))[0], "bad_request", "quiz")
    bad(e.req("poll.create", chat="7701", multiple=False, quote=12, **P)[0], "bad_request", "quote")
    r, _ = e.req("poll.create", chat="7701", multiple=True, **P); assert OK(r), r  # a regular poll as before
    quiz = td_lines(e, "inputPollTypeQuiz")
    assert len(quiz) == 1 and "allows_revoting = false" in quiz[0], quiz
    assert len(td_lines(e, "inputPollTypeRegular")) == 1

    # bot.inline: @gif's results, every kind but the game; thumbnails here are in the reply, the others come as events
    def inline(**f):
        r, evs = e.req("bot.inline", chat="7701", **f)
        return r, only(evs + e.events(0.3), "inline.thumb")
    Q = "1234567890123456789"
    GIFSTILL = os.path.join(os.path.realpath(DATA), "cache", "inline", "uq7770.jpg")
    r, thumbs = inline(bot="gif", query="cats")
    res = r["result"]
    assert open(GIFSTILL, "rb").read() == b"\xff\xd8mini-g1\xff\xd9"  # written once, no inline.thumb for it
    assert (res["query"], res["next"], res["placeholder"], res["location"]) == (Q, "p2", "Search GIFs", False), res
    assert res["button"] == {"text": "Open Gif", "start": "inline"}, res
    assert res["results"] == [
        {"id": "a1", "kind": "article", "title": "Cats", "desc": "All about cats", "thumb": "/files/t7751.jpg"},
        {"id": "p1", "kind": "photo", "title": "", "desc": "", "w": 800, "h": 600},
        {"id": "g1", "kind": "gif", "title": "Funny", "desc": "", "thumb": GIFSTILL, "file": "7770", "w": 320, "h": 240},  # an MPEG4 thumbnail: the minithumbnail
        {"id": "g2", "kind": "gif", "title": "Jpeg", "desc": "", "thumb": "/files/t7771.jpg", "file": "7772", "w": 200, "h": 100},
        {"id": "g3", "kind": "gif", "title": "Bare", "desc": "", "file": "7773", "w": 100, "h": 100},  # neither: no thumb
        {"id": "s1", "kind": "sticker", "title": "", "desc": "", "thumb": "/files/t7756.jpg", "w": 512, "h": 512},
        {"id": "v1", "kind": "video", "title": "Clip", "desc": "A clip", "w": 640, "h": 480},
        {"id": "au1", "kind": "audio", "title": "Song", "desc": "Singer"},
        {"id": "vo1", "kind": "voice", "title": "Hello voice", "desc": ""},
        {"id": "d1", "kind": "doc", "title": "Paper", "desc": "PDF"},  # a TGS thumbnail: none
        {"id": "l1", "kind": "location", "title": "Somewhere", "desc": ""},
        {"id": "ve1", "kind": "venue", "title": "Bar", "desc": "Main St 1"},
        {"id": "c1", "kind": "contact", "title": "Dan Ed", "desc": "+391234"}], res["results"]
    # the photo's tile is its 320 x 240 size, not the 90 px one nor the largest
    assert thumbs == [{"ev": "inline.thumb", "query": Q, "id": rid, "path": "/files/t%d.jpg" % f}
                      for rid, f in (("p1", 7753), ("v1", 7757), ("au1", 7758))], thumbs
    # the next page; its web-app button is hidden; the thumbnails downloaded are in the reply now
    r, thumbs = inline(bot="gif", query="cats", offset="p2")
    assert r["result"] == {"query": "1234567890123456790", "next": "", "placeholder": "Search GIFs", "location": False,
                           "results": [{"id": "a2", "kind": "article", "title": "Last", "desc": ""}]}, r
    r, thumbs = inline(bot="gif", query="cats")
    assert {x["id"]: x.get("thumb") for x in r["result"]["results"][:7] if x["id"] != "g3"} == {
        "a1": "/files/t7751.jpg", "p1": "/files/t7753.jpg", "g1": GIFSTILL, "g2": "/files/t7771.jpg", "s1": "/files/t7756.jpg", "v1": "/files/t7757.jpg"}
    assert "thumb" not in r["result"]["results"][4]  # g3
    assert thumbs == []
    bad(inline(bot="gif", query="boom")[0], "td", "BOT_RESPONSE_TIMEOUT")
    # a newer reply cancels the previous one's thumbnails still downloading, but those it needs too; a cancelled one
    # sends no event, a shared one sends it once, for the newer query
    r, thumbs = inline(bot="gif", query="slow")
    assert [x.get("thumb") for x in r["result"]["results"]] == [None, None] and thumbs == [], (r, thumbs)
    r, thumbs = inline(bot="gif", query="slow2")
    assert [x["id"] for x in r["result"]["results"]] == ["sb"] and thumbs == [], (r, thumbs)
    assert [l for l in td_lines(e, "cancelDownloadFile")] == ["cancelDownloadFile { file_id = 7760 only_if_pending = false }"], td_lines(e, "cancelDownloadFile")
    fc(e, "bots", "bdone 7761")
    assert only(e.events(0.4), "inline.thumb") == [{"ev": "inline.thumb", "query": "1234567890123456793", "id": "sb", "path": "/files/t7761.jpg"}]
    # a photo's tile: the first size when the sizes have no dimensions (web results), the largest when none is 150 px
    r, _ = inline(bot="gif", query="web")
    assert r["result"]["results"] == [{"id": "w1", "kind": "photo", "title": "Web", "desc": "", "thumb": "/files/t7762.jpg"},
                                      {"id": "w2", "kind": "photo", "title": "Small", "desc": "", "thumb": "/files/t7765.jpg", "w": 120, "h": 90}], r
    assert len(td_lines(e, "cancelDownloadFile")) == 1  # nothing was still downloading
    # a bot that wants the user's position: asked without one too, `location` says to offer it; then with lat and lon
    n = len(td_lines(e, "getInlineQueryResults"))
    r, _ = inline(bot="near_bot", query="bar")
    assert r["result"] == {"query": "1234567890123456791", "next": "", "placeholder": "Places", "location": True,
                           "results": [{"id": "far1", "kind": "venue", "title": "Bar far", "desc": "Somewhere"}]}, r
    assert len(td_lines(e, "getInlineQueryResults")) == n + 1 and "user_location = null" in td_lines(e, "getInlineQueryResults")[-1]
    r, _ = inline(bot="near_bot", query="bar", lat=45.5, lon=9.25)
    assert r["result"] == {"query": "1234567890123456791", "next": "", "placeholder": "Places", "location": False,
                           "results": [{"id": "near1", "kind": "venue", "title": "Bar near", "desc": "Close by"}]}, r
    # no inline bot: a bot that isn't one, a person, a group, a name nobody has; TDLib's other errors are td
    for name in ("kb_bot", "dora_d", "supergrp", "nobody_here", "bad_name"):
        bad(inline(bot=name, query="x")[0], "not_inline", "")
    bad(inline(bot="flood", query="x")[0], "td", "429")
    for f in ({}, {"bot": "gif"}, {"bot": "", "query": "x"}, {"bot": "gif", "query": 5}, {"bot": "gif", "query": "x", "offset": 2},
              {"bot": "gif", "query": "x", "lat": 45}, {"bot": "gif", "query": "x", "lon": 9}, {"bot": "gif", "query": "x", "lat": 91, "lon": 9},
              {"bot": "gif", "query": "x", "lat": "45", "lon": 9}):
        bad(inline(**f)[0], "bad_request")

    # bot.inline.send: the result as a new message, sent via the bot; quote, topic and thread as msg.send's
    r, _ = e.req("bot.inline.send", chat="7701", query=Q, result="a1"); assert OK(r) and r["result"] == {"id": "7000"}, r
    assert row(e, "7701", "7000", "text, quote_id, extra") == [["inline a1", "NULL", '{"via":"gif"}']]
    r, _ = e.req("bot.inline.send", chat="7701", query="1234567890123456791", result="near1", quote="13"); assert OK(r), r
    assert row(e, "7701", "7000", "text, extra") == [["inline near1", '{"via":"near_bot"}']]
    assert "message_id = 13" in td_lines(e, "sendInlineQueryResultMessage")[-1]
    bad(e.req("bot.inline.send", chat="7701", query="99", result="a1")[0], "td", "QUERY_ID_INVALID")
    for f in ({}, {"query": Q}, {"query": "x", "result": "a1"}, {"query": Q, "result": ""}, {"query": 5, "result": "a1"},
              {"query": Q, "result": "a1", "quote": 13}, {"query": Q, "result": "a1", "topic": 2, "thread": "3"}):
        bad(e.req("bot.inline.send", chat="7701", **f)[0], "bad_request")
    e.req("chat.close", chat="7701")
    fc(e, "bots", "bkb 7701 0")  # closed: no event
    assert only(e.events(0.4), "keyboard") == []
    # ... and the next chat.open says there is none
    r, evs = e.req("chat.open", chat="7701"); assert OK(r), r
    assert only(evs + e.events(0.3), "keyboard") == [NONE]
    e.req("chat.close", chat="7701")
    assert e.q("select jid, bot from chats where jid in ('7701', '-7710')") == [["-7710", "0"], ["7701", "1"]]
    e.stop()
finally:
    e.stop(check=False)

# chats.db of version 11 (no chats.bot): migrated in place, 0 in every row, and the bot's chat written again with 1 when
# it is next announced (the next start's chat list; here the fake's bboot)
V11 = ("create table chats_v11(jid TEXT PRIMARY KEY, kind INTEGER NOT NULL, name TEXT, photo TEXT, last_ts INTEGER, last_preview TEXT, "
       "last_out INTEGER, last_state INTEGER, unread INTEGER NOT NULL DEFAULT 0, muted_until INTEGER NOT NULL DEFAULT 0, "
       "pinned INTEGER NOT NULL DEFAULT 0, archived INTEGER NOT NULL DEFAULT 0, read_inbox INTEGER NOT NULL DEFAULT 0, "
       "forum INTEGER NOT NULL DEFAULT 0, secret INTEGER NOT NULL DEFAULT 0, mentions INTEGER NOT NULL DEFAULT 0, "
       "mentions_off INTEGER NOT NULL DEFAULT 0, reactions INTEGER NOT NULL DEFAULT 0, translate TEXT NOT NULL DEFAULT '', draft TEXT)")
COLS = "jid, kind, name, photo, last_ts, last_preview, last_out, last_state, unread, muted_until, pinned, archived, read_inbox, forum, secret, mentions, mentions_off, reactions, translate, draft"
for sql in STRIP13 + [V11, "insert into chats_v11 select %s from chats" % COLS, "drop table chats", "alter table chats_v11 rename to chats",
            "pragma user_version=11"]:
    query(DATA, sql)
e = Eng("2", DATA, ready=True)
try:
    e.events(0.8)
    assert e.q("pragma user_version") == [[str(SCHEMA)]]
    assert e.q("select jid, bot from chats where jid in ('7701', '-7710')") == [["-7710", "0"], ["7701", "0"]]
    fc(e, "bots", "bboot")
    evs = e.events(0.4)
    assert e.q("select jid, bot from chats where jid in ('7701', '-7710')") == [["-7710", "0"], ["7701", "1"]]
    assert "7701" in sum([x["jids"] for x in only(evs, "chats")], []), evs
    assert "deleting it" not in e.logtext()
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

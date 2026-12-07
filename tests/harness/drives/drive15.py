"""Forum topics (engine/topics.cpp; docs/protocol.md "Forum topics", the `topics` table). A forum of six topics (the fake's chat 5000, see
fake_topics.cpp): topics.list (the paging, the topics Telegram left out, the errors, the 20-call cap, a list that ends short), the rows
and `topics` events that follow the updates TDLib sends (rename, close, pin, counts, mute, draft, a new topic, a deleted one), the
messages added to, edited in and deleted from a topic, one topic fetched at a time (a fetch asked meanwhile runs after), chat.open /
history / newer / read with `topic`, the sends into a topic, a restart that finds the rows, and the logout that clears them."""
from harness import *

OK = lambda r: r["ok"] is True
PAGE = lambda o, n, c, m: {"oldest": o, "newest": n, "count": c, "more": m}
C = 'select topic, name, color, general, pinned, closed, hidden, ord, unread, mentions, reactions, read_inbox, ifnull(last_id,"-"), last_ts, ifnull(last_preview,"-"), last_out, muted_until, ifnull(draft,"-") from topics where chat="%s" order by topic'


def tev(evs, chat=None):
    return [(ev["chat"], ev["topics"]) for ev in evs if ev.get("ev") == "topics" and chat in (None, ev["chat"])]


def bad(e, cmd, code="bad_request", **f):
    r, _ = e.req(cmd, **f)
    assert r["ok"] is False and r["error"]["code"] == code, (cmd, f, r)
    return r


def rows(e, chat="5000"):
    return {int(r[0]): r[1:] for r in e.q(C % chat)}


def td_count(e, text):
    return sum(1 for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)) if text in l)


def wait_td(e, text, n):
    """Waits until the engine has sent TDLib `text` n times."""
    end = time.time() + 10
    while td_count(e, text) < n:
        assert time.time() < end, (text, n)
        time.sleep(0.02)


def wait_log(e, text, n):
    """Waits until the engine's log has `text` n times (a request it has read, an answer it has logged)."""
    end = time.time() + 10
    while e.logtext().count(text) < n:
        assert time.time() < end, (text, n)
        time.sleep(0.02)


DATA = data_dir("data")
e = Eng("15a", DATA, ready=True)
try:
    e.events(0.8)
    # ---- the forums: a supergroup that is a forum, then its chat (and the other way round)
    for chat in (5000, 5001, 5002, 5003, 5004):
        e.cmd("forum %d" % chat)
        e.cmd("chatnew %d 2 Forum%d" % (chat, chat))
    e.cmd("chatnew 5005 2 Plain")
    evs = e.events(0.5)
    got = e.q("select jid, forum from chats where jid >= '5000' and jid <= '5009' order by jid")
    assert got == [["5000", "1"], ["5001", "1"], ["5002", "1"], ["5003", "1"], ["5004", "1"], ["5005", "0"]], got
    assert e.q("select count(*) from topics") == [["0"]]

    # ---- topics.list: what is not a forum, and the requests that are wrong
    bad(e, "topics.list")
    bad(e, "topics.list", chat=5000)
    bad(e, "topics.list", chat="x")
    for chat in ("2", "5005", "999"):
        bad(e, "topics.list", "bad_chat", chat=chat)
    assert td_count(e, "getForumTopics") == 0

    # ---- topics.list of the forum: two calls of three, the echoes TDLib sends ignored while the list runs
    r, evs = e.req("topics.list", chat="5000")
    assert OK(r) and r["result"] == {"count": 6}, r
    assert tev(evs) == [("5000", [1, 2, 3, 4, 5, 6])], evs
    assert td_count(e, "getForumTopics") == 2 and td_count(e, "getForumTopic ") == 0
    t = rows(e)
    assert sorted(t) == [1, 2, 3, 4, 5, 6]
    assert t[1][1:4] == ["7322096", "1", "0"] and t[2][3] == "1" and t[3][4] == "1" and t[4][5] == "1"
    assert t[2][6] == "8000000000000000002", t[2]
    assert t[5][1] == "0" and t[5][11] == "-" and t[5][13] == "-"  # no icon, no last message
    assert 10**9 < int(t[3][15]) < 4 * 10**9 and t[2][15] == str(1 << 40) and t[4][15] == "0"
    e.events(0.4)
    # the same list again: nothing changed, so no event, but the reply
    r, evs = e.req("topics.list", chat="5000")
    assert OK(r) and r["result"] == {"count": 6} and tev(evs) == [], (r, evs)

    # ---- a list that never ends (20 calls), one that fails, one that ends short with a topic that has no info
    r, evs = e.req("topics.list", chat="5001")
    assert OK(r) and r["result"] == {"count": 20}, r
    assert len(rows(e, "5001")) == 20 and tev(evs) == [("5001", list(range(101, 121)))], evs
    r = bad(e, "topics.list", "td", chat="5002")
    assert r["error"]["message"] == "500 Internal Server Error"
    r, evs = e.req("topics.list", chat="5003")
    assert OK(r) and r["result"] == {"count": 2} and sorted(rows(e, "5003")) == [31, 32], r
    e.events(0.4)
    print("topics.list ok")

    # ---- the topic field, wrong
    for f in ({"topic": 0}, {"topic": -1}, {"topic": "3"}, {"topic": 1.5}, {"topic": 2 ** 31}, {"topic": True}, {"topic": 2, "thread": "5"}, {"thread": 5}, {"thread": "x"}):
        for cmd, more in (("chat.open", {}), ("chat.history", {"before": "9"}), ("chat.newer", {"after": "9"}), ("chat.read", {})):
            bad(e, cmd, chat="5000", **dict(f, **more))
    bad(e, "chat.open", chat="5000", topic=2, limit=0)
    bad(e, "chat.newer", chat="5000", topic=2)
    bad(e, "chat.newer", "bad_chat", chat="999", topic=2, after="5")

    # ---- the pages of a topic: chat.open asks for 10 and TDLib gives 4 at a time, then nothing more
    r, evs = e.req("chat.open", chat="5000", topic=2, limit=10)
    assert OK(r) and r["result"] == PAGE("2010", "2070", 7, False), r
    evs += e.events(0.4)
    assert [ev["ids"] for ev in evs if ev.get("ev") == "msgs"] == [["2010", "2020", "2030", "2040", "2050", "2060", "2070"]], evs
    assert e.q("select id, topic, sender_name, text from messages where chat='5000' and topic=2 order by cast(id as integer)")[0] == ["2010", "2", "Bob Brown", "t2 m2010"]
    r, evs = e.req("chat.history", chat="5000", topic=3, before="3030", limit=2)
    assert OK(r) and r["result"] == PAGE("3010", "3020", 2, True), r
    r, evs = e.req("chat.newer", chat="5000", topic=3, after="3010", limit=5)
    assert OK(r) and r["result"] == PAGE("3020", "3030", 2, False), r
    r, _ = e.req("chat.newer", chat="5000", topic=3, after="3030")
    assert OK(r) and r["result"] == PAGE("", "", 0, False), r
    r, _ = e.req("chat.newer", chat="5000", topic=2, after="2010", limit=100)
    assert OK(r) and r["result"] == PAGE("2020", "2070", 6, False), r
    r, _ = e.req("chat.close", chat="5000")
    assert OK(r)
    e.events(0.4)
    # a topic Telegram does not have, a chat that is no forum, a history that fails
    r = bad(e, "chat.open", "td", chat="5000", topic=77)
    r = bad(e, "chat.newer", "td", chat="5000", topic=77, after="1")
    assert r["error"]["message"] == "404 Not Found"
    bad(e, "chat.open", "td", chat="2", topic=3)
    bad(e, "chat.newer", "td", chat="2", topic=3, after="10")
    e.cmd("hfail 5000 4 1")
    bad(e, "chat.history", "td", chat="5000", topic=4, before="4010")
    bad(e, "chat.newer", "td", chat="5000", topic=4, after="1")
    e.cmd("hfail 5000 4 0")
    e.events(0.4)
    print("topic pages ok")

    # ---- chat.read with a topic: the topic is asked for, read up to its newest message (or `upto`), asked for again
    assert rows(e)[2][7] == "3"
    r, evs = e.req("chat.read", chat="5000", topic=2)
    assert OK(r), r
    evs += e.events(0.4)
    assert tev(evs) == [("5000", [2])] and rows(e)[2][7] == "0" and rows(e)[2][10] == "2070", (evs, rows(e)[2])
    for upto in ("2030", "999999"):
        r, _ = e.req("chat.read", chat="5000", topic=2, upto=upto)
        assert OK(r), r
    r, _ = e.req("chat.read", chat="5000", topic=5)  # no last message: nothing to view
    assert OK(r), r
    bad(e, "chat.read", "bad_chat", chat="2", topic=3)
    bad(e, "chat.read", "td", chat="5000", topic=99)
    r, _ = e.req("chat.read", chat="5000")  # the chat's own
    assert OK(r), r
    e.events(0.4)
    assert td_count(e, "viewMessages") == 3

    # ---- the updates of a topic: each a fetch of it, an event when its row changed
    def step(cmd, topic, check=None):
        e.cmd(cmd)
        evs = e.events(0.4)
        assert tev(evs) == [("5000", [topic])], (cmd, evs)
        if check:
            assert check(rows(e)[topic]), (cmd, rows(e)[topic])
        return evs

    step("tren 5000 2 Design 2.0", 2, lambda t: t[0] == "Design 2.0")
    step("tclose 5000 3 0", 3, lambda t: t[4] == "0")
    step("tclose 5000 3 1", 3, lambda t: t[4] == "1")
    step("tpin 5000 4 1", 4, lambda t: t[3] == "1")
    step("tcount 5000 6 1 0 4 6010", 6, lambda t: t[7:11] == ["1", "0", "4", "6010"])
    step("tmute 5000 5 3600", 5, lambda t: 10**9 < int(t[15]) < 4 * 10**9)
    step("tmute 5000 5 400000000", 5, lambda t: t[15] == str(1 << 40))
    step("tmute 5000 5 -1", 5, lambda t: t[15] == "0")
    step("tdraft 5000 1 buy milk", 1, lambda t: t[16] == "buy milk" and t[12] == "5555")
    step("tdraft 5000 1", 1, lambda t: t[16] == "-")
    step("tadd 5000 7 Fresh topic", 7, lambda t: t[0] == "Fresh topic")
    step("tgone 5000 4", 4)
    assert 4 not in rows(e) and sorted(rows(e)) == [1, 2, 3, 5, 6, 7]
    # a topic whose fetch fails keeps its row; the next one that works changes it
    e.cmd("tfail 5000 3 1")
    e.cmd("tren 5000 3 Bugs and more")
    assert tev(e.events(0.4)) == [] and rows(e)[3][0] == "Bugs"
    e.cmd("tfail 5000 3 0")
    step("tren 5000 3 Bugs and more", 3, lambda t: t[0] == "Bugs and more")
    # nothing changed for the row: no event
    e.cmd("tpin 5000 3 0")
    assert e.events(0.4) == []
    # a forum nobody listed costs nothing, an update with no info too
    n = td_count(e, "getForumTopic ")
    e.cmd("tadd 5004 9 Unlisted")
    e.cmd("tnull 5000")
    assert e.events(0.4) == [] and td_count(e, "getForumTopic ") == n
    print("topic updates ok")

    # ---- messages in a topic
    e.cmd("tnew 5000 7001 2 12 0 hello topic")
    evs = e.events(0.4)
    assert [ev for ev in evs if ev.get("ev") == "msgs"] == [{"ev": "msgs", "chat": "5000", "ids": ["7001"]}] and tev(evs) == [("5000", [2])], evs
    assert e.q("select topic, text from messages where chat='5000' and id='7001'") == [["2", "hello topic"]]
    assert rows(e)[2][11] == "7001" and rows(e)[2][13] == "Bob: hello topic" and rows(e)[2][7] == "1"
    e.cmd("tnew 5000 7002 0 12 0 into general")
    evs = e.events(0.4)
    assert tev(evs) == [("5000", [1])] and e.q("select topic from messages where chat='5000' and id='7002'") == [["1"]], evs
    e.cmd("tedit 5000 7001 2 hello edited")
    evs = e.events(0.4)
    assert tev(evs) == [("5000", [2])] and rows(e)[2][13] == "Bob: hello edited", evs
    n = td_count(e, "getForumTopic ")
    e.cmd("tdel 5000 7001")
    evs = e.events(0.4)
    assert e.q("select count(*) from messages where id='7001'") == [["0"]] and td_count(e, "getForumTopic ") == n + 1, evs
    e.cmd("tnew 5004 8001 2 12 0 nobody lists this forum")
    n = td_count(e, "getForumTopic ")
    evs = e.events(0.4)
    assert td_count(e, "getForumTopic ") == n and [ev["chat"] for ev in evs if ev.get("ev") == "msgs"] == ["5004"], evs
    e.cmd("newmsg 2 3000 12 0 0 text not in a topic")
    e.events(0.4)
    assert td_count(e, "getForumTopic ") == n
    print("topic messages ok")

    # ---- one fetch at a time: a message that comes while the topic is being fetched makes it fetched once more
    n = td_count(e, "getForumTopic ")
    e.cmd("thold 5000 6")
    e.cmd("tnew 5000 7010 6 12 0 first")
    e.cmd("tnew 5000 7011 6 12 0 second")
    e.cmd("trelease 5000 6")
    evs = e.events(0.4)
    assert td_count(e, "getForumTopic ") == n + 2 and tev(evs) == [("5000", [6])] and rows(e)[6][11] == "7011", evs
    # chat.newer waits for the fetch in flight, and for the one after it
    e.cmd("thold 5000 2")
    e.cmd("tnew 5000 7020 2 12 0 third")
    wait_td(e, "getForumTopic ", n + 3)
    e.events(0.4)
    asked = e.logtext().count("conn 1: chat.newer")
    e.send({"@": "w1", "cmd": "chat.newer", "chat": "5000", "topic": 2, "after": "2060", "limit": 5})
    wait_log(e, "conn 1: chat.newer", asked + 1)
    e.cmd("trelease 5000 2")
    got = []
    while True:
        m = e.recv(5)
        assert m not in (None, "EOF")
        got.append(m)
        if m.get("@") == "w1":
            break
    assert got[-1]["ok"] and got[-1]["result"] == PAGE("2070", "7020", 2, False), got
    assert td_count(e, "getForumTopic ") == n + 2 + 2
    e.events(0.4)
    print("coalescing ok")

    # ---- sends into a topic
    r, _ = e.req("msg.send", chat="5000", topic=2, text="hi topic", local="local-1")
    assert OK(r), r
    r, _ = e.req("msg.send", chat="5000", text="no topic")
    assert OK(r), r
    jpg = os.path.join(HERE, "pic.jpg")
    open(jpg, "wb").write(b"\xff\xd8\xff\xe0" + b"0" * 60)
    r, _ = e.req("media.send", chat="5000", topic=3, path=jpg, caption="a picture", width=80, height=60)
    assert OK(r), r
    r, _ = e.req("msg.send", chat="5000", topic=0, text="x"); assert r["error"]["code"] == "bad_request"
    e.events(0.4)
    print("topic sends ok")
    e.stop()

    # ---- a restart: the rows are there, so the forum is kept current without a topics.list
    e = Eng("15b", DATA, ready=True)
    e.events(0.8)
    for chat in (5000, 5004):
        e.cmd("forum %d" % chat)
        e.cmd("chatnew %d 2 Forum%d" % (chat, chat))
    e.events(0.5)
    before = rows(e)
    e.cmd("tnew 5000 7100 3 12 0 after the restart")
    evs = e.events(0.4)
    assert tev(evs) == [("5000", [3])] and rows(e)[3][0] == "Bugs", (evs, rows(e)[3])
    e.cmd("tnew 5004 8100 2 12 0 nobody lists this forum")
    n = td_count(e, "getForumTopic ")
    e.events(0.4)
    assert td_count(e, "getForumTopic ") == n
    # a topic that is still the same (its fetch changes nothing the second time)
    e.cmd("tnew 5000 7101 3 12 0 again")
    e.events(0.4)

    # ---- the logout takes the rows
    r, _ = e.req("link.logout")
    assert OK(r)
    end = time.time() + 5
    seen = []
    while time.time() < end and not any(m.get("state") == "unlinked" for m in seen):
        m = e.recv(0.3)
        if m not in (None, "EOF"):
            seen.append(m)
    assert e.q("select count(*) from topics") == [["0"]]
    e.stop()
finally:
    e.stop(check=False)
print("ALL OK")

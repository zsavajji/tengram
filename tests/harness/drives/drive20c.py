"""Search and export (engine/manage.cpp): search.chats (the suggestions of each tab, a query on each tab, a query typed as @name, the
address book), search.messages (paging), search.recentAdd, search.recentClear, and chat.export (the text file of a person's, a group's
and a channel's chat, a name that is not a file name, a file that can't be written, a connection that is gone). The world is the fake's
own (fake_people.cpp, ids 6000 to 6999)."""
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

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    pc(e, "pboot")
    e.events(0.8)

    def find(q, tab="chats"):
        r, evs = e.req("search.chats", query=q, tab=tab)
        assert OK(r), r
        return r["result"], evs + e.events(0.4)
    row = lambda x: (x["jid"], x["name"], x["kind"])
    rows = lambda lst: [row(x) for x in lst]
    SG, CH = "-1000000006200", "-1000000006300"

    # ---- search.chats: the request
    for f in ({}, {"query": "a"}, {"tab": "chats"}, {"query": 1, "tab": "chats"}, {"query": "a", "tab": "all"}, {"query": "a", "tab": 1}):
        bad(e.req("search.chats", **f)[0], "bad_request", "query")

    # ---- the suggestions of each tab: the people, channels or bots written to most, then the chats found before (a bot is in both)
    res, evs = find("")
    assert rows(res["top"]) == [("6001", "Dora Dunn", "person"), ("6003", "Cleo Cruz", "person")], res
    assert rows(res["recent"]) == [(SG, "Supergroup", "group"), ("6002", "bob Bell", "person"), ("6001", "Dora Dunn", "person")], res
    assert photos(evs) == {"6001": "/files/photo6101.jpg"}, evs
    assert res["top"][0] == {"jid": "6001", "name": "Dora Dunn", "kind": "person", "username": "dora_d", "count": 0, "member": True}, res
    res, _ = find("", "channels")
    assert rows(res["top"]) == [(CH, "News/Wire: live", "channel"), ("-1000000006306", "Rapelogic", "channel")] and rows(res["recent"]) == [(CH, "News/Wire: live", "channel")], res
    assert res["top"][0]["photo"] == "/files/cp6310.jpg" and res["top"][0]["count"] == 12345 and "photo" not in res["top"][1] and res["top"][1]["member"] is False, res
    res, _ = find("", "apps")
    assert rows(res["top"]) == rows(res["recent"]) == [("6004", "Botty", "bot")], res

    # ---- a query: what TDLib knows by title or username, the account's own chats Telegram finds, the address book; then the public chats
    res, _ = find("dora")
    assert rows(res["local"]) == [("6001", "Dora Dunn", "person")] and res["global"] == [], res  # the secret chat is no row
    res, _ = find("fam")
    assert rows(res["local"]) == [("-6100", "Family", "group")] and res["local"][0]["count"] == 4 and res["local"][0]["photo"] == "/files/cp6300.jpg", res
    assert res["global"] == [{"jid": "-1000000006500", "name": "Family public", "kind": "group", "username": "famgroup", "count": 321, "member": False, "photo": "/files/cp6320.jpg"}], res
    res, _ = find("supergr")
    assert rows(res["local"]) == [(SG, "Supergroup", "group")] and res["global"] == [], res  # not twice
    res, evs = find("zed")
    assert rows(res["local"]) == [("6005", "Zed", "person")] and res["global"] == [] and "photo" not in res["local"][0], res
    assert photos(evs) == {"6005": "/files/photo6105.jpg"}, evs
    res, _ = find("broken"); assert res == {"local": [], "global": []}, res      # its getBasicGroup fails: no row
    res, _ = find("nocount"); assert res == {"local": [], "global": []}, res     # so does a public group's getSupergroup
    res, _ = find("zzzz"); assert res == {"local": [], "global": []}, res
    res, _ = find("news", "channels")
    assert rows(res["local"]) == [(CH, "News/Wire: live", "channel")] and res["global"] == [], res
    res, _ = find("botty", "apps"); assert res["local"] == [] and rows(res["global"]) == [("6004", "Botty", "bot")], res
    res, _ = find("dora", "apps"); assert res == {"local": [], "global": []}, res
    res, _ = find("fam", "channels"); assert res == {"local": [], "global": []}, res

    # ---- a query typed as @name: that username's chat is asked for, and goes first in the public list
    res, _ = find("@dora_d")
    assert rows(res["local"]) == [("6001", "Dora Dunn", "person")] and res["global"] == [], res   # it is in the first list already
    res, _ = find("@pubchan", "channels")
    assert res["local"] == [] and rows(res["global"]) == [("-1000000006501", "Public channel", "channel")], res
    res, _ = find("@rapelog", "channels")     # the server's own chats find it; no such username to resolve
    assert rows(res["local"]) == [("-1000000006306", "Rapelogic", "channel")] and res["global"] == [], res
    res, _ = find("@rapelogic", "channels")
    assert rows(res["local"]) == [("-1000000006306", "Rapelogic", "channel")] and res["global"] == [], res
    res, _ = find("@botty_bot", "apps")
    assert res["local"] == [] and rows(res["global"]) == [("6004", "Botty", "bot")], res
    for text in ("@1abcd", "@ab-cd", "@" + "a" * 33, "@abcd e"):  # not usernames: the public search alone
        res, _ = find(text); assert res == {"local": [], "global": []}, (text, res)
    res, _ = find("@a"); assert len(res["local"]) == 7 and res["global"] == [], res  # too short for the public search: refused

    # ---- the lists TDLib or Telegram refuses are empty
    fail(e, "getTopChats", 400, "TOP_CHATS_OFF")
    res, _ = find(""); assert res["top"] == [] and len(res["recent"]) == 3, res
    fail(e, "searchRecentlyFoundChats", 400, "RECENT_FAILED")
    res, _ = find(""); assert len(res["top"]) == 2 and res["recent"] == [], res

    # ---- search.recentAdd and search.recentClear
    bad(e.req("search.recentAdd")[0], "bad_request", "chat")
    bad(e.req("search.recentAdd", chat="x")[0], "bad_request", "chat")
    bad(e.req("search.recentAdd", chat="999999")[0], "td", "Chat not found")
    r, _ = e.req("search.recentAdd", chat="-1000000006501"); assert OK(r), r
    r, _ = e.req("search.recentAdd", chat="6004"); assert OK(r), r
    res, _ = find("", "apps"); assert rows(res["recent"]) == [("6004", "Botty", "bot")], res
    res, _ = find("", "channels")
    assert rows(res["recent"]) == [("-1000000006501", "Public channel", "channel"), (CH, "News/Wire: live", "channel")], res
    r, _ = e.req("search.recentClear"); assert OK(r), r
    fail(e, "getTopChats", 400, "TOP_CHATS_OFF")
    res, _ = find(""); assert res == {"top": [], "recent": []}, res
    fail(e, "clearRecentlyFoundChats", 400, "CLEAR_FAILED")
    bad(e.req("search.recentClear")[0], "td", "CLEAR_FAILED")

    # ---- search.messages: 30 a page, `next` is the offset of the following one
    for f in ({}, {"query": ""}, {"query": 1}, {"query": "hello", "offset": 1}):
        bad(e.req("search.messages", **f)[0], "bad_request", "query")
    r, _ = e.req("search.messages", query="hello")
    res = r["result"]
    assert res["next"] == "n2" and [(m["chat"], m["id"], m["name"], m["sender"], m["text"], m["out"]) for m in res["messages"]] == [
        ("-6100", "501", "Family", "Dora", "hello family", False), ("6001", "77", "Dora Dunn", "", "hello Dora", False),
        (CH, "31", "News/Wire: live", "", "hello photo", False), ("-6100", "502", "Family", "Ann", "hello from me", True)], r
    assert res["messages"][2]["photo"] == "/files/cp6310.jpg" and res["messages"][0]["photo"] == "/files/cp6300.jpg" and "photo" not in res["messages"][1] and res["messages"][0]["ts"] == 6000, r
    r, _ = e.req("search.messages", query="hello", offset="n2")
    assert [m["id"] for m in r["result"]["messages"]] == ["78"] and r["result"]["next"] == "", r
    assert e.req("search.messages", query="hello", offset="")[0]["result"]["next"] == "n2"
    assert e.req("search.messages", query="none")[0]["result"] == {"messages": [], "next": ""}
    assert e.req("search.messages", query="ghost")[0]["result"] == {"messages": [], "next": ""}  # its chat is not known
    bad(e.req("search.messages", query="boom")[0], "td", "500")

    # ---- chat.export
    DL = DATA + "/downloads"
    os.makedirs(DL, exist_ok=True)
    def export(chat, **f):
        r, _ = e.req("chat.export", chat=chat, **f)
        assert OK(r), r
        path = r["result"]["path"]
        assert os.path.dirname(path) == DL.replace(os.path.realpath(DATA), "<DATA>") or os.path.dirname(path) in (DL, os.path.realpath(DL)), path
        lines = open(path).read().splitlines(True)
        return os.path.basename(path), [re.sub(r"^\d\d/\d\d/\d\d, \d\d:\d\d - ", "", l) for l in lines]
    bad(e.req("chat.export")[0], "bad_request", "chat")
    bad(e.req("chat.export", chat="999999")[0], "bad_chat", "no such chat")
    name, lines = export("6001")
    assert name == "Telegram Chat with Dora Dunn.txt" and lines == ["Dora Dunn: first\n", "Dora Dunn: hello Dora\n", "You: and you\n"], (name, lines)
    name, lines = export("-6100")  # a group: each sender by name, a service message as the chat list words it, a media with no text
    assert name == "Telegram Chat with Family.txt" and lines == [
        "bob Bell: Location\n", "bob Bell: <Media omitted>\n", "bob Bell: <Media omitted>\n", "bob Bell: Contact: Dan Ed\n", "bob Bell: <Media omitted>\n",
        "Cleo Cruz: <Media omitted>\n", "bob Bell: <Media omitted>\n", "Cleo Cruz: <Media omitted>\n", "Cleo Cruz: <Media omitted>\n",
        "Dora Dunn: Poll: Lunch?\n", "Someone: who am I\n", "News/Wire: live: from the channel\n", "Cleo added Cleo\n", "bob Bell: a caption\n",
        "Dora Dunn: <Media omitted>\n", "You: my last\n", "line two\n"], (name, lines)
    name, lines = export(SG)  # TDLib gives the message `from` itself again
    assert lines == ["bob Bell: a\n", "Dora Dunn: b\n", "bob Bell: c\n"], lines
    name, lines = export(CH)  # a name that is no file name
    assert name == "Telegram Chat with News_Wire_ live.txt" and lines == ["News/Wire: live: a post\n", "News/Wire: live: the view\n"], (name, lines)
    name, lines = export("-6105"); assert name == "Telegram Chat with Tab_sep.txt" and lines == ["Dora Dunn: tab\n"], (name, lines)  # a control character
    name, lines = export("-6104"); assert name == "Telegram Chat with chat.txt" and lines == ["Dora Dunn: nameless\n"], (name, lines)  # no title
    name, lines = export("-1000000006301"); assert name == "Telegram Chat with Quiet.txt" and lines == [], (name, lines)  # no messages
    name, lines = export("6001"); assert len(lines) == 3  # written over
    os.mkdir(DL + "/Telegram Chat with Cleo Cruz.txt")
    bad(e.req("chat.export", chat="6003")[0], "write_failed", "Telegram Chat with Cleo Cruz.txt")
    fail(e, "getChatHistory", 500, "HISTORY_FAILED", 2)  # the second page
    bad(e.req("chat.export", chat="-6100")[0], "td", "HISTORY_FAILED")
    # the connection that asked is gone when the history comes: the walk stops
    c = e.conn()
    c.send({"@": "gone", "cmd": "chat.export", "chat": "-1000000006207"})
    c.s.close()
    end = time.time() + 10
    while "FAKE people slow history answered" not in e.logtext():
        assert time.time() < end
        time.sleep(0.01)
    assert OK(e.req("search.recentClear")[0])
    assert not os.path.exists(DL + "/Telegram Chat with Slow history.txt")
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

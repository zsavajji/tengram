"""A chat's shared media (shared.list, shared.counts), the tabs of its info page: the counts, the page of each tab with the kinds of
its rows written to `messages`, the second page with `before` (it repeats the first one's last message), a tab whose first answer is
empty with a way on (asked again), a chat with nothing, and the errors. The chats are the fake's: 5020 holds the media (fake_requests.cpp),
5021 none and counts of -1, 5099 fails every request."""
from harness import *

OK = lambda r: r["ok"] is True


def td(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]


def bad(e, cmd, code="bad_request", **f):
    r, _ = e.req(cmd, **f)
    assert r["ok"] is False and r["error"]["code"] == code, (cmd, f, r)


def lst(e, chat, tab, **f):
    r, _ = e.req("shared.list", chat=chat, tab=tab, **f)
    assert OK(r), (tab, f, r)
    e.events(0.2)
    return r["result"]


def kinds(e, ids):
    return [e.q("select kind from messages where chat='5020' and id='%s'" % i)[0][0] for i in ids]


DATA = data_dir("data")
e = Eng("28", DATA, ready=True)
try:
    e.events(0.8)
    e.cmd("chatnew 5020 1 Sandbox"); e.cmd("chatnew 5021 1 Quiet")
    e.events(0.5)

    r, _ = e.req("shared.counts", chat="5020")
    assert r["result"] == {"media": 5, "files": 2, "links": 1, "music": 3, "voice": 4}, r
    r, _ = e.req("shared.counts", chat="5021")  # TDLib has no count: -1
    assert r["result"] == {"media": -1, "files": -1, "links": -1, "music": -1, "voice": -1}, r
    bad(e, "shared.counts", "td", chat="5099")
    bad(e, "shared.counts")

    # media: two pages, the second starting with the first one's last message
    assert lst(e, "5020", "media") == {"ids": ["8160", "8150"], "next": "8150"}
    assert kinds(e, ["8160", "8150"]) == ["1", "2"]
    assert lst(e, "5020", "media", before="8150") == {"ids": ["8150", "8140"], "next": ""}
    assert kinds(e, ["8140"]) == ["1"]
    # files: the first answer is empty with a way on, so it is asked again from there
    assert lst(e, "5020", "files") == {"ids": ["8250", "8240"], "next": ""}
    assert kinds(e, ["8250", "8240"]) == ["4", "4"]
    calls = td(e, "searchChatMessages")
    mine = [l for l in calls if "searchMessagesFilterDocument" in l]
    assert len(mine) == 2, calls
    assert "limit = 50" in mine[0] and "from_message_id = 0" in mine[0] and "from_message_id = 8260" in mine[1], mine
    assert lst(e, "5020", "links") == {"ids": ["8550"], "next": ""}
    assert kinds(e, ["8550"]) == ["0"]
    assert lst(e, "5020", "music") == {"ids": ["8350"], "next": ""}
    assert kinds(e, ["8350"]) == ["8"]
    assert lst(e, "5020", "voice") == {"ids": ["8460", "8450"], "next": ""}
    assert kinds(e, ["8460", "8450"]) == ["3", "2"]  # a voice note and a round video
    assert lst(e, "5021", "media") == {"ids": [], "next": ""}
    # empty pages without end: the fifth call is the last, and its way on is the reply's
    assert lst(e, "5021", "links") == {"ids": [], "next": "8995"}
    assert len([l for l in td(e, "searchChatMessages") if "searchMessagesFilterUrl" in l]) == 1 + 5

    bad(e, "shared.list", chat="5020")
    bad(e, "shared.list", chat="5020", tab="other")
    bad(e, "shared.list", chat="5020", tab=3)
    bad(e, "shared.list", chat="5020", tab="media", before=5)
    bad(e, "shared.list", chat="5020", tab="media", before="0")
    bad(e, "shared.list", chat="5020", tab="media", before="x")
    bad(e, "shared.list", tab="media")
    bad(e, "shared.list", "td", chat="5099", tab="media")
    e.stop()
    print("shared ok")
finally:
    e.stop(check=False)

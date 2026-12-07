from harness import *

def login(e):
    assert e.req("link.phone", phone="+39 1")[0]["ok"]
    assert e.req("link.code", code="12345")[0]["ok"]
    e.events(0.6)

def dbq(data, sql):
    p = subprocess.run([DBQ, data + "/chats.db", data + "/db.key", sql], capture_output=True, text=True)
    assert p.returncode == 0, (sql, p.stderr)
    return [l.split("\t") for l in p.stdout.splitlines()]


DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
os.environ["FAKE_LAST2"] = "1000"
OK = lambda r: r["ok"] is True
PAGE = lambda o, n, c, m: {"oldest": o, "newest": n, "count": c, "more": m}
def calls(log, neg=True):
    return [l for l in log.splitlines() if "FAKE getChatHistory" in l and (("offset=-" in l) == neg)]
def rows(e, lo, hi):
    return [int(r[0]) for r in e.q("select id from messages where chat='2' and cast(id as integer) >= %d and cast(id as integer) <= %d order by cast(id as integer)" % (lo, hi))]

# 1. a first run makes the database; then, with the engine stopped, stale rows: 255 and 105 and 405 are not Telegram's
e = Eng("13a", DATA, ready=True); time.sleep(0.5)
e.stop()
for i in (105, 255, 405, 1005):
    dbq(DATA, "insert into messages(chat,id,ts,out,state,kind,text) values('2','%d',1,0,0,0,'stale')" % i)

# 2. validation, before anything reaches TDLib
e = Eng("13b", DATA, ready=True); time.sleep(0.5)
for f in ({}, {"after": "0"}, {"after": "-5"}, {"after": 5}, {"after": "x"}, {"after": ""}, {"after": None}):
    r, _ = e.req("chat.newer", chat="2", **f)
    assert r["ok"] is False and r["error"]["code"] == "bad_request" and "after" in r["error"]["message"], (f, r)
for lim in (0, 101, "x", 1.5, -1, True):
    r, _ = e.req("chat.newer", chat="2", after="100", limit=lim)
    assert r["error"]["code"] == "bad_request" and "1 to 100" in r["error"]["message"], (lim, r)
r, _ = e.req("chat.newer", after="100"); assert r["error"]["code"] == "bad_request", r
r, _ = e.req("chat.newer", chat="999", after="100"); assert r["error"]["code"] == "bad_chat", r
assert not calls(e.logtext()), calls(e.logtext())  # none of these asked TDLib

# 3. nothing newer than the chat's last message: the empty page at once, TDLib not asked (that is the abort's case)
for after in ("1000", "1001", "99999999999"):
    r, _ = e.req("chat.newer", chat="2", after=after)
    assert OK(r) and r["result"] == PAGE("", "", 0, False), (after, r)
assert not calls(e.logtext()), calls(e.logtext())

# 4. a page: the rows are TDLib's from oldest to newest; stale 255 in range goes, 105 and 405 outside it stay
r, evs = e.req("chat.newer", chat="2", after="100", limit=30)
assert OK(r) and r["result"] == PAGE("110", "400", 30, True), r
assert rows(e, 100, 410) == [105] + list(range(110, 401, 10)) + [405], rows(e, 100, 410)  # 255 deleted, 105 and 405 kept
evs += e.events(0.4)
named = {i for ev in evs if ev.get("ev") == "msgs" and ev["chat"] == "2" for i in ev["ids"]}
assert {"255"} | {str(i) for i in range(110, 401, 10)} <= named, sorted(named)
assert "FAKE getChatHistory chat=2 from=100 offset=-30 limit=30" in e.logtext()

# 5. forward to the end, page after page
after, got = "400", []
while True:
    r, _ = e.req("chat.newer", chat="2", after=after, limit=30)
    assert OK(r)
    res = r["result"]
    got.append(res)
    if not res["more"]: break
    after = res["newest"]
assert got == [PAGE("410", "700", 30, True), PAGE("710", "1000", 30, False)], got
r, _ = e.req("chat.newer", chat="2", after="1000"); assert OK(r) and r["result"] == PAGE("", "", 0, False), r
# 405 is below the second page's oldest (410) and 1005 above the last page's newest: both stay
assert rows(e, 400, 1100)[:3] == [400, 405, 410] and rows(e, 990, 1100)[-3:] == [990, 1000, 1005], rows(e, 400, 1100)

# 6. limit 100 from the start: 90 messages exist above 100; the second call is not sent (from reached the last id)
n0 = len(calls(e.logtext()))
r, _ = e.req("chat.newer", chat="2", after="100", limit=100)
assert OK(r) and r["result"] == PAGE("110", "1000", 90, False), r
new = calls(e.logtext())[n0:]
assert len(new) == 1 and "from=100 offset=-99 limit=99" in new[0], new

# 7. the last page by one message; and from one below the last
for after, want in (("990", PAGE("1000", "1000", 1, False)), ("999", PAGE("1000", "1000", 1, False)),
                    ("970", PAGE("980", "1000", 3, False))):
    r, _ = e.req("chat.newer", chat="2", after=after, limit=50)
    assert OK(r) and r["result"] == want, (after, r)

# 8. TDLib's error comes back as td
r, _ = e.req("chat.newer", chat="2", after="777")
assert r["ok"] is False and r["error"]["code"] == "td" and r["error"]["message"].startswith("400 "), r
assert "td error: 400 Message not found" in e.logtext()

# 9. chat.read: upto
def views(): return [l for l in e.logtext().splitlines() if "FAKE viewMessages" in l]
v0 = len(views())
for kw, first in (({}, 1000), ({"upto": "500"}, 500), ({"upto": "1000"}, 1000), ({"upto": "1001"}, 1000), ({"upto": "99999999999"}, 1000)):
    r, _ = e.req("chat.read", chat="2", **kw); assert OK(r), (kw, r)
    time.sleep(0.1)
    assert "chat=2 ids=1 first=%d force=1" % first in views()[-1], (kw, views()[-1])
assert len(views()) == v0 + 5
for bad in ("abc", "0", "-3", "", 500, None, True):
    r, _ = e.req("chat.read", chat="2", upto=bad)
    assert r["ok"] is False and r["error"]["code"] == "bad_request" and "upto" in r["error"]["message"], (bad, r)
r, _ = e.req("chat.read", chat="999", upto="5"); assert r["error"]["code"] == "bad_chat", r
assert len(views()) == v0 + 5
log = e.stop()
assert "FAKE ABORT" not in log
print("neg-offset calls:", len(calls(log)))

# 10. TDLib answers short (7 a call): the engine asks again from the newest it has until it has 30
os.environ["FAKE_NEWER_CHUNK"] = "7"
e = Eng("13c", DATA, ready=True); time.sleep(0.5)
r, _ = e.req("chat.newer", chat="2", after="100", limit=30)
assert OK(r) and r["result"] == PAGE("110", "400", 30, True), r
c = calls(e.logtext())
print("\n".join(c))
assert [l.split("chat=2 ")[1] for l in c] == ["from=100 offset=-30 limit=30", "from=170 offset=-23 limit=23",
        "from=240 offset=-16 limit=16", "from=310 offset=-9 limit=9", "from=380 offset=-2 limit=2"], c
# short answers up to the end: no call from the last id on
r, _ = e.req("chat.newer", chat="2", after="900", limit=100)
assert OK(r) and r["result"] == PAGE("910", "1000", 10, False), r
assert "from=1000" not in "\n".join(calls(e.logtext())), calls(e.logtext())
log = e.stop()
assert "FAKE ABORT" not in log
del os.environ["FAKE_NEWER_CHUNK"]

# 11. the chat's last message is not 1000: from >= last never asks (here the default chat 2 has its newest at 20)
del os.environ["FAKE_LAST2"]
e = Eng("13d", DATA, ready=True); time.sleep(0.5)
for after in ("20", "30", "5000"):
    r, _ = e.req("chat.newer", chat="2", after=after); assert OK(r) and r["result"] == PAGE("", "", 0, False), (after, r)
r, _ = e.req("chat.newer", chat="1", after="10"); assert OK(r) and r["result"] == PAGE("", "", 0, False), r  # last is 10
r, _ = e.req("chat.newer", chat="3", after="1"); print("chat 3, after 1:", r)  # one below its last: TDLib is asked, the fake has no history for it
log = e.stop()
assert "FAKE ABORT" not in log
assert len(calls(log)) == 1 and "chat=3 from=1 offset=-50" in calls(log)[0], calls(log)
print("ALL OK")

from harness import *

def msgs(evs):
    return [(e["chat"], e["ids"]) for e in evs if e.get("ev") == "msgs"]

def ids_of(evs, chat):
    return sorted(sum([i for c, i in msgs(evs) if c == chat], []), key=int)

def login(e):
    assert e.req("link.phone", phone="+39 1")[0]["ok"]
    assert e.req("link.code", code="12345")[0]["ok"]
    e.events(0.6)

def wave_expected(inp):
    n = len(inp) * 8 // 5
    bit = lambda k: (inp[k // 8] >> (k % 8)) & 1
    out = bytearray()
    for i in range(64):
        idx = i * n // 64
        v = sum(bit(idx * 5 + j) << j for j in range(5))
        out.append(v * 100 // 31)
    return out.hex().upper()


class Conn2:
    """A second authenticated connection with its own request/reply."""
    def __init__(self, e):
        info = json.load(open(e.data + "/engine.json"))
        self.s = socket.create_connection(("127.0.0.1", info["port"]))
        self.buf = b""; self.n = 0
        self.s.sendall(json.dumps({"@": "h", "cmd": "hello", "token": info["token"], "proto": 1}).encode() + b"\n")
        self.recv()
    def recv(self, t=3.0):
        end = time.time() + t
        while b"\n" not in self.buf:
            left = end - time.time()
            if left <= 0: return None
            if select.select([self.s], [], [], left)[0]:
                d = self.s.recv(65536)
                if not d: return "EOF"
                self.buf += d
        line, self.buf = self.buf.split(b"\n", 1)
        return json.loads(line)
    def req(self, cmd, **f):
        self.n += 1; id = "c%d" % self.n
        self.s.sendall(json.dumps(dict(f, **{"@": id, "cmd": cmd})).encode() + b"\n")
        evs = []
        while True:
            m = self.recv(5)
            assert m not in (None, "EOF"), cmd
            if m.get("@") == id: return m, evs
            evs.append(m)

def only(evs, name): return [x for x in evs if x.get("ev") == name]

def lines(e): return open(e.logpath).read().splitlines()
def wait_for(e, text, t=3.0):
    end = time.time() + t
    while time.time() < end:
        if any(text in l for l in lines(e)): return
        time.sleep(0.02)
    raise AssertionError("not in the log: " + text + "\n" + "\n".join(lines(e)[-15:]))

DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
try:
    # syncing: with the ready of a fresh login, until the first full load is in chats.db
    e = Eng("40", DATA); time.sleep(0.2)
    assert e.hello["result"]["state"] == "unlinked" and "syncing" not in e.hello["result"]
    assert e.req("link.phone", phone="+39 1")[0]["ok"]
    r, evs = e.req("link.code", code="12345")
    evs += e.events(0.6)
    ready = [x for x in only(evs, "link") if x["state"] == "ready"]
    print("ready events:", ready)
    assert len(ready) == 2 and ready[0].get("syncing") is True and "syncing" not in ready[1], ready
    assert ready[0]["me"] == "123456789012345" and ready[1]["me"] == ready[0]["me"]
    c2 = Conn2(e)
    c2.s.close()
    e.stop()
    # a later start: never
    e = Eng("41", DATA, ready=True)
    evs = e.events(0.8)
    assert not any("syncing" in x for x in only(evs, "link")), evs
    c = Conn2(e); r, _ = c.req("prefs.set", autoPhotos=True); assert r["ok"]
    h = Eng.__dict__
    e.stop()
    print("syncing ok")

    shutil.rmtree(DATA + "p", ignore_errors=True); os.makedirs(DATA + "p")
    open(DATA + "p/prefs.json", "w").write('{"mode":"auto","batchSecs":300,"notifyPreview":true}')   # an older file: the defaults
    e = Eng("42", DATA + "p", ready=True); time.sleep(0.3)
    for f in [{"cacheMB": 10}, {"cacheMB": 513}, {"cacheMB": "64"}, {"cacheMB": 100.5}, {"language": "x" * 17}, {"language": 5},
              {"autoPhotos": "no"}, {"mediaOnMobile": True}, {}]:
        r, _ = e.req("prefs.set", **f)
        assert r["ok"] is False and r["error"]["code"] == "bad_request", (f, r)
    r, _ = e.req("prefs.set", cacheMB=128); assert r["ok"], r
    assert json.load(open(DATA + "p/prefs.json")) == {"mode": "auto", "batchSecs": 300, "nightBatched": False, "nightFrom": 1380, "nightTo": 420, "notifyPreview": True, "hubDeleteChat": False, "ringtone": "", "language": "", "googleKey": "", "cacheMB": 128, "autoNet": "wifi", "autoPhotos": True, "autoVideoMB": 15, "autoFileMB": 3, "galleryPrivate": False, "galleryGroups": False, "galleryChannels": False, "keepMB": 2048}
    r, _ = e.req("prefs.set", language="x" * 16, autoPhotos=False); assert r["ok"]
    e.stop()
    e = Eng("43", DATA + "p", ready=True); time.sleep(0.3)
    r, _ = e.req("prefs.set", notifyPreview=False); assert r["ok"]
    assert json.load(open(DATA + "p/prefs.json")) == {"mode": "auto", "batchSecs": 300, "nightBatched": False, "nightFrom": 1380, "nightTo": 420, "notifyPreview": False, "hubDeleteChat": False, "ringtone": "", "language": "x" * 16, "googleKey": "", "cacheMB": 128, "autoNet": "wifi", "autoPhotos": False, "autoVideoMB": 15, "autoFileMB": 3, "galleryPrivate": False, "galleryGroups": False, "galleryChannels": False, "keepMB": 2048}
    e.stop()
    print("prefs ok")

    shutil.rmtree(DATA + "t", ignore_errors=True)
    e = Eng("44", DATA + "t"); time.sleep(0.2); login(e)
    e.cmd("chatnew 123456789012345 0 Saved"); e.cmd("chatnew 900 0 Botty"); e.cmd("userupd 900 bot"); e.cmd("userupd 1 online 600"); e.events(0.3)
    e.cmd("chataction 2 12 typing"); assert only(e.events(0.3), "typing") == [], "not open: nothing"
    r, evs = e.req("chat.open", chat="2"); assert r["ok"]
    assert only(evs, "presence") == [], "a group has no presence"
    e.cmd("chataction 2 12 typing"); e.cmd("chataction 2 12 voice"); e.cmd("chataction 2 12 cancel"); e.cmd("chataction 2 12 upload")
    # every typing event carries "topic" (0 outside a forum topic)
    t = only(e.events(0.4), "typing")
    assert t == [{"ev": "typing", "chat": "2", "who": "Bob", "on": True, "voice": False, "topic": 0},
                 {"ev": "typing", "chat": "2", "who": "Bob", "on": True, "voice": True, "topic": 0},
                 {"ev": "typing", "chat": "2", "who": "Bob", "on": False, "voice": False, "topic": 0}], t
    e.cmd("otherstatus 12 online 600"); assert only(e.events(0.3), "presence") == []
    # a 1:1 chat: who is empty, presence once at the open and at each change
    r, evs = e.req("chat.open", chat="1"); assert r["ok"]
    evs += e.events(0.2)
    assert only(evs, "presence") == [{"ev": "presence", "chat": "1", "online": True, "lastSeen": 0}], evs
    e.cmd("chataction 1 1 typing"); t = only(e.events(0.3), "typing")
    assert t == [{"ev": "typing", "chat": "1", "who": "", "on": True, "voice": False, "topic": 0}], t
    e.cmd("otherstatus 1 offline"); p = only(e.events(0.3), "presence")
    assert p == [{"ev": "presence", "chat": "1", "online": False, "lastSeen": 1000}], p
    e.cmd("otherstatus 1 online 600"); p = only(e.events(0.3), "presence")
    assert p == [{"ev": "presence", "chat": "1", "online": True, "lastSeen": 0}], p
    # not our own Saved Messages, not a bot's chat
    for chat in ("123456789012345", "900"):
        r, evs = e.req("chat.open", chat=chat); assert r["ok"], r
        assert only(evs + e.events(0.2), "presence") == [], chat
        e.req("chat.close", chat=chat)
    # after chat.close nothing more
    r, _ = e.req("chat.close", chat="1"); assert r["ok"]
    e.cmd("chataction 1 1 typing"); e.cmd("otherstatus 1 offline")
    assert only(e.events(0.4), "typing") + only(e.events(0.1), "presence") == []
    e.req("chat.close", chat="2")
    # a connection that closes closes what it opened
    b = Conn2(e)
    r, _ = b.req("chat.open", chat="2"); assert r["ok"]
    r, _ = b.req("chat.open", chat="1"); assert r["ok"]
    e.events(0.3)
    e.cmd("chataction 2 12 typing"); t = only(e.events(0.3), "typing")      # e is not the opener: it still hears of it
    assert len(t) == 1 and t[0]["chat"] == "2", t
    n = sum(1 for l in lines(e) if "FAKE closeChat 1" in l)
    b.s.close(); wait_for(e, "closed")
    wait_for(e, "FAKE closeChat 2")
    time.sleep(0.3)
    e.cmd("chataction 2 12 typing"); e.cmd("chataction 1 1 typing"); e.cmd("otherstatus 1 online 300")
    assert only(e.events(0.5), "typing") + only(e.events(0.1), "presence") == []
    assert sum(1 for l in lines(e) if "FAKE closeChat 1" in l) == n + 1
    # two UIs (the app and the Hub card) with chat 2 open: each holds one of TDLib's opens, however often it asks. The card
    # opens twice and closes twice (minimised, then its page goes): one close reaches TDLib, and the chat stays open for e.
    card = Conn2(e)
    opens = lambda: sum(1 for l in lines(e) if "FAKE openChat 2" in l)
    closes = lambda: sum(1 for l in lines(e) if "FAKE closeChat 2" in l)
    o, n = opens(), closes()
    r, _ = e.req("chat.open", chat="2"); assert r["ok"]
    r, _ = card.req("chat.open", chat="2"); assert r["ok"]
    r, _ = card.req("chat.open", chat="2"); assert r["ok"]          # a page again: no second open
    assert opens() == o + 2, opens()
    for _ in range(2):
        r, _ = card.req("chat.close", chat="2"); assert r["ok"]
    assert closes() == n + 1, closes()
    e.cmd("chataction 2 12 typing"); t = only(e.events(0.3), "typing")      # still open for e
    assert len(t) == 1 and t[0]["chat"] == "2", t
    r, _ = e.req("chat.close", chat="2"); assert r["ok"]
    assert closes() == n + 2, closes()
    # a connection that goes closes its own open only: the other's stays
    r, _ = e.req("chat.open", chat="2"); assert r["ok"]
    r, _ = card.req("chat.open", chat="2"); assert r["ok"]
    card.s.close(); time.sleep(0.3)
    assert closes() == n + 3, closes()
    e.cmd("chataction 2 12 typing"); t = only(e.events(0.3), "typing")
    assert len(t) == 1, t
    r, _ = e.req("chat.close", chat="2"); assert r["ok"]
    assert closes() == n + 4, closes()
    print("typing, presence ok")

    def send(text, mentions, **f):
        return e.req("msg.send", chat="1", text=text, mentions=mentions, **f)
    for bad in ("x", [5], [{"jid": "1"}], [{"name": "A"}], [{"jid": 1, "name": "A"}], [{"jid": "1", "name": 5}]):
        r, _ = send("hi", bad); assert r["ok"] is False and r["error"]["code"] == "bad_request", (bad, r)
    def entities():
        return [l for l in lines(e) if "FAKE sendMessage" in l][-1].split("entities=")[1]
    # an emoji (two UTF-16 units) before the names; given out of order, sent sorted
    r, _ = send("\U0001F600 hi @Ann and @Bob!", [{"jid": "11", "name": "Bob"}, {"jid": "12", "name": "Ann"}]); assert r["ok"], r
    assert entities() == "6:4:12,15:4:11,", entities()
    # a name that is not in the text, a jid that is not a user id: skipped; the same name twice: two places
    r, _ = send("@Ann @Ann @Zed", [{"jid": "1", "name": "Ann"}, {"jid": "2", "name": "Ann"}, {"jid": "3", "name": "Zed"},
                                   {"jid": "4", "name": "Nobody"}, {"jid": "abc", "name": "Ann"}, {"jid": "-5", "name": "Ann"}, {"jid": "6", "name": ""}])
    assert r["ok"] and entities() == "0:4:1,5:4:2,10:4:3,", entities()
    r, _ = send("@Ann", [{"jid": "1", "name": "Ann"}, {"jid": "2", "name": "Ann"}]); assert r["ok"] and entities() == "0:4:1,", entities()
    r, _ = e.req("msg.send", chat="1", text="no mentions"); assert r["ok"] and entities() == "", entities()
    r, _ = send("empty list", []); assert r["ok"] and entities() == ""
    # a three-byte character counts one unit, a four-byte one two
    r, _ = send("€\U0001F600@Ann", [{"jid": "7", "name": "Ann"}]); assert r["ok"] and entities() == "3:4:7,", entities()
    print("mentions ok")

    # forwarded and spoiler in extra
    def x(mid):
        r = e.q("select ifnull(extra,'NULL') from messages where chat='1' and id='%d'" % mid)[0][0]
        return None if r == "NULL" else json.loads(r)
    for i, (kind, want) in enumerate([("fwd:photospoiler", {"spoiler": True, "forwarded": True}), ("videospoiler", {"spoiler": True, "ent": [[0, 1, "b"]]}),
                                      ("animspoiler", {"gif": True, "spoiler": True}), ("fwd:text plain", {"forwarded": True}),
                                      ("fwd:textent", {"forwarded": True, "ent": [[0, 4, "b"], [5, 4, "a", "http://x.org/"], [10, 4, "m", "11"]]}),
                                      ("fwd:textentlink", {"title": "Site title", "forwarded": True, "ent": [[0, 3, "b"]]}),
                                      ("fwd:docent", {"caption": "doc caption", "forwarded": True, "ent": [[0, 3, "u"]]}), ("photo cap", None),
                                      ("fwdfrom:text named", {"forwarded": True, "fwdName": 'Zoë "Z"'})]):
        mid = 9500 + i
        e.cmd("newmsg 1 %d 11 0 0 %s" % (mid, kind)); e.events(0.15)
        got = x(mid)
        assert got == want, (kind, got, want)
    print("forwarded, spoiler ok")
    e.stop()
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    for f in sorted(os.listdir(HERE)):
        if f.startswith("eng-4") and f.endswith(".log") and os.path.getmtime(os.path.join(HERE, f)) > time.time() - 120:
            print("=====", f); print("\n".join(open(os.path.join(HERE, f)).read().splitlines()[-20:]))
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

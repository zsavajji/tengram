from harness import *

Eng.pop_newest = True  # its asserts compare {oldest, count, more}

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

C = "select kind, ifnull(replace(text, char(10), '|'),'NULL'), ifnull(duration,'NULL'), ifnull(width,'NULL'), ifnull(height,'NULL'), ifnull(size,'NULL'), media_state, ifnull(path,'NULL'), played, ifnull(extra,'NULL'), case when thumb is null then 'NULL' else hex(thumb) end, case when waveform is null then 'NULL' else hex(waveform) end from messages where chat='%s' and id='%s'"

DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
try:
    e = Eng("4", DATA)
    time.sleep(0.2)
    # ---- unlinked, before the login
    for cmd, f in [("chat.open", {"chat": "1"}), ("chat.history", {"chat": "1", "before": "5"}), ("chat.close", {"chat": "1"}),
                   ("chat.read", {"chat": "1"}), ("chat.typing", {"chat": "1", "on": True}),
                   ("chat.set", {"chat": "1", "pin": True}), ("msg.send", {"chat": "1", "text": "x"})]:
        r, _ = e.req(cmd, **f)
        assert r["ok"] is False and r["error"]["code"] == "unlinked", (cmd, r)
    print("unlinked ok")
    login(e)
    assert e.q("pragma user_version") == [[str(SCHEMA)]]  # CHANGED: was [["3"]]; schema 11 now (db.cpp create_schema)
    assert "sig" in [r[1] for r in e.q("select cid, name from pragma_table_info('messages')")]

    # ---- bad requests
    for cmd, f in [("chat.open", {}), ("chat.open", {"chat": 5}), ("chat.open", {"chat": "12x"}), ("chat.open", {"chat": "99999999999999999999"}),
                   ("chat.open", {"chat": ""}), ("chat.open", {"chat": "-"}), ("chat.history", {"chat": "2"}), ("chat.history", {"chat": "2", "before": "abc"}),
                   ("chat.history", {"chat": "2", "before": "5", "limit": 0}), ("chat.history", {"chat": "2", "before": "5", "limit": 101}),
                   ("chat.history", {"chat": "2", "before": "5", "limit": "x"}), ("chat.typing", {"chat": "2"}), ("chat.typing", {"chat": "2", "on": "yes"}),
                   ("chat.set", {"chat": "2"}), ("chat.set", {"chat": "2", "pin": "yes"}), ("chat.set", {"chat": "2", "mute": -2}), ("chat.set", {"chat": "2", "mute": "5"}),
                   ("msg.send", {"chat": "2"}), ("msg.send", {"chat": "2", "text": ""}), ("msg.send", {"chat": "2", "text": 5}),
                   ("msg.send", {"chat": "2", "text": "x", "quote": "abc"}), ("msg.send", {"chat": "2", "text": "x", "quote": 5})]:
        r, _ = e.req(cmd, **f)
        assert r["ok"] is False and r["error"]["code"] == "bad_request", (cmd, f, r)
    r, _ = e.req("chat.open", chat="999"); assert r["error"]["code"] == "bad_chat", r
    r, _ = e.req("chat.read", chat="999"); assert r["error"]["code"] == "bad_chat", r
    r, _ = e.req("chat.set", chat="999", mute=0); assert r["error"]["code"] == "bad_chat", r
    print("bad requests ok")

    # ---- a new message: a row and an event; the same again: nothing
    e.cmd("newmsg 2 2000 12 0 0 text hello"); evs = e.events()
    assert msgs(evs) == [("2", ["2000"])], evs
    r = e.q("select sender, sender_name, kind, text, state, out, ts, quote_id, quote_preview, edited from messages where chat='2' and id='2000'")
    assert r == [["12", "Bob Brown", "0", "hello", "0", "0", "6000", "NULL", "NULL", "0"]], r
    sig = e.q("select sig from messages where chat='2' and id='2000'")
    assert sig[0][0] != "NULL"
    wal = e.data + "/chats.db-wal"; wal_size = os.path.getsize(wal)
    e.cmd("newmsg 2 2000 12 0 0 text hello"); evs = e.events()
    assert msgs(evs) == [] and os.path.getsize(wal) == wal_size, evs
    assert e.q("select sig from messages where chat='2' and id='2000'") == sig
    print("new message, identical message ok")
    e.cmd("newmsg 2 2000 12 0 0 text changed"); evs = e.events()
    assert msgs(evs) == [("2", ["2000"])] and e.q("select text from messages where chat='2' and id='2000'") == [["changed"]]
    # quote, private chat has no sender
    e.cmd("newmsg 2 2001 12 0 2000 text second"); e.events()
    assert e.q("select quote_id, quote_preview from messages where chat='2' and id='2001'") == [["2000", "changed"]]
    e.cmd("newmsg 1 3000 11 0 0 text hi"); e.events()
    assert e.q("select ifnull(sender,'NULL'), ifnull(sender_name,'NULL') from messages where chat='1' and id='3000'") == [["NULL", "NULL"]]

    # ---- every content kind
    kinds = [
        ("textlink", "", ["0", "see this", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"title": "Site title", "desc": "Site desc", "url": "http://example.org/"}, "NULL", "NULL"]),
        ("photo cap", "", ["1", "cap", "NULL", "800", "600", "55555", "2", "/files/p302.jpg", "0", None, "FFD86D696E69", "NULL"]),
        ("photo", "", ["1", "NULL", "NULL", "800", "600", "55555", "2", "/files/p302.jpg", "0", None, "FFD86D696E69", "NULL"]),
        ("video", "", ["2", "vcap", "12", "640", "480", "9999", "1", "NULL", "0", None, "FFD86D696E69", "NULL"]),
        ("anim", "", ["2", "NULL", "3", "320", "240", "777", "2", "/files/g341.mp4", "0", {"gif": True}, "NULL", "NULL"]),
        ("vnote", "", ["2", "NULL", "7", "240", "240", "4242", "1", "NULL", "1", None, "FFD86D696E69", "NULL"]),
        ("wave", "", ["3", "NULL", "9", "NULL", "NULL", "500", "2", "/files/v321.oga", "0", None, "NULL", wave_expected(bytes((i * 37 + 11) & 0xFF for i in range(100)))]),
        ("docfull", "", ["4", "report.pdf", "NULL", "NULL", "NULL", "123456", "1", "NULL", "0", {"caption": "doc cap"}, "FFD86D696E69", "NULL"]),
        ("stickerwebp", "", ["5", "NULL", "NULL", "512", "512", "20000", "1", "NULL", "0", {"emoji": "\U0001F600"}, "NULL", "NULL"]),
        ("stickertgs", "", ["5", "NULL", "NULL", "512", "512", "20000", "1", "NULL", "0", {"emoji": "\U0001F600", "animated": True}, "NULL", "NULL"]),
        ("audiofull", "", ["8", "NULL", "200", "NULL", "NULL", "3000000", "1", "NULL", "0", {"title": "Song", "performer": "Perf"}, "NULL", "NULL"]),
        ("loc", "", ["9", "NULL", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"lat": 45.4642, "lon": 9.19}, "NULL", "NULL"]),
        ("venue", "", ["9", "Bar|Via 1", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"lat": -1.5, "lon": 2.25}, "NULL", "NULL"]),
        ("contactfull", "", ["10", "Dan Ed", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"contacts": [{"name": "Dan Ed", "tel": ["+391234"]}]}, "NULL", "NULL"]),
        ("pollone", "", ["11", "Lunch?", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"options": ["Pizza", "Pasta"], "max": 1, "votes": [0, 0], "mine": [], "voted": 0, "fixed": True}, "NULL", "NULL"]),  # CHANGED: votes, mine, voted, fixed added to a poll's extra (3f24fdc); fixed: the fake's poll does not allow revoting
        ("pollmulti", "", ["11", "Lunch?", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"options": ["Pizza", "Pasta"], "max": 0, "votes": [0, 0], "mine": [], "voted": 0, "fixed": True}, "NULL", "NULL"]),  # CHANGED: as pollone
        ("callok", "", ["13", "video_call", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", {"secs": 65}, "NULL", "NULL"]),
        ("call", "", ["13", "missed_call", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", None, "NULL", "NULL"]),
        ("callvideomissed", "", ["13", "missed_video_call", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", None, "NULL", "NULL"]),
        ("title New", "", ["6", "Bob changed the name to New", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", None, "NULL", "NULL"]),
        ("dice", "", ["7", "Message", "NULL", "NULL", "NULL", "NULL", "0", "NULL", "0", None, "NULL", "NULL"]),
    ]
    for i, (kind, _, want) in enumerate(kinds):
        mid = 4000 + i
        e.cmd("newmsg 2 %d 12 0 0 %s" % (mid, kind)); e.events(0.15)
        got = e.q(C % ("2", mid))
        assert len(got) == 1, (kind, got)
        got = got[0]
        extra = got[9]
        got[9] = None if extra == "NULL" else json.loads(extra)
        assert got == want, (kind, got, want)
    print("%d content kinds ok" % len(kinds))
    # the waveform on a known input
    w = e.q("select hex(waveform), length(waveform) from messages where chat='2' and id='%d'" % (4000 + 6))[0]
    assert w[1] == "64" and all(0 <= int(w[0][i:i+2], 16) <= 100 for i in range(0, 128, 2)), w

    # ---- msg.send: the row is there when the reply comes, with a temporary id; success replaces it
    r, evs = e.req("msg.send", chat="1", text="hi there", quote="3000")
    assert r == {"@": r["@"], "ok": True, "result": {"id": "7000"}}, r
    assert ("1", ["7000"]) in msgs(evs), evs                      # the event came before the reply
    assert e.q("select out, state, kind, text, quote_id, quote_preview from messages where chat='1' and id='7000'") == [["1", "0", "0", "hi there", "3000", "hi"]]
    assert "FAKE sendMessage chat=1 text=hi there reply=3000 clear_draft=1" in e.logtext()
    e.cmd("sendok"); evs = e.events()
    assert msgs(evs) == [("1", ["7000", "7001"])], evs
    assert e.q("select id, state from messages where chat='1' and id in ('7000','7001')") == [["7001", "1"]]
    # read-outbox: sent (1) becomes read (3) up to the id, the others stay
    for i in (7101, 7102, 7103):
        e.cmd("newmsg 1 %d 99 1 0 text a%d" % (i, i))
    e.events()
    e.cmd("readout 1 7102"); evs = e.events()
    assert ids_of(evs, "1") == ["7001", "7101", "7102"], evs
    assert e.q("select id, state from messages where chat='1' and out=1 order by cast(id as integer)") == [["7001", "3"], ["7101", "3"], ["7102", "3"], ["7103", "1"]]
    # failure: the row stays, state 4
    r, evs = e.req("msg.send", chat="1", text="again")
    e.cmd("sendfail"); evs = e.events()
    # CHANGED: the failed message has a new id (7001, as TDLib's fail_send_message gives it) and the temporary row 7000 is gone (updateMessageSendFailed, messages.cpp 'swapped')
    assert e.q("select id, state from messages where chat='1' and id in ('7000','7001') order by id") == [["7001", "4"]], evs
    print("msg.send, send succeeded, failed, read-outbox ok")
    # the engine never logs message text
    log = e.logtext()
    assert all("hi there" not in l and "again" not in l for l in log.splitlines() if not l.startswith("FAKE")), "text in the log"

    # ---- edit: one getMessage, the row and, for the last message, the chat's preview
    e.cmd("newmsg 2 20 12 0 0 text original"); e.events()
    before = e.logtext().count("FAKE getMessage")
    e.cmd("edit 2 20 edited text"); evs = e.events(0.5)
    assert e.logtext().count("FAKE getMessage") == before + 1
    assert ids_of(evs, "2") == ["20"], evs
    assert e.q("select text, edited from messages where chat='2' and id='20'") == [["edited text", "1"]]
    assert e.q("select last_preview from chats where jid='2'") == [["Bob: edited text"]]
    assert any(x.get("ev") == "chats" and "2" in x["jids"] for x in evs)
    e.cmd("edit 2 5555 nothing"); e.events(0.4)
    assert e.logtext().count("FAKE getMessage") == before + 1           # no row: no request
    print("edit ok")

    # ---- deletes: permanent only
    e.cmd("delete 2 0 2001"); evs = e.events()
    assert msgs(evs) == [] and e.q("select count(*) from messages where chat='2' and id='2001'") == [["1"]]
    e.cmd("delete 2 1 2000 2001 4242"); evs = e.events()
    assert msgs(evs) == [("2", ["2000", "2001"])], evs
    assert e.q("select count(*) from messages where chat='2' and id in ('2000','2001')") == [["0"]]
    e.cmd("newmsg 2 2001 12 0 0 text back"); e.events()             # for the chat.open test below
    print("deletes ok")

    # ---- played
    e.cmd("newmsg 1 3100 11 0 0 wave"); e.events()
    e.cmd("opened 1 3100"); evs = e.events()
    # CHANGED: one event, now two: the opened op's, then the refresh's (updateMessageContentOpened also refreshes the row, for extra.expiresAt, and the op leaves sig NULL so the refresh writes)
    assert msgs(evs) == [("1", ["3100"])] * 2 and e.q("select played from messages where chat='1' and id='3100'") == [["1"]], evs
    e.cmd("opened 1 3100"); assert msgs(e.events()) == []

    # ---- chat.open: history that comes as 1, then 49, then 30 messages
    e.q("insert into messages(chat,id,ts,out,state,kind,text) values('2','995',1,0,0,0,'stale')")
    e.q("insert into messages(chat,id,ts,out,state,kind,text) values('2','5',1,0,0,0,'old')")
    r, evs = e.req("chat.open", chat="2")
    assert r["ok"] and r["result"] == {"oldest": "510", "count": 50, "more": True}, r
    log = e.logtext()
    assert "FAKE getChat 2" in log and "FAKE openChat 2" in log
    calls = [l for l in log.splitlines() if "FAKE getChatHistory chat=2" in l]
    print("history calls:", [l.split("from=")[1] for l in calls])
    assert [l.split(" ")[3:5] for l in calls[:3]] == [["from=0", "offset=0"], ["from=1000", "offset=0"], ["from=800", "offset=0"]]
    ids = ids_of(evs, "2")
    # CHANGED: 2001 (a row above the page's newest message, 1000) is no longer erased by chat.open: it came from an update after TDLib's
    # first answer, and the page can't speak for it (requests.cpp finish(), 2026-11-25: "upper = newest + 1"); 995 below it still goes.
    assert "995" in ids and "2001" not in ids and "5" not in ids and "20" not in ids, ids
    assert e.q("select count(*) from messages where chat='2' and cast(id as integer) between 510 and 1000") == [["50"]]  # the rows are there when the reply is
    assert e.q("select count(*) from messages where chat='2' and id in ('995','2001')") == [["1"]]
    assert e.q("select id from messages where chat='2' and id in ('995','2001')") == [["2001"]]
    assert e.q("select count(*) from messages where chat='2' and id in ('5','20')") == [["2"]]
    # the same again: nothing changes, the reply still comes
    r, evs = e.req("chat.open", chat="2")
    assert r["result"] == {"oldest": "510", "count": 50, "more": True} and msgs(evs) == [], (r, evs)
    print("chat.open ok")

    # ---- chat.history: older than 510, then nothing older
    r, evs = e.req("chat.history", chat="2", before="510", limit=30)
    assert r["ok"] and r["result"] == {"oldest": "210", "count": 30, "more": True}, r
    assert e.q("select count(*) from messages where chat='2' and cast(id as integer) between 210 and 509") == [["30"]]
    assert e.q("select count(*) from messages where chat='2' and id='5'") == [["1"]]
    r, evs = e.req("chat.history", chat="2", before="10")
    assert r["ok"] and r["result"] == {"oldest": "", "count": 0, "more": False}, r
    r, evs = e.req("chat.history", chat="2", before="1000")           # limit defaults to 50
    assert r["result"]["count"] == 50 and r["result"]["oldest"] == "500", r
    print("chat.history ok")

    # ---- close, read, typing
    r, _ = e.req("chat.close", chat="2"); assert r["ok"]
    assert "FAKE closeChat 2" in e.logtext()
    r, _ = e.req("chat.read", chat="2"); assert r["ok"]
    assert "FAKE viewMessages chat=2 ids=1 first=20 force=1" in e.logtext()
    e.cmd("nolast 4"); e.events()
    n = e.logtext().count("FAKE viewMessages")
    r, _ = e.req("chat.read", chat="4"); assert r["ok"] and e.logtext().count("FAKE viewMessages") == n
    r, _ = e.req("chat.typing", chat="2", on=True); assert r["ok"]
    r, _ = e.req("chat.typing", chat="2", on=False); assert r["ok"]
    log = e.logtext()
    assert "FAKE sendChatAction chat=2 typing" in log and "FAKE sendChatAction chat=2 cancel" in log

    # ---- chat.set: several fields, one reply
    r, _ = e.req("chat.set", chat="1", pin=True, archive=True, mute=-1); assert r["ok"], r
    assert e.recv(0.4) is None                                      # no second reply
    log = e.logtext()
    assert "FAKE toggleChatIsPinned chat=1 1" in log and "FAKE addChatToList chat=1 archive" in log
    assert "FAKE setChatNotificationSettings chat=1 use_default=0 mute_for=2147483647" in log
    until = int(time.time()) + 3600
    r, _ = e.req("chat.set", chat="1", mute=until); assert r["ok"]
    mute_line = [l for l in e.logtext().splitlines() if "setChatNotificationSettings chat=1 use_default=0 mute_for=" in l][-1]
    assert 3590 <= int(mute_line.split("mute_for=")[1].split()[0]) <= 3600, mute_line
    r, _ = e.req("chat.set", chat="1", mute=0, archive=False, unread=True); assert r["ok"]
    assert "mute_for=0" in [l for l in e.logtext().splitlines() if "setChatNotificationSettings" in l][-1]
    assert "FAKE addChatToList chat=1 main" in e.logtext() and "FAKE toggleChatIsMarkedAsUnread chat=1 1" in e.logtext()
    r, _ = e.req("chat.set", chat="4", pin=True, unread=True)       # the fake refuses the unread
    assert r["ok"] is False and r["error"] == {"code": "td", "message": "400 CHAT_UNREAD_FAILED"}, r
    assert e.recv(0.4) is None
    print("chat.close, read, typing, set ok")

    # ---- events of at most 200 ids
    e.cmd("burstmsgs 2 450"); evs = e.events(0.5)
    sizes = [len(i) for c, i in msgs(evs) if c == "2"]
    assert sorted(sizes) == [50, 200, 200], sizes
    print("msgs events split ok:", sizes)
    # a message of a chat the mirror has not heard of is still a row (no sender columns)
    log = e.stop()
    assert "stopped" in log
    print("ALL OK (run 1)")

    # ---- a version-1 file is rebuilt
    e = Eng("5", DATA, ready=True)
    e.events(0.5)  # harness: wait for quiet, so that the stop does not cut the start-up at a different point each run
    e.stop()
    e.q("pragma user_version = 1") if False else None
    subprocess.run([DBQ, DATA + "/chats.db", DATA + "/db.key", "pragma user_version=1"], check=True, capture_output=True)
    e = Eng("6", DATA, ready=True)
    e.events(0.5)  # harness: wait for quiet (was a sleep of 0.3)
    assert e.q("pragma user_version") == [[str(SCHEMA)]]  # CHANGED: was [["3"]]; schema 11 now (db.cpp create_schema)
    assert "user_version 1 is not ours" in e.logtext()
    e.stop()
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    for f in sorted(os.listdir(HERE)):
        if f.startswith("eng-4") and f.endswith(".log"):
            print("=====", f); print("\n".join(open(os.path.join(HERE, f)).read().splitlines()[-40:]))
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

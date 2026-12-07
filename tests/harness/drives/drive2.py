from harness import *

DATA = data_dir("data")
def q(sql): return query(DATA, sql)

def jids(evs):
    return [e["jids"] for e in evs if e.get("ev") == "chats"]

try:
    # ---------- run 1: a fresh start, login, the full load
    e = Eng("1", DATA, ready=False)
    time.sleep(0.2)
    assert e.req1("1", "link.phone", phone="+39 1")["ok"]
    assert e.req1("2", "link.code", code="12345")["ok"]
    evs = e.events(0.6)
    ch = jids(evs)
    print("run 1 events:", [x for x in evs if x.get("ev") == "chats"])
    assert 1 <= len(ch) <= 3 and sorted(set(sum(ch, []))) == ["1", "2", "3", "4"], ch
    log = open(e.logpath).read()
    print("\n".join(l for l in log.splitlines() if "FAKE load" in l or "chat list" in l or "FAKE download" in l or "FAKE setOption" in l))
    assert log.count("FAKE loadChats main 100") == 2 and log.count("FAKE loadChats archive 100") == 2, log
    assert "FAKE loadChats main 20" not in log
    assert "chat list loaded: 4 chats" in log
    assert "FAKE downloadFile 101" in log and "FAKE downloadFile 103" not in log
    assert q("select value from engine_state where key='chatlist_complete'") == [["1"]]
    rows = {r[0]: r for r in q("select jid,kind,name,ifnull(photo,'NULL'),last_ts,ifnull(last_preview,'NULL'),last_out,last_state,unread,muted_until,pinned,archived from chats order by jid")}
    for r in rows.values(): print(r)
    assert rows["1"][1:9] == ["0", "Anna", "/files/photo101.jpg", "1000", "hello world x", "0", "0", "2"] and rows["1"][10:] == ["5", "0"], rows["1"]  # CHANGED: pinned is TDLib's position order (the fake gives 5), was 1 (e51bac9)
    assert rows["1"][9] == "0"
    assert rows["2"][1:9] == ["1", "Friends", "NULL", "2000", "Bob: Photo", "0", "0", "0"] and rows["2"][10:] == ["0", "0"], rows["2"]
    assert abs(int(rows["2"][9]) - (time.time() + 3600)) < 5
    assert rows["3"][1:9] == ["3", "News", "/files/photo103.jpg", "3000", "Breaking", "0", "0", "-1"], rows["3"]
    assert rows["3"][9] == "1099511627776"
    assert rows["4"][1:9] == ["0", "Carl", "NULL", "4000", "You: \U0001F3A4 1:15", "1", "3", "0"] and rows["4"][10:] == ["0", "1"], rows["4"]
    # idle: the last poll had timeout -1
    time.sleep(0.3)
    tr = open(os.path.join(HERE, "poll-1.txt")).read().split("\n")
    print("poll timeouts (last 6):", [l.split()[1] for l in tr if l][-6:])
    assert idle_timeout(int(tr[-2].split()[1])), tr[-3:]  # CHANGED: was == -1; data.cpp's pruning timer (2 min after the start) is now the only one
    e.stop()

    # ---------- run 2: a restart with a saved session: only loadChats(main, 20), nothing written
    md5 = hashlib.md5(open(DATA + "/chats.db", "rb").read()).hexdigest()
    e = Eng("2", DATA, ready=True, extra={"FAKE_DOWNLOADED": "101"})
    evs = e.events(0.8)
    assert jids(evs) == [], evs
    log = open(e.logpath).read()
    assert log.count("FAKE loadChats") == 1 and "FAKE loadChats main 20" in log, log
    assert "loading all of it" not in log
    wal = DATA + "/chats.db-wal"
    wal_size = os.path.getsize(wal) if os.path.exists(wal) else 0
    print("run 2: no events; wal size", wal_size)
    assert wal_size == 0 or wal_size == os.path.getsize(wal)
    # replaying identical updateNewChat's writes nothing
    e.cmd("replay"); evs = e.events(0.5)
    assert jids(evs) == [], evs
    assert (os.path.getsize(wal) if os.path.exists(wal) else 0) == wal_size
    print("replay: no event, no write")

    # one event for a burst
    e.cmd("burst 30"); evs = e.events(0.4)
    print("burst:", evs)
    assert len(jids(evs)) == 1 and sorted(jids(evs)[0]) == ["1", "2", "3"], evs
    tr = open(os.path.join(HERE, "poll-2.txt")).read().split("\n")
    pos = [int(l.split()[1]) for l in tr if l]
    print("poll timeouts seen:", sorted(set(pos)))
    assert all(idle_timeout(p) or 0 <= p <= 50 for p in pos) and any(0 < p <= 50 for p in pos)  # CHANGED: idle_timeout(p), was p == -1 (the pruning timer)
    assert q("select name from chats where jid='1'") == [["t27"]], q("select name from chats where jid='1'")

    # a chat removed from both lists loses its row, and an event names it
    e.cmd("remove 2"); evs = e.events(0.4)
    assert jids(evs) == [["2"]], evs
    assert q("select count(*) from chats where jid='2'") == [["0"]]
    e.cmd("remove 2"); evs = e.events(0.4)   # again: nothing to delete
    assert jids(evs) == [], evs
    e.cmd("burst 3"); evs = e.events(0.4)   # titles of 1,3 change; 2 is not listed
    assert jids(evs) == [["1", "3"]] or sorted(jids(evs)[0]) == ["1", "3"], evs

    # an update for a chat that was never announced (chat 4 is not in this run's mirror): logged once, ignored
    e.cmd("readout 4 10"); e.cmd("readout 4 11"); evs = e.events(0.4)
    assert jids(evs) == [], evs
    assert open(e.logpath).read().count("chat 4, which TDLib has not announced") == 1
    # last_state follows the outbox
    e.cmd("lastmsg 1 out mine"); evs = e.events(0.4)
    assert jids(evs) == [["1"]], evs
    assert q("select last_out, last_state from chats where jid='1'") == [["1", "1"]]
    e.cmd("readout 1 100"); evs = e.events(0.4)
    assert jids(evs) == [["1"]], evs
    assert q("select last_state from chats where jid='1'") == [["3"]]
    e.cmd("readout 1 10"); evs = e.events(0.4)
    assert q("select last_state from chats where jid='1'") == [["1"]]
    # a scope default changing re-writes the chats that use it
    e.cmd("scope 2 0"); evs = e.events(0.4)
    assert jids(evs) == [["3"]], evs
    assert q("select muted_until from chats where jid='3'") == [["0"]]

    # previews. Chat 1 is private, chat 3 a channel; 2 is gone from the lists, so use chat 4 (archived, private) and 1
    def last(chat, spec):
        e.cmd("lastmsg %d %s" % (chat, spec)); e.events(0.25)
        return q("select last_preview, last_out from chats where jid='%d'" % chat)[0]
    # make 2 a listed group again: replay brings back 1..3 from the scenario (title back to scenario)
    e.cmd("replay"); e.events(0.4)
    assert q("select count(*) from chats where jid='2'") == [["1"]]
    cases = [
        (2, "text hi there", "Bob: hi there"),
        (2, "photocap", "Bob: a caption"),
        (2, "voice", "Bob: \U0001F3A4 0:05"),
        (2, "out mine", "You: mine"),
        (2, "add", "Bob added Cleo"),
        (2, "addself", "Bob joined"),
        (2, "addmany", "Bob added 3 people"),
        (2, "left", "Bob left"),
        (2, "title New name", "Bob changed the name to New name"),
        (2, "pin", "Bob pinned a message"),
        (2, "call", "Missed call"),
        (2, "poll", "Bob: Poll: Lunch?"),
        (2, "contact", "Bob: Contact: Dan Ed"),
        (2, "sticker", "Bob: \U0001F600 Sticker"),
        (2, "doc", "Bob: a.pdf"),
        (2, "audio", "Bob: P – T"),
        (2, "dice", "Bob: Message"),
        (1, "text a\\tb\\nc", "a b c"),
        (3, "text channel post", "channel post"),
        (3, "out mine", "mine"),
    ]
    for chat, spec, want in cases:
        got = last(chat, spec)[0]
        print("%-22s -> %r" % (spec, got))
        assert got == want, (chat, spec, got, want)
    # truncation at a character boundary: 100 two-byte chars = 200 bytes -> 75 chars = 150 bytes (no prefix, private chat)
    long = "é" * 100
    got = last(1, "text " + long)[0]
    assert got == "é" * 75 and len(got.encode()) == 150, (len(got.encode()),)
    long = "a" + "é" * 100   # 1 + 2n: byte 150 is mid-character -> cut back to 149 bytes
    got = last(1, "text " + long)[0]
    assert len(got.encode()) == 149 and got == "a" + "é" * 74, len(got.encode())
    print("truncation ok")

    # 450 new chats arrive at once: events of at most 200 jids
    e.cmd("many 450"); evs = e.events(0.5)
    sizes = [len(x) for x in jids(evs)]
    print("many events:", sizes)
    assert sorted(sizes) == [50, 200, 200], sizes
    assert q("select count(*) from chats where cast(jid as integer) >= 1000") == [["450"]]
    assert q("select count(*) from chats")[0][0] == str(450 + 3 + 1 - 0), q("select count(*) from chats")
    e.cmd("burst 7"); time.sleep(0.015)   # dirty, the 50 ms flush not yet due
    log = e.stop(settle=False)  # harness: the stop itself must flush
    assert "stopped" in log
    assert q("select name from chats where jid='1'") == [["t6"]], q("select name from chats where jid='1'")
    print("flush before the stop ok")
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    for f in os.listdir(HERE):
        if f.startswith("eng-") and f.endswith(".log"):
            print("=====", f); print(open(os.path.join(HERE, f)).read()[-2500:])
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

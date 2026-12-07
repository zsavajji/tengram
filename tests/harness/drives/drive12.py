from harness import *

Eng.pop_newest = True  # its asserts compare {oldest, count, more}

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
RI = "select jid, read_inbox from chats order by cast(jid as integer)"
os.environ["FAKE_READ_INBOX"] = "7"
# 1. new database: the current version (was 3: CHANGED, schema SCHEMA = 11 now, db.cpp), read_inbox from the chat object
e = Eng("12a", DATA, ready=True); time.sleep(0.5)
assert e.q("pragma user_version") == [[str(SCHEMA)]]
assert [r[1] for r in e.q(RI)] == ["7"] * 4, e.q(RI)
# 2. chat.open limits
for lim in (0, 201, "x", 1.5, -1, True):
    r, _ = e.req("chat.open", chat="2", limit=lim)
    assert r["ok"] is False and r["error"]["code"] == "bad_request" and "1 to 200" in r["error"]["message"], (lim, r)
r, _ = e.req("chat.history", chat="2", before="5", limit=101)
assert r["error"]["code"] == "bad_request" and "1 to 100" in r["error"]["message"], r
r, _ = e.req("chat.open", chat="2"); assert r["ok"] and r["result"]["count"] == 50 and r["result"]["more"] is True, r
r, _ = e.req("chat.open", chat="2", limit=7); assert r["ok"] and r["result"]["count"] == 7 and r["result"]["oldest"] == "940", r
r, _ = e.req("chat.open", chat="2", limit=200); assert r["ok"] and r["result"]["count"] == 100 and r["result"]["more"] is False and r["result"]["oldest"] == "10", r
r, _ = e.req("chat.open", chat="2", limit=150); assert r["ok"] and r["result"]["count"] == 100, r
log = e.stop()
calls = [l for l in log.splitlines() if "FAKE getChatHistory" in l]
print("\n".join(calls[-8:]))
assert any("limit=100" in l for l in calls) and not any("limit=150" in l or "limit=200" in l for l in calls)
# 3. back to version 2: the column gone, as an old engine left it
# (the bundled SQLite has no DROP COLUMN: the tables are made again as version 2 had them)
# CHANGED: version 2 had less than chats without read_inbox: the migration chain 2 -> 11 adds columns to messages (topic, tr, tr_lang) and
# to chats (forum, secret, mentions, mentions_off, reactions, translate, draft) and creates topics and people, so a file with the
# current tables and version 2 made the 3 -> 4 step fail on a duplicate column and the engine deleted the file and started again.
for sql in ["create table chats_v2(jid TEXT PRIMARY KEY, kind INTEGER NOT NULL, name TEXT, photo TEXT, last_ts INTEGER, last_preview TEXT, last_out INTEGER, last_state INTEGER, unread INTEGER NOT NULL DEFAULT 0, muted_until INTEGER NOT NULL DEFAULT 0, pinned INTEGER NOT NULL DEFAULT 0, archived INTEGER NOT NULL DEFAULT 0)",
            "insert into chats_v2 select jid, kind, name, photo, last_ts, last_preview, last_out, last_state, unread, muted_until, pinned, archived from chats",
            "drop table chats", "alter table chats_v2 rename to chats",
            "create table messages_v2(chat TEXT NOT NULL, id TEXT NOT NULL, ts INTEGER NOT NULL, out INTEGER NOT NULL, state INTEGER NOT NULL, sender TEXT, sender_name TEXT, kind INTEGER NOT NULL, text TEXT, quote_id TEXT, quote_preview TEXT, edited INTEGER NOT NULL DEFAULT 0, deleted INTEGER NOT NULL DEFAULT 0, duration INTEGER, waveform BLOB, media TEXT, media_state INTEGER NOT NULL DEFAULT 0, played INTEGER NOT NULL DEFAULT 0, thumb BLOB, width INTEGER, height INTEGER, size INTEGER, path TEXT, extra TEXT, starred INTEGER NOT NULL DEFAULT 0, sig INTEGER, PRIMARY KEY(chat, id))",
            "insert into messages_v2 select chat, id, ts, out, state, sender, sender_name, kind, text, quote_id, quote_preview, edited, deleted, duration, waveform, media, media_state, played, thumb, width, height, size, path, extra, starred, sig from messages",
            "drop table messages", "alter table messages_v2 rename to messages",
            "create index messages_by_time ON messages(chat, ts)", "create index messages_by_kind ON messages(kind, ts)",
            "drop table topics", "drop table people"]:
    dbq(DATA, sql)
assert dbq(DATA, "select count(*) from messages") != [["0"]]  # the chat.open pages above: the migration to 4 empties them
dbq(DATA, "pragma user_version=2")
assert dbq(DATA, "pragma user_version") == [["2"]]
assert "read_inbox" not in [r[1] for r in dbq(DATA, "select cid, name from pragma_table_info('chats')")]
# 4. a start that loads no chats migrates in place: the current version (was 3: CHANGED, the migration now runs 2 -> 11), 0 in every row, nothing deleted
os.environ["FAKE_NEVER_READY"] = "1"
e = Eng("12b", DATA); time.sleep(0.4)
assert e.q("pragma user_version") == [[str(SCHEMA)]]
assert [r[1] for r in e.q(RI)] == ["0"] * 4, e.q(RI)
assert e.q("select count(*) from messages") == [["0"]]  # CHANGED: added: the step to 4 empties messages (db.cpp migrate_3_to_4)
log = e.stop()
assert "deleting it and starting again" not in log and "is not ours" not in log, log
del os.environ["FAKE_NEVER_READY"]
# 5. the next start writes every chat again, with Telegram's value, and says so in a chats event
os.environ["FAKE_READ_INBOX"] = "9"
e = Eng("12c", DATA, ready=True)
evs = e.events(1.0)
# chat 4 is archived: with chatlist_complete set only the main list's first page is loaded, so it is not announced
# and keeps 0 until TDLib says something about it
assert [r[1] for r in e.q(RI)] == ["9", "9", "9", "0"], e.q(RI)
jids = sorted(sum([ev["jids"] for ev in evs if ev.get("ev") == "chats"], []))
print("chats events after the migration:", jids)
assert sorted(set(jids)) == ["1", "2", "3"], evs  # chat 1 twice: its photo arrives later
# same value again: no row written, no event
e.stop()
e = Eng("12d", DATA, ready=True)
evs = e.events(1.0)
assert not [j for ev in evs if ev.get("ev") == "chats" for j in ev["jids"] if j != "1"], evs  # chat 1: its photo, as before
e.stop()
print("ALL OK")

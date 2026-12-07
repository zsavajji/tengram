from harness import *

DATA = data_dir("data")
e = Eng("1", DATA, hello=False)
try:
    info = e.info
    assert oct(os.stat(DATA + "/engine.json").st_mode & 0o777) == "0o600"
    assert oct(os.stat(DATA + "/db.key").st_mode & 0o777) == "0o600"
    assert len(open(DATA + "/db.key").read().strip()) == 64
    assert not os.path.exists(DATA + "/engine.json.tmp")

    def C(): return e.conn(hello=False)
    def hello(token=None, proto=1):
        c = e.conn(hello=False)
        c.send({"@": "h", "cmd": "hello", "token": token or info["token"], "proto": proto})
        return c, c.recv()

    # --- hello failures
    c = C(); c.send({"@": "h", "cmd": "link.qr"}); r = c.recv(); assert r["error"]["code"] == "auth", r; assert c.recv() == "EOF"
    c = C(); c.send(b"garbage"); r = c.recv(); assert r["error"]["code"] == "auth" and r["@"] == "", r; assert c.recv() == "EOF"
    c, r = hello(token="x" * 32); assert r["ok"] is False and r["error"]["code"] == "auth", r; assert c.recv() == "EOF"
    c, r = hello(proto=2); assert r["error"]["code"] == "proto", r; assert c.recv() == "EOF"
    print("hello failures ok")

    # --- good hello: state should reach unlinked (fake TDLib script), conn ready
    time.sleep(0.3)
    c, r = hello()
    print("hello:", r)
    assert r["@"] == "h" and r["ok"] is True
    res = r["result"]
    assert res["state"] == "unlinked" and res["conn"] == "ready", res

    # --- bad requests after hello
    c.send(b"[1,2]"); r = c.recv(); assert r == {"@": "", "ok": False, "error": r["error"]} and r["error"]["code"] == "bad_request", r
    c.send({"cmd": "x"}); r = c.recv(); assert r["error"]["code"] == "bad_request" and r["@"] == "", r
    c.send({"@": 5, "cmd": "x"}); r = c.recv(); assert r["error"]["code"] == "bad_request" and r["@"] == "", r
    c.send(b"{not json"); r = c.recv(); assert r["error"]["code"] == "bad_request", r
    r, _ = c.rpc("1", "nope"); assert r["error"]["code"] == "unknown_cmd", r
    r, _ = c.rpc("2", "hello", token="x", proto=1); assert r["error"]["code"] == "unknown_cmd", r
    r, _ = c.rpc("3", "chat.open", chat="1"); assert r["error"]["code"] == "unlinked", r  # CHANGED: was unknown_cmd; chat.open exists since engine step 3 (0f55fd2) and answers unlinked before the login
    print("bad requests ok")

    # --- link.* state machine
    r, _ = c.rpc("4", "link.code", code="1"); assert r["error"]["code"] == "bad_state", r
    r, _ = c.rpc("5", "link.phone"); assert r["error"]["code"] == "bad_request", r
    r, _ = c.rpc("6", "link.phone", phone=5); assert r["error"]["code"] == "bad_request", r
    r, ev = c.rpc("7", "link.qr"); assert r["ok"] is True, r
    # events: link linking, link qr
    evs = ev
    while len(evs) < 2:
        m = c.recv(); assert m and m != "EOF"; evs.append(m)
    print("qr events:", evs)
    # CHANGED: every link body has "memMB" (the engine's data limit in MiB, 0 for none: link_body, link.cpp), added to the dicts below
    assert evs[0] == {"ev": "link", "state": "linking", "conn": "ready", "memMB": 0}, evs
    assert evs[1] == {"ev": "link", "state": "qr", "conn": "ready", "memMB": 0, "qr": "tg://login?token=abc"}, evs
    # CHANGED: link.phone (and link.qr) are refused in state qr, as TDLib refuses them ("unexpected"): bad_state; the way to a phone login is
    # link.logout, which ends in unlinked (docs/protocol.md, link.*, link.cpp restartable()). Was: phone accepted from qr.
    r, ev = c.rpc("8a", "link.phone", phone="+39 1"); assert r["error"]["code"] == "bad_state" and "qr" in r["error"]["message"], r
    r, ev = c.rpc("8c", "link.qr"); assert r["error"]["code"] == "bad_state", r
    r, ev = c.rpc("8d", "link.logout"); assert r["ok"] is True, r
    more = list(ev)
    while not any(m.get("state") == "unlinked" for m in more):
        m = c.recv(); assert m and m != "EOF"; more.append(m)
    print("qr logout events:", more)
    # phone from unlinked; invalid first
    r, ev = c.rpc("8", "link.phone", phone="+0"); print("bad phone reply", r)
    assert r["error"]["code"] == "bad_phone", r
    # "no digits" local
    r, ev = c.rpc("8b", "link.phone", phone="abc"); assert r["error"]["code"] == "bad_phone", r
    print("bad phone events:", ev)
    r, ev = c.rpc("9", "link.phone", phone="+39 123-456"); assert r["ok"] is True, r
    more = list(ev)
    while len(more) < 2:
        m = c.recv(); assert m and m != "EOF"; more.append(m)
    last = more[-1]
    print("code event:", last)
    assert last == {"ev": "link", "state": "code", "conn": "ready", "memMB": 0, "phone": "39123456", "codeType": "sms", "length": 5}, last
    # wrong code
    r, ev = c.rpc("10", "link.code", code="1"); assert r["error"]["code"] == "bad_code", r
    print("bad code events:", ev)
    # after restore state == code
    c2, rr = hello(); assert rr["result"]["state"] == "code", rr
    # 2fa
    r, ev = c.rpc("11", "link.code", code="99999"); assert r["ok"], r
    more = list(ev)
    while not any(e.get("state") == "password" for e in more):
        m = c.recv(); assert m and m != "EOF"; more.append(m)
    assert more[-1] == {"ev": "link", "state": "password", "conn": "ready", "memMB": 0, "hint": "pet"}, more
    r, ev = c.rpc("12", "link.password", password="bad"); assert r["error"]["code"] == "bad_password", r
    r, ev = c.rpc("13", "link.password", password="pw"); assert r["ok"], r
    more = list(ev)
    while not any(e.get("state") == "ready" for e in more):
        m = c.recv(); assert m and m != "EOF"; more.append(m)
    print("ready events:", more)
    # CHANGED: the first ready says "syncing": True until the first full chat list is in chats.db (a second ready, without it, follows; drive11)
    assert more[-1] == {"ev": "link", "state": "ready", "conn": "ready", "memMB": 0, "me": "123456789012345", "name": "Ann B", "syncing": True}, more
    r, _ = c.rpc("14", "link.qr"); assert r["error"]["code"] == "linked", r
    r, _ = c.rpc("15", "link.phone", phone="1"); assert r["error"]["code"] == "linked", r
    r, _ = c.rpc("16", "link.code", code="1"); assert r["error"]["code"] == "bad_state", r
    # the second connection also got the events (c2 authenticated)
    got = []
    while True:
        m = c2.recv(0.5)
        if m is None: break
        got.append(m)
    assert any(m.get("state") == "ready" for m in got), got
    print("c2 events:", len(got))

    # --- db content
    def q(sql):
        return subprocess.run([DBQ, DATA + "/chats.db", DATA + "/db.key", sql], capture_output=True, text=True)
    p = q("pragma user_version"); assert p.stdout.strip() == str(SCHEMA), p  # CHANGED: was "1" (schema 11 now, db.cpp)
    p = q("select name from sqlite_master order by name"); print(p.stdout.split())
    # CHANGED: the chat list is mirrored since engine step 2: the login loads the fake's 4 chats (was 0, and the insert below used jid 1)
    end = time.time() + 5
    while q("select count(*) from chats").stdout.strip() != "4" and time.time() < end:
        time.sleep(0.05)
    assert q("select count(*) from chats").stdout.strip() == "4"
    assert q("select * from nonexistent").returncode == 1
    assert q("garbage").returncode == 1
    # put a row in via the engine? no: dbq is read-only here, insert using dbq itself
    p = q("insert into chats(jid,kind,name) values('99',0,'x')"); assert p.returncode == 0, p
    assert q("select jid, kind, name, photo from chats where jid='99'").stdout == "99\t0\tx\tNULL\n"

    # --- logout wipes
    r, ev = c.rpc("17", "link.logout"); assert r["ok"], r
    evs = list(ev)
    t_end = time.time() + 3
    while time.time() < t_end:
        m = c.recv(0.3)
        if m is None: continue
        evs.append(m)
        if m.get("state") == "unlinked": break
    print("logout events:", evs)
    assert [e["state"] for e in evs if e.get("ev") == "link"][-1] == "unlinked", evs
    assert q("select count(*) from chats").stdout.strip() == "0", "wipe"

    # --- conn event on change: none expected here (fake conn is ready)
    # --- big line closes
    c3, rr = hello(); assert rr["ok"]
    try:
        c3.s.sendall(b"x" * ((1 << 20) + 10))
    except OSError:
        pass
    try:
        assert c3.recv(2) in ("EOF", None)
    except ConnectionResetError:
        pass
    print("long line closed")

    # --- slow reader: flood events? skip. Stop with SIGTERM
    e.stop()
    assert not os.path.exists(DATA + "/engine.json")
    print(open(e.logpath).read())
    print("ALL OK")

finally:
    e.stop(check=False)

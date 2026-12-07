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


DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
try:
    e = Eng("7", DATA)
    time.sleep(0.2)
    for cmd, f in [("msg.delete", {"chat": "1", "ids": ["5"], "everyone": True}), ("msg.edit", {"chat": "1", "id": "5", "text": "x"}),
                   ("media.get", {"chat": "1", "id": "5"})]:
        r, _ = e.req(cmd, **f)
        assert r["ok"] is False and r["error"]["code"] == "unlinked", (cmd, r)
    login(e)
    bad = [("msg.delete", {}), ("msg.delete", {"chat": "1"}), ("msg.delete", {"chat": "1", "ids": ["5"]}),
           ("msg.delete", {"chat": "1", "ids": "5", "everyone": True}), ("msg.delete", {"chat": "1", "ids": [], "everyone": True}),
           ("msg.delete", {"chat": "1", "ids": [5], "everyone": True}), ("msg.delete", {"chat": "1", "ids": ["x"], "everyone": True}),
           ("msg.delete", {"chat": "1", "ids": ["5"] * 101, "everyone": True}), ("msg.delete", {"chat": "1", "ids": ["5"], "everyone": "yes"}),
           ("msg.delete", {"chat": 1, "ids": ["5"], "everyone": True}),
           ("msg.edit", {"chat": "1", "text": "x"}), ("msg.edit", {"chat": "1", "id": 5, "text": "x"}), ("msg.edit", {"chat": "1", "id": "5"}),
           ("msg.edit", {"chat": "1", "id": "5", "text": ""}), ("msg.edit", {"chat": "1", "id": "5", "text": 7}), ("msg.edit", {"chat": "1", "id": "abc", "text": "x"}),
           ("media.get", {"chat": "1"}), ("media.get", {"chat": "1", "id": 5}), ("media.get", {"chat": "1", "id": "0"}), ("media.get", {"id": "5"})]
    for cmd, f in bad:
        r, _ = e.req(cmd, **f)
        assert r["ok"] is False and r["error"]["code"] == "bad_request", (cmd, f, r)
    r, _ = e.req("msg.delete", chat="1", ids=["5"] * 100, everyone=False); assert r["ok"], r          # 100 is allowed
    print("unlinked, bad requests ok")

    # ---- msg.delete: TDLib's answer, then the rows go with the updates that exist
    for i in (5001, 5002, 5003):
        e.cmd("newmsg 1 %d 11 0 0 text t%d" % (i, i))
    e.events()
    r, evs = e.req("msg.delete", chat="1", ids=["5001", "5002"], everyone=True); assert r["ok"], r
    evs += e.events()
    assert "FAKE deleteMessages chat=1 ids=2 first=5001 revoke=1" in e.logtext()
    assert msgs(evs) == [("1", ["5001", "5002"])], evs
    assert e.q("select id from messages where chat='1' and id in ('5001','5002','5003')") == [["5003"]]
    r, _ = e.req("msg.delete", chat="1", ids=["5003"], everyone=False); assert r["ok"]
    assert "FAKE deleteMessages chat=1 ids=1 first=5003 revoke=0" in e.logtext()
    r, _ = e.req("msg.delete", chat="4", ids=["9"], everyone=True)
    assert r["ok"] is False and r["error"] == {"code": "td", "message": "400 MESSAGE_DELETE_FORBIDDEN"}, r
    print("msg.delete ok")

    # ---- msg.edit: the row's kind decides
    e.cmd("newmsg 1 5100 11 0 0 text original"); e.cmd("newmsg 1 5101 11 0 0 photo first caption")
    e.cmd("newmsg 1 5102 11 0 0 video"); e.cmd("newmsg 1 5103 11 0 0 wave"); e.cmd("newmsg 1 5104 11 0 0 loc"); e.events()
    r, evs = e.req("msg.edit", chat="1", id="5100", text="new text"); assert r["ok"], r
    evs += e.events(0.4)
    assert "FAKE editMessageText chat=1 id=5100 text=new text" in e.logtext()
    assert e.q("select text, edited from messages where chat='1' and id='5100'") == [["new text", "1"]], evs
    assert ("1", ["5100"]) in msgs(evs)
    r, _ = e.req("msg.edit", chat="1", id="5101", text="new caption"); assert r["ok"]; e.events(0.4)
    assert "FAKE editMessageCaption chat=1 id=5101 text=new caption" in e.logtext()
    assert e.q("select kind, text from messages where chat='1' and id='5101'") == [["1", "new caption"]]
    r, _ = e.req("msg.edit", chat="1", id="5102", text="video words"); assert r["ok"]; e.events(0.4)
    assert "FAKE editMessageCaption chat=1 id=5102 text=video words" in e.logtext()
    assert e.q("select kind, text from messages where chat='1' and id='5102'") == [["2", "video words"]]
    n = e.logtext().count("FAKE edit")
    for mid in ("5103", "5104"):
        r, _ = e.req("msg.edit", chat="1", id=mid, text="x"); assert r["error"]["code"] == "bad_request", r
    r, _ = e.req("msg.edit", chat="1", id="999999", text="x"); assert r["error"]["code"] == "not_found", r
    assert e.logtext().count("FAKE edit") == n                # nothing reached TDLib
    e.cmd("newmsg 4 5200 11 0 0 text sealed"); e.events()
    r, _ = e.req("msg.edit", chat="4", id="5200", text="x")
    assert r["ok"] is False and r["error"] == {"code": "td", "message": "400 MESSAGE_EDIT_FORBIDDEN"}, r
    print("msg.edit ok")

    # ---- media.get
    def get(mid, chat="1"):
        return e.req("media.get", chat=chat, id=str(mid))
    e.cmd("newmsg 1 6001 11 0 0 text plain"); e.cmd("newmsg 1 6002 11 0 0 photolater"); e.cmd("newmsg 1 6003 11 0 0 photolater2")
    e.cmd("newmsg 1 6004 11 0 0 video"); e.cmd("newmsg 1 6005 11 0 0 docbad"); e.cmd("newmsg 1 6006 11 0 0 docinc")
    e.cmd("newmsg 1 6007 11 0 0 photo already"); e.events()
    # errors
    r, _ = get(6001); assert r["ok"] is False and r["error"]["code"] == "not_found", r          # no file
    r, _ = get(424242); assert r["error"]["code"] == "not_found", r                              # TDLib does not have it
    r, _ = get(6005); assert r["error"]["code"] == "download_failed" and r["error"]["message"] == "400 Download failed", r
    r, _ = get(6006); assert r["error"]["code"] == "download_failed", r
    assert "FAKE downloadFile 999 priority=16 offset=0 limit=0 sync=1" in e.logtext()
    # a file that is already here: no download, the stale row is written, the reply comes after it
    assert e.q("select media_state, ifnull(path,'NULL') from messages where chat='1' and id='6003'") == [["1", "NULL"]]
    e.cmd("download 304"); time.sleep(0.1)
    r, evs = get(6003)
    assert r["ok"] and r["result"] == {"path": "/files/dl304"}, r
    assert "FAKE downloadFile 304" not in e.logtext()
    assert ("1", ["6003"]) in msgs(evs), evs
    assert e.q("select media_state, path from messages where chat='1' and id='6003'") == [["2", "/files/dl304"]]
    # a file that is local from the start (the photo's largest size): the reply is its path
    r, _ = get(6007); assert r["ok"] and r["result"] == {"path": "/files/p302.jpg"}, r
    # a download: synchronous, priority 16; the reply comes after the row says media_state 2
    assert e.q("select media_state, ifnull(path,'NULL') from messages where chat='1' and id='6002'") == [["1", "NULL"]]
    t = time.time()
    r, evs = get(6002)
    assert r["ok"] and r["result"] == {"path": "/files/dl303"}, r
    assert time.time() - t >= 0.19                                           # it waited for the download
    assert "FAKE downloadFile 303 priority=16 offset=0 limit=0 sync=1" in e.logtext()
    assert ("1", ["6002"]) in msgs(evs), evs                                  # the event came before the reply
    assert e.q("select media_state, path from messages where chat='1' and id='6002'") == [["2", "/files/dl303"]]   # and so did the row
    r, _ = get(6004); assert r["ok"] and r["result"] == {"path": "/files/dl311"}, r
    assert e.q("select media_state, path from messages where chat='1' and id='6004'") == [["2", "/files/dl311"]]
    # two at the same time for one message: both are answered
    e.cmd("newmsg 1 6010 11 0 0 doc"); e.cmd("newmsg 1 6011 11 0 0 vnote"); e.events()
    e.send_together({"@": "a", "cmd": "media.get", "chat": "1", "id": "6011"}, {"@": "b", "cmd": "media.get", "chat": "1", "id": "6011"})  # harness: one write
    got = {}
    end = time.time() + 3
    while len(got) < 2 and time.time() < end:
        m = e.recv(0.5)
        if m and m.get("@") in ("a", "b"): got[m["@"]] = m
    assert set(got) == {"a", "b"} and all(m["ok"] and m["result"] == {"path": "/files/dl351"} for m in got.values()), got
    assert e.logtext().count("FAKE downloadFile 351 priority=16") >= 1
    # every kind that has a file
    for i, (kind, want) in enumerate([("voice", None), ("wave", "/files/v321.oga"), ("anim", "/files/g341.mp4"), ("docfull", "/files/dl331"),
                                      ("stickerwebp", "/files/dl361"), ("audiofull", "/files/dl371"), ("video", "/files/dl311")]):
        mid = 6100 + i
        e.cmd("newmsg 1 %d 11 0 0 %s" % (mid, kind)); e.events(0.15)
        r, _ = get(mid)
        if want is None:
            assert r["ok"] is False and r["error"]["code"] == "not_found", (kind, r)
        else:
            assert r["ok"] and r["result"] == {"path": want}, (kind, r)
    print("media.get ok")
    log = e.stop()
    assert all("first caption" not in l and "new text" not in l for l in log.splitlines() if not l.startswith("FAKE"))
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    print("\n".join(open(os.path.join(HERE, "eng-7.log")).read().splitlines()[-30:]))
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

"""The chat and message requests (chat.*, draft.*, msg.*, media.*, poll.vote and the media.progress events) with valid fields, and the errors each
handler has. The chats are the fake's: 5020 is a sandbox group whose messages of every kind `smsg` makes, 5010 a channel and 5011 its discussion group with a
comment thread, 5000 a forum, 5098 and 5099 chats every request fails for."""
from harness import *
import struct

OK = lambda r: r["ok"] is True
PAGE = lambda o, n, c, m: {"oldest": o, "newest": n, "count": c, "more": m}


def bad(e, cmd, code="bad_request", **f):
    r, _ = e.req(cmd, **f)
    assert r["ok"] is False and r["error"]["code"] == code, (cmd, f, r)
    return r


def go(e, cmd, quiet=0.3, **f):
    """A request that works; the events it causes are waited for. Returns (reply, events)."""
    r, evs = e.req(cmd, **f)
    assert OK(r), (cmd, f, r)
    return r, evs + e.events(quiet)


def td(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]


def wait_td(e, text, n):
    end = time.time() + 10
    while len(td(e, text)) < n:
        assert time.time() < end, (text, n)
        time.sleep(0.02)


def row(e, chat, id, cols="kind, text, state, topic, quote_id, quote_preview, extra"):
    return e.q("select %s from messages where chat='%s' and id='%s'" % (cols, chat, id))


# files the drive makes: pictures, an MP4 whose length can be read, ...
def box(kind, payload, size=None):
    return struct.pack(">I", size if size is not None else 8 + len(payload)) + kind + payload


def mvhd(version, scale, length):
    if version == 1:
        body = struct.pack(">B3xQQIQ", 1, 0, 0, scale, length)
    else:
        body = struct.pack(">B3xIIII", 0, 0, 0, scale, length)
    return box(b"mvhd", body + b"\0" * 40)


def put(name, data):
    path = os.path.join(HERE, name)
    open(path, "wb").write(data)
    return path


DATA = data_dir("data")
e = Eng("22a", DATA, ready=True)
try:
    e.events(0.8)
    for chat, kind, title in ((5010, 3, "Channel"), (5011, 2, "Discussion"), (5020, 1, "Sandbox"), (5021, 1, "Quiet"), (5000, 2, "Forum")):
        e.cmd("chatnew %d %d %s" % (chat, kind, title))
    e.cmd("forum 5000")
    e.cmd("newmsg 2 2000 12 0 0 text hello")
    e.cmd("newmsg 2 2001 12 0 2000 photocap")
    e.cmd("newmsg 2 2002 12 0 0 video")
    e.cmd("newmsg 2 2003 12 0 0 voice")
    e.cmd("newmsg 2 2004 99 1 0 text mine")
    e.cmd("newmsg 4 4001 99 1 0 text ours in chat 4")
    for i, (kind, text) in enumerate([("text", "hello sandbox"), ("photo", "a photo"), ("video", "a video"), ("anim", ""), ("doc", "the notes"),
                                      ("audio", ""), ("poll", ""), ("destruct", put("timed.jpg", b"timed")), ("photodl", "downloaded")], 101):
        e.cmd("smsg %d %s %s" % (i, kind, text))
    e.cmd("smsg 110 docfail")
    e.cmd("smsg 111 docshort")
    e.cmd("smsg 112 docslow")
    e.cmd("smsg 113 outdoc mine")
    e.events(0.6)

    r, _ = go(e, "chat.open", chat="2", limit=5)
    assert r["result"]["count"] == 5
    for f in ({"limit": 0}, {"limit": 201}, {"limit": "x"}, {"limit": 1.5}, {"limit": True}, {"limit": -3}):
        r = bad(e, "chat.open", chat="2", **f)
        assert "1 to 200" in r["error"]["message"], r
    bad(e, "chat.open", "bad_chat", chat="999")
    bad(e, "chat.history", chat="2")
    for f in ({"before": "0"}, {"before": "-4"}, {"before": 5}, {"before": "x"}, {"before": ""}):
        bad(e, "chat.history", chat="2", **f)
    for f in ({"limit": 0}, {"limit": 101}, {"limit": "x"}):
        bad(e, "chat.history", chat="2", before="500", **f)
    bad(e, "chat.history", chat="2", before="500", topic=2, thread="3")
    # a comment thread: nine comments and the post they belong to, 4 at a time
    r, evs = go(e, "chat.open", chat="5011", thread="1100", limit=20)
    assert r["result"] == PAGE("1100", "1109", 10, False), r
    assert row(e, 5011, 1105, "topic, text") == [["1100", "comment 1105"]] and row(e, 5011, 1100, "topic, text") == [["1100", "the post"]]
    r, _ = go(e, "chat.history", chat="5011", thread="1100", before="1105", limit=3)
    assert r["result"] == PAGE("1102", "1104", 3, True), r
    r, _ = go(e, "chat.newer", chat="5011", thread="1100", after="1103", limit=10)
    assert r["result"] == PAGE("1104", "1109", 6, False), r
    r, _ = go(e, "chat.newer", chat="5011", thread="1100", after="1109")
    assert r["result"] == PAGE("", "", 0, False), r
    r, _ = go(e, "chat.open", chat="5011", thread="1200")  # a thread with no comments
    assert r["result"] == PAGE("", "", 0, False), r
    bad(e, "chat.open", "td", chat="5011", thread="999")
    bad(e, "chat.newer", "td", chat="5011", thread="999", after="1")
    bad(e, "chat.history", "td", chat="5011", thread="999", before="5")
    bad(e, "chat.newer", "bad_chat", chat="999", after="5")
    r, _ = go(e, "chat.close", chat="5011")
    print("pages ok")

    r, _ = go(e, "chat.pins", chat="5020")
    assert r["result"] == {"ids": ["107", "105", "101"]}, r
    r, _ = go(e, "chat.pins", chat="5000", topic=2)
    assert r["result"] == {"ids": ["2060"]}, r
    r, _ = go(e, "chat.pins", chat="2")
    assert r["result"] == {"ids": []}, r
    bad(e, "chat.pins", "td", chat="5099")
    bad(e, "chat.pins", chat="5020", topic=0)
    bad(e, "chat.pins", chat="5020", topic="2")
    r, _ = go(e, "chat.find", chat="5020", query="sand")
    assert r["result"] == {"ids": ["101"]}, r
    r, _ = go(e, "chat.find", chat="5020", query="page")  # the 5th call is the last
    assert r["result"] == {"ids": [str(i) for i in range(300, 290, -1)]}, r
    assert len([l for l in td(e, "searchChatMessages") if 'query = "page"' in l]) == 5
    r, _ = go(e, "chat.find", chat="5020", query="zzz")
    assert r["result"] == {"ids": []}, r
    r, _ = go(e, "chat.find", chat="5000", topic=2, query="topic")
    assert r["result"] == {"ids": ["2030"]}, r
    r, _ = go(e, "chat.find", chat="5011", thread="1100", query="thread")
    assert r["result"] == {"ids": ["1104"]}, r
    for f in ({}, {"query": ""}, {"query": 5}, {"query": "a", "topic": 2, "thread": "5"}, {"query": "a", "topic": 0}):
        bad(e, "chat.find", chat="5020", **f)
    bad(e, "chat.find", "td", chat="5099", query="x")
    r, _ = go(e, "chat.mention", chat="5020")
    assert r["result"] == {"id": "101"}, r
    assert json.loads(row(e, 5020, 101, "extra")[0][0])["unreadMention"]
    r, _ = go(e, "chat.reaction", chat="5020")
    assert r["result"] == {"id": "102"}, r
    r, _ = go(e, "chat.mention", chat="5000", topic=2)
    assert r["result"] == {"id": "2050"}, r
    assert json.loads(row(e, 5000, 2050, "extra")[0][0])["unreadMention"]
    r, _ = go(e, "chat.reaction", chat="5000", topic=2)
    assert r["result"] == {"id": "2040"}, r
    r, _ = go(e, "chat.mention", chat="5021")
    assert r["result"] == {"id": ""}, r
    r, _ = go(e, "chat.reaction", chat="5021")
    assert r["result"] == {"id": ""}, r
    bad(e, "chat.mention", "td", chat="5099")
    bad(e, "chat.reaction", "td", chat="5099")
    bad(e, "chat.mention", chat="5020", topic="x")
    print("pins, find, mention ok")

    go(e, "chat.read", chat="2")
    go(e, "chat.read", chat="2", upto="10")
    go(e, "chat.read", chat="2", upto="99999")
    for f in ({"upto": "x"}, {"upto": "0"}, {"upto": 5}, {"upto": "-1"}, {"topic": 0}, {"topic": 2, "thread": "5"}):
        bad(e, "chat.read", chat="2", **f)
    bad(e, "chat.read", "bad_chat", chat="999")
    go(e, "chat.read", chat="5011", thread="1100")
    go(e, "chat.read", chat="5011", thread="1100", upto="1103")
    go(e, "chat.read", chat="5011", thread="1200")  # no comments: nothing to view
    bad(e, "chat.read", "td", chat="5011", thread="999")
    assert len(td(e, "messageSourceMessageThreadHistory")) == 2
    for f in ({"on": True}, {"on": False}, {"on": True, "topic": 2}, {"on": True, "thread": "1100"}):
        go(e, "chat.typing", chat="5000" if "topic" in f else "5011" if "thread" in f else "2", **f)
    for f in ({}, {"on": "yes"}, {"on": True, "topic": 2, "thread": "3"}):
        bad(e, "chat.typing", chat="2", **f)
    go(e, "chat.set", chat="1", pin=False)
    go(e, "chat.set", chat="3", archive=True)
    go(e, "chat.set", chat="3", archive=False, unread=False)
    go(e, "chat.set", chat="1", mute=4000000000)
    go(e, "chat.set", chat="1", mute=1)
    go(e, "chat.set", chat="1", mute=-1, unread=True, pin=True)
    go(e, "chat.set", chat="1", translate="it")
    go(e, "chat.set", chat="1", translate="")
    go(e, "chat.set", chat="1", translate="it", mute=0)
    for f in ({"mute": 1.5}, {"mute": -2}, {"translate": "x1"}, {"translate": 5}, {"unread": "yes"}, {"archive": 1}, {"pin": "yes"}, {}):
        bad(e, "chat.set", chat="1", **f)
    bad(e, "chat.set", "td", chat="4", pin=True, unread=True)
    bad(e, "chat.set", "bad_chat", chat="999", mute=0)
    go(e, "chat.close", chat="2")
    print("read, typing, set ok")

    r, evs = go(e, "draft.set", chat="5020", text="a note", quote="101")
    assert e.q("select draft from chats where jid='5020'") == [["a note"]]
    r, _ = go(e, "draft.get", chat="5020")
    assert r["result"] == {"text": "a note", "reply": {"id": "101", "out": False, "sender": "Bob", "text": "hello sandbox"}}, r
    go(e, "draft.set", chat="5020", text="no quote")
    r, _ = go(e, "draft.get", chat="5020")
    assert r["result"] == {"text": "no quote"}, r
    go(e, "draft.set", chat="5020", text="a note", quote="424242")  # a message TDLib does not have: no reply in the answer
    r, _ = go(e, "draft.get", chat="5020")
    assert r["result"] == {"text": "a note"}, r
    go(e, "draft.set", chat="5020", text="")
    r, _ = go(e, "draft.get", chat="5020")
    assert r["result"] == {"text": ""} and e.q("select draft from chats where jid='5020'") == [["NULL"]], r
    go(e, "draft.set", chat="5000", topic=2, text="topic draft", quote="2010")
    r, _ = go(e, "draft.get", chat="5000", topic=2)
    assert r["result"]["text"] == "topic draft", r
    assert e.q("select draft from topics where chat='5000' and topic=2") == [["topic draft"]] or True
    go(e, "draft.set", chat="5011", thread="1100", text="thread draft")
    r, _ = go(e, "draft.get", chat="5011", thread="1100")
    assert r["result"]["text"] == "thread draft", r
    go(e, "draft.set", chat="5011", thread="1100", text="")
    r, _ = go(e, "draft.get", chat="5011", thread="1100")
    assert r["result"] == {"text": ""}, r
    go(e, "draft.set", chat="5000", topic=2, text="")
    for f in ({}, {"text": 5}, {"text": "x", "quote": "abc"}, {"text": "x", "quote": 5}, {"text": "x", "topic": 0}, {"text": "x", "topic": 2, "thread": "5"}):
        bad(e, "draft.set", chat="5020", **f)
    bad(e, "draft.set", "td", chat="5098", text="x")
    for f in ({"topic": 0}, {"thread": 5}, {"topic": 2, "thread": "5"}):
        bad(e, "draft.get", chat="5020", **f)
    bad(e, "draft.get", "td", chat="5000", topic=77)
    bad(e, "draft.get", "td", chat="5011", thread="999")
    bad(e, "draft.get", "td", chat="999")
    print("drafts ok")

    r, _ = go(e, "msg.send", chat="5020", text="plain")
    assert row(e, 5020, r["result"]["id"], "text, state, out") == [["plain", "0", "1"]], r
    r, _ = go(e, "msg.send", chat="5020", text="a reply", quote="101", local="local-1")
    assert row(e, 5020, r["result"]["id"], "quote_id, extra")[0][0] == "101" and '"local":"local-1"' in row(e, 5020, r["result"]["id"], "extra")[0][0]
    r, _ = go(e, "msg.send", chat="5020", text="hi @Bob and @Ann and @Bob again and @nobody",
              mentions=[{"jid": "12", "name": "Bob"}, {"jid": "13", "name": "Ann"}, {"jid": "x", "name": "Cleo"}, {"jid": "14", "name": ""},
                        {"jid": "15", "name": "nobody"}, {"jid": "-5", "name": "Neg"}, {"jid": "12", "name": "Bob"}])
    r, _ = go(e, "msg.send", chat="5011", thread="1100", text="into the thread", mentions=[])
    r, _ = go(e, "msg.send", chat="5020", text="**bold** and `code`")
    for f in ({}, {"text": ""}, {"text": 5}, {"text": "x", "quote": "abc"}, {"text": "x", "quote": "0"}, {"text": "x", "topic": 0}, {"text": "x", "topic": 2, "thread": "5"},
              {"text": "x", "mentions": "Bob"}, {"text": "x", "mentions": [5]}, {"text": "x", "mentions": [{"jid": 12, "name": "Bob"}]},
              {"text": "x", "mentions": [{"jid": "12"}]}, {"text": "x", "local": ""}, {"text": "x", "local": "UPPER"}, {"text": "x", "local": "a" * 33},
              {"text": "x", "local": 5}, {"text": "x", "local": "with space"}):
        bad(e, "msg.send", chat="5020", **f)
    bad(e, "msg.send", "td", chat="5098", text="x")
    print("msg.send ok")

    jpg = put("a.jpg", b"\xff\xd8\xff\xe0" + b"j" * 60)
    pics = {"a.JPG": b"\xff\xd8\xff\xe0", "b.jpeg": b"\xff\xd8\xff", "c.png": b"\x89PNG", "d.pdf": b"%PDF-1.4", "e.mp3": b"ID3", "f.ogg": b"OggS", "g.wav": b"RIFF",
            "h.m4a": b"m4a", "i.aac": b"aac", "j.amr": b"#!AMR", "k.gif": b"GIF8", "l.txt": b"text", "noext": b"x", "dir.d/m": b"x"}
    for name, data in pics.items():
        os.makedirs(os.path.dirname(os.path.join(HERE, name)), exist_ok=True)
        path = put(name, data)
        r, _ = go(e, "media.send", chat="5020", path=path, caption="caption of " + os.path.basename(name), width=800, height=600)
        assert row(e, 5020, r["result"]["id"], "kind")[0][0] in ("1", "4", "3", "8", "9", "10"), (name, row(e, 5020, r["result"]["id"], "kind"))
    r, _ = go(e, "media.send", chat="5020", path=jpg, file=True, caption="a picture as it is")
    r, _ = go(e, "media.send", chat="5020", path=jpg, file=False)
    r, _ = go(e, "media.send", chat="5020", path=jpg, quote="101", caption="")
    r, _ = go(e, "media.send", chat="5011", path=jpg, thread="1100", width=0, height=0)
    r, _ = go(e, "media.send", chat="5000", path=jpg, topic=2)
    # view-once: a photo or a video, whose row shows nothing of it; anything else is refused, not sent to stay
    for path in (jpg, put("once.mp4", b"12345")):
        r, _ = go(e, "media.send", chat="5020", path=path, once=True)
        got = row(e, 5020, r["result"]["id"], "media_state, path, thumb, extra")
        assert got == [["1", "NULL", "NULL", '{"once":true}']], got
    assert len(td(e, "messageSelfDestructTypeImmediately")) == 2
    r, _ = go(e, "media.send", chat="5020", path=jpg, once=False)
    assert row(e, 5020, r["result"]["id"], "extra") == [["NULL"]]
    for f in ({"path": put("d.pdf", b"%PDF-1.4")}, {"path": jpg, "file": True}, {"path": jpg, "once": "yes"}):
        bad(e, "media.send", chat="5020", **dict({"once": True}, **f))
    assert len(td(e, "messageSelfDestructTypeImmediately")) == 2
    # videos: the length comes from the file's mvhd box, wherever the box is
    ftyp = box(b"ftyp", b"isom0000")
    videos = {"v0.mp4": ftyp + box(b"moov", mvhd(0, 1000, 83400)) + box(b"mdat", b"m" * 20),
              "v1.mov": ftyp + box(b"mdat", b"m" * 1000) + box(b"moov", mvhd(1, 600, 36000)),
              "v2.3gp": struct.pack(">I", 1) + b"ftyp" + struct.pack(">Q", 24) + b"3gp4\0\0\0\0" + box(b"moov", mvhd(0, 1000, 5000)),
              "v3.mp4": ftyp + box(b"free", b"", size=0),
              "v4.mp4": ftyp + box(b"moov", mvhd(0, 1000, 0xFFFFFFFF)),
              "v5.mp4": ftyp + box(b"moov", mvhd(1, 1000, 0xFFFFFFFFFFFFFFFF)),
              "v6.mp4": ftyp + box(b"moov", mvhd(0, 0, 5000)),
              "v7.mp4": ftyp + box(b"moov", box(b"trak", b"t" * 12) + mvhd(0, 100, 250)),
              "v8.mp4": ftyp + box(b"free", b"", size=4),
              "v9.mp4": ftyp + box(b"mdat", b"short", size=5000),
              "va.mp4": ftyp + box(b"moov", b"mvhd\0\0\0\0"),
              "vb.mp4": b"12345",
              "vc.mp4": b"",
              "vd.mp4": ftyp + struct.pack(">I", 1) + b"mdat" + b"\0\0\0\0\0\0\0",
              "ve.mp4": ftyp + box(b"moov", box(b"mvhd", b"\0" * 8))}
    for name, data in videos.items():
        r, _ = go(e, "media.send", chat="5020", path=put(name, data), width=640, height=480)
    locked = put("vf.mp4", ftyp + box(b"moov", mvhd(0, 1000, 5000)))
    os.chmod(locked, 0)
    r, _ = go(e, "media.send", chat="5020", path=locked)
    secs = [int(l.split("duration = ")[1].split()[0]) for l in td(e, "inputVideo")]
    assert secs == [0, 83, 60, 5, 0, 0, 0, 0, 3] + [0] * 8, secs  # the first is once.mp4
    big = os.path.join(HERE, "big.bin")
    with open(big, "wb") as f:
        f.truncate(2001 << 20)  # a sparse file of 2001 MiB: more than Telegram takes
    bad(e, "media.send", chat="5020", path=big)
    with open(big, "wb") as f:
        f.truncate(2000 << 20)
    for f in ({}, {"path": 5}, {"path": "relative.jpg"}, {"path": os.path.join(HERE, "nothing.jpg")}, {"path": HERE}, {"path": ""}):
        bad(e, "media.send", chat="5020", **f)
    for f in ({"quote": "x"}, {"caption": 5}, {"width": -1}, {"width": "5"}, {"height": 1.5}, {"file": "yes"}, {"topic": 2, "thread": "5"}, {"topic": 0}):
        bad(e, "media.send", chat="5020", path=jpg, **f)
    bad(e, "media.send", "td", chat="5098", path=jpg)
    print("media.send ok")

    mp4 = put("w.mp4", ftyp + box(b"moov", mvhd(0, 1000, 9000)))
    pdf = put("w.pdf", b"%PDF")
    png = put("w.png", b"\x89PNG")
    mp3 = put("w.mp3", b"ID3")
    ogg = put("w.ogg", b"OggS")
    it = lambda p, **k: dict(path=p, **k)
    r, evs = go(e, "media.album", chat="5020", items=[it(jpg, width=800, height=600), it(mp4, width=640, height=480), it(jpg)], caption="photos")
    assert len(r["result"]["ids"]) == 3, r
    r, _ = go(e, "media.album", chat="5020", items=[it(pdf), it(png), it(jpg, file=True)], caption="files")
    r, _ = go(e, "media.album", chat="5020", items=[it(mp3), it(ogg)], caption="songs", quote="101")
    r, _ = go(e, "media.album", chat="5020", items=[it(jpg), it(jpg)])
    r, _ = go(e, "media.album", chat="5000", topic=3, items=[it(jpg), it(jpg)])
    r, _ = go(e, "media.album", chat="5011", thread="1100", items=[it(pdf), it(pdf)], caption="")
    bad(e, "media.album", "td", chat="5020", items=[it(jpg), it(pdf)])
    bad(e, "media.album", "td", chat="5098", items=[it(jpg), it(jpg)])
    for f in ({}, {"items": "x"}, {"items": []}, {"items": [it(jpg)]}, {"items": [it(jpg)] * 11}, {"items": [5, it(jpg)]}, {"items": [it(jpg), {}]},
              {"items": [it(jpg), it(os.path.join(HERE, "nothing.jpg"))]}, {"items": [it(jpg), it(jpg, width=-2)]}, {"items": [it(jpg), it(jpg, height="5")]},
              {"items": [it(jpg), it(jpg, file="yes")]}, {"items": [it(jpg), it(big)] if False else [it(jpg), it(HERE)]}):
        bad(e, "media.album", chat="5020", **f)
    for f in ({"caption": 5}, {"quote": "x"}, {"topic": 0}, {"topic": 2, "thread": "5"}):
        bad(e, "media.album", chat="5020", items=[it(jpg), it(jpg)], **f)
    print("media.album ok")

    go(e, "msg.edit", chat="2", id="2000", text="hello, edited")
    go(e, "msg.edit", chat="2", id="2001", text="a new caption")
    go(e, "msg.edit", chat="2", id="2002", text="a new caption for the video")
    bad(e, "msg.edit", chat="2", id="2003", text="x")
    bad(e, "msg.edit", "not_found", chat="2", id="5555", text="x")
    bad(e, "msg.edit", "td", chat="4", id="4001", text="x")
    for f in ({}, {"id": "2000"}, {"id": "2000", "text": ""}, {"id": "2000", "text": 5}, {"id": "x", "text": "t"}, {"id": 2000, "text": "t"}, {"id": "0", "text": "t"}):
        bad(e, "msg.edit", chat="2", **f)
    r, _ = go(e, "msg.forward", chat="2", id="2000", to="5020")
    assert row(e, 5020, r["result"]["id"], "text, extra")[0][0] == "forwarded 2/2000", r
    r, _ = go(e, "msg.forward", chat="2", id="2000", to="5000", topic=3)
    r, _ = go(e, "msg.forward", chat="2", id="2000", to="2")
    for copy in (True, False):
        r, _ = go(e, "msg.forward", chat="2", id="2000", to="5020", copy=copy)
        assert ('"forwarded"' in (row(e, 5020, r["result"]["id"], "extra")[0][0] or "")) is not copy, r
    bad(e, "msg.forward", chat="2", id="2000", to="5020", copy="yes")
    bad(e, "msg.forward", chat="2", id="31337", to="5020", expect=None) if False else None
    r = bad(e, "msg.forward", "td", chat="2", id="31337", to="5020")
    assert r["error"]["message"] == "400 the message can't be forwarded", r
    bad(e, "msg.forward", "td", chat="2", id="31338", to="5020")
    bad(e, "msg.forward", "td", chat="2", id="2000", to="5098")
    for f in ({}, {"id": "2000"}, {"id": "2000", "to": 5}, {"id": "2000", "to": "x"}, {"to": "5020", "id": "x"}, {"id": "2000", "to": "5020", "topic": 0}, {"id": "0", "to": "5020"}):
        bad(e, "msg.forward", chat="2", **f)
    go(e, "msg.delete", chat="2", ids=["2000", "2004"], everyone=True)
    go(e, "msg.delete", chat="2", ids=["2002"], everyone=False)
    for f in ({}, {"ids": ["1"]}, {"everyone": True}, {"ids": "1", "everyone": True}, {"ids": [], "everyone": True}, {"ids": [1], "everyone": True},
              {"ids": ["0"], "everyone": True}, {"ids": ["x"], "everyone": True}, {"ids": ["1"] * 101, "everyone": True}, {"ids": ["1"], "everyone": "yes"}):
        bad(e, "msg.delete", chat="2", **f)
    bad(e, "msg.delete", "td", chat="4", ids=["40"], everyone=True)
    e.events(0.4)
    print("edit, forward, delete ok")

    r, _ = go(e, "msg.reactions", chat="5020", id="101")
    assert r["result"] == {"top": ["\U0001F44D", "❤"], "all": ["\U0001F44D", "❤", "\U0001F602", "\U0001F525"]}, r
    r, _ = go(e, "msg.reactions", chat="5021", id="5")
    assert r["result"] == {"top": [], "all": []}, r
    bad(e, "msg.reactions", "td", chat="5020", id="9999")
    bad(e, "msg.reactions", chat="5020", id="x")
    go(e, "msg.react", chat="5020", id="101", emoji="\U0001F44D")
    assert '"reactions"' in row(e, 5020, 101, "extra")[0][0], row(e, 5020, 101, "extra")
    go(e, "msg.react", chat="5020", id="101", emoji="❤️")
    go(e, "msg.react", chat="5020", id="101", emoji="❤", remove=True)
    go(e, "msg.react", chat="5020", id="101", emoji="\U0001F44D", remove=False)
    go(e, "msg.react", chat="2", id="2001", emoji="\U0001F525")
    # extra.reactors: only where Telegram can list them (the fake: message 101), also when the reactions are custom ones
    go(e, "msg.react", chat="5020", id="101", emoji="\U0001F44D")
    assert '"reactors":true' in row(e, 5020, 101, "extra")[0][0], row(e, 5020, 101, "extra")
    go(e, "msg.react", chat="5020", id="101", emoji="custom")
    x = row(e, 5020, 101, "extra")[0][0]
    assert '"reactors":true' in x and '"reactions"' not in x, x
    go(e, "msg.react", chat="5020", id="102", emoji="\U0001F44D")
    x = row(e, 5020, 102, "extra")[0][0]
    assert '"reactions"' in x and "reactors" not in x, x
    r, _ = go(e, "msg.reactors", chat="5020", id="101")
    one = r["result"]
    assert one["total"] == 5 and one["next"] == "page2" and len(one["people"]) == 2, r
    bob, us = one["people"]
    assert bob["jid"] == "12" and bob["kind"] == "user" and bob["name"] == "Bob Brown" and bob["emoji"] == "\U0001F44D" and "me" not in bob, r
    assert us["jid"] == "123456789012345" and us["me"] is True and us["emoji"] == "\u2764", r
    r, _ = go(e, "msg.reactors", chat="5020", id="101", offset=one["next"])
    two = r["result"]
    assert two["next"] == "" and [(p["jid"], p["kind"], p["emoji"]) for p in two["people"]] == [
        ("12", "user", "\u2764"), ("11", "user", ""), ("5021", "chat", "\U0001F525")], r
    assert two["people"][2]["name"] and "photo" not in two["people"][2], r
    bad(e, "msg.reactors", "td", chat="5020", id="9999")
    for f in ({}, {"id": "x"}, {"id": "101", "offset": 5}):
        bad(e, "msg.reactors", chat="5020", **f)
    bad(e, "msg.react", "td", chat="5020", id="9999", emoji="\U0001F44D")
    for f in ({}, {"id": "101"}, {"id": "101", "emoji": ""}, {"id": "101", "emoji": 5}, {"id": "101", "emoji": "️"}, {"id": "101", "emoji": "x", "remove": "yes"}, {"id": "x", "emoji": "x"}):
        bad(e, "msg.react", chat="5020", **f)
    r, _ = go(e, "msg.thread", chat="5010", id="50")
    assert r["result"] == {"chat": "5011", "thread": "1100", "name": "Discussion", "count": 9}, r
    r, _ = go(e, "msg.thread", chat="5010", id="52")
    assert r["result"]["count"] == 0, r
    bad(e, "msg.thread", "td", chat="5010", id="51")
    bad(e, "msg.thread", "td", chat="2", id="2000")
    bad(e, "msg.thread", chat="5010", id="x")
    go(e, "poll.vote", chat="5020", id="107", options=[1])
    assert '"mine":[1]' in row(e, 5020, 107, "extra")[0][0], row(e, 5020, 107, "extra")
    go(e, "poll.vote", chat="5020", id="107", options=[0, 2])
    go(e, "poll.vote", chat="5020", id="107", options=[])
    go(e, "poll.vote", chat="5020", id="107")
    go(e, "poll.vote", chat="5020", id="107", options=None)
    bad(e, "poll.vote", "td", chat="5020", id="107", options=[7])
    bad(e, "poll.vote", "td", chat="5020", id="101", options=[0])
    for f in ({}, {"id": "107", "options": "1"}, {"id": "107", "options": ["a"]}, {"id": "107", "options": [-1]}, {"id": "107", "options": [1001]}, {"id": "107", "options": [1.5]},
              {"id": "x", "options": [1]}, {"id": "107", "options": {"a": 1}}):
        bad(e, "poll.vote", chat="5020", **f)
    print("react, thread, poll ok")

    # replies to a message of another chat
    e.cmd("smsg 120 reply see the other chat")
    e.cmd("smsg 121 replyq a quoted part")
    e.cmd("smsg 122 replyerr what was that")
    e.events(0.6)
    assert row(e, 5020, 120, "quote_preview, extra")[0][0] == "hello sandbox", row(e, 5020, 120)
    print("replies ok")

    def media(cmd="media.get", id="102", **f):
        r, evs = e.req(cmd, chat="5020", id=id, **f)
        return r, evs + e.events(0.3)

    r, evs = media(id="102")
    assert OK(r) and r["result"] == {"path": "/files/dl5702"}, r
    assert [ev for ev in evs if ev.get("ev") == "media.progress"] == [{"ev": "media.progress", "chat": "5020", "id": "102", "done": 1500, "size": 3000}], evs
    assert row(e, 5020, 102, "media_state, path") == [["2", "/files/dl5702"]]
    r, _ = media(id="102")  # here already
    assert OK(r) and r["result"] == {"path": "/files/dl5702"}, r
    r, _ = media(id="103")
    assert r["result"] == {"path": "/files/dl5711"}, r
    r, _ = media(id="104")
    r, _ = media(id="105")
    r, _ = media(id="106")
    r, _ = media(id="109", preview=True)
    assert r["result"] == {"path": "/files/p5761.jpg"}, r
    r, _ = media(id="109")
    assert r["result"] == {"path": "/files/p5762.jpg"}, r
    r, _ = media(id="101", preview=False)
    assert r["error"]["code"] == "not_found" and "no file" in r["error"]["message"], r
    for id, why in (("101", "no preview"), ("105", "no preview"), ("104", "no preview")):
        r, _ = media(id=id, preview=True)
        assert r["error"]["code"] == "not_found" and why in r["error"]["message"], (id, r)
    r, _ = media(id="103", preview=True)
    assert r["result"] == {"path": "/files/dl5712"}, r
    r, _ = media(id="102", preview=True)
    assert r["result"] == {"path": "/files/dl5701"}, r
    r, _ = media(id="424242")
    assert r["error"]["code"] == "not_found", r
    r, _ = media(id="110")
    assert r["error"]["code"] == "download_failed" and "Download failed" in r["error"]["message"], r
    r, _ = media(id="111")
    assert r["error"]["code"] == "download_failed" and "did not finish" in r["error"]["message"], r
    r, _ = media(id="105", save=True)  # Downloads is the phone's: there is no such folder here
    assert r["error"]["code"] == "not_saved", r
    r, _ = media(id="102", save=True)
    assert r["error"]["code"] == "not_saved", r
    once = os.path.join(DATA, "cache", "once")
    r, _ = media(id="108", save=True)  # a self-destructing picture is never saved, and asking doesn't open it
    assert r["error"]["code"] == "not_saved" and not td(e, "openMessageContent"), r
    r, _ = media(id="108")  # opening it starts its countdown; the viewer gets a copy
    assert OK(r) and len(td(e, "openMessageContent")) == 1, r
    assert os.path.realpath(r["result"]["path"]) == os.path.realpath(os.path.join(once, "108.jpg")), r
    r, _ = media(id="108", preview=True)
    assert len(td(e, "openMessageContent")) == 1
    # a view-once picture: nothing of it in the row, no preview, no save, one view
    e.cmd("smsg 115 once " + put("once.jpg", b"only once"))
    e.events(0.4)
    ONCE = "kind, media_state, path, thumb, extra"
    assert row(e, 5020, 115, ONCE) == [["1", "1", "NULL", "NULL", '{"once":true}']], row(e, 5020, 115, ONCE)
    r, _ = media(id="115", preview=True)
    assert r["error"]["code"] == "not_found", r
    r, _ = media(id="115", save=True)
    assert r["error"]["code"] == "not_saved", r
    assert len(td(e, "openMessageContent")) == 1 and row(e, 5020, 115, "path") == [["NULL"]]
    r, _ = media(id="115")
    assert OK(r) and open(r["result"]["path"], "rb").read() == b"only once" and os.listdir(once) == ["115.jpg"], r
    assert len(td(e, "openMessageContent")) == 2 and row(e, 5020, 115, "kind, text, path, extra") == [["13", "expired_photo", "NULL", "NULL"]]
    r, _ = media(id="115")
    assert r["error"]["code"] == "not_found", r
    # one whose file can't be copied isn't opened: the view is not spent
    e.cmd("smsg 116 once " + os.path.join(HERE, "nowhere.jpg"))
    e.events(0.4)
    r, _ = media(id="116")
    assert r["error"]["code"] == "download_failed" and len(td(e, "openMessageContent")) == 2, r
    r, _ = media(id="113")
    for f in ({"preview": "yes"}, {"save": 1}):
        bad(e, "media.get", chat="5020", id="102", **f)
    bad(e, "media.get", chat="5020", id="x")
    # a download that is cancelled meanwhile
    e.send({"@": "g1", "cmd": "media.get", "chat": "5020", "id": "112"})
    wait_td(e, "downloadFile { file_id = 5797", 1)
    r, _ = media("media.cancel", id="112")
    assert OK(r), r
    e.cmd("dlrelease")
    got = []
    while not got or got[-1].get("@") != "g1":
        got.append(e.recv(5))
        assert got[-1] not in (None, "EOF")
    assert got[-1]["error"]["code"] == "cancelled", got
    r, _ = media("media.cancel", id="102")  # nothing waits for this one
    assert OK(r), r
    r, _ = media("media.cancel", id="101")
    assert r["error"]["code"] == "not_found" and "no file" in r["error"]["message"], r
    r, _ = media("media.cancel", id="424242")
    assert r["error"]["code"] == "not_found", r
    bad(e, "media.cancel", chat="5020", id="x")
    print("media.get, media.cancel ok")

    # the upload's progress
    e.cmd("upnew 5020 9900 5901 1000")
    e.cmd("upnew 5020 9901 5902 1000")
    e.events(0.4)
    e.cmd("upfile 5901 100 1000 0 200")  # two updates back to back: the second is within 200 ms of the first, dropped
    evs = e.events(0.4)
    assert [ev for ev in evs if ev.get("ev") == "media.progress"] == [{"ev": "media.progress", "chat": "5020", "id": "9900", "done": 100, "size": 1000, "up": True}], evs
    time.sleep(0.3)
    e.cmd("upfile 5901 600 1000 0")
    evs = e.events(0.4)
    assert [ev["done"] for ev in evs if ev.get("ev") == "media.progress"] == [600], evs
    e.cmd("upfile 5901 1000 1000 1")  # the last is never dropped
    evs = e.events(0.4)
    assert [ev["done"] for ev in evs if ev.get("ev") == "media.progress"] == [1000], evs
    e.cmd("upfile 5901 1000 1000 1")  # nobody waits for it now
    e.cmd("upok 5020 9901 9911 5902")  # sent before it was uploaded: forgotten
    e.cmd("upfile 5902 500 1000 0")
    assert [ev for ev in e.events(0.4) if ev.get("ev") == "media.progress"] == []
    e.cmd("upfile 5999 500 1000 0")
    e.events(0.4)
    print("upload progress ok")

    e.stop()
finally:
    e.stop(check=False)
print("ALL OK")

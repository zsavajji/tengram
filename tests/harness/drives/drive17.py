"""The sticker picker's requests (engine/stickers.cpp, docs/protocol.md "Stickers"): stickers.sets, stickers.get (a set, "recent", "faves"),
stickers.file (here, to download, every failure), sticker.send and sticker.fave, with every format and thumbnail the fake's stickers have
(fake_stickers.cpp: sets 9001 to 9005, files 9100 to 9199), and each refusal: not logged in, bad fields, TDLib's errors."""
from harness import *


def bad(r, code="bad_request", part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r


def sfail(e, request, code, message):
    n = e.logtext().count("FAKE stickers ack")
    e.cmd("sfail %s %d %s" % (request, code, message))
    end = time.time() + 10
    while e.logtext().count("FAKE stickers ack") <= n:
        assert time.time() < end
        time.sleep(0.01)


# not logged in
u = Eng("u", data_dir("u"))
try:
    for cmd, f in (("stickers.sets", {}), ("stickers.get", {"set": "recent"}), ("stickers.file", {"file": "9101"}), ("sticker.send", {"chat": "1", "file": "9101"}),
                   ("sticker.fave", {"file": "9101", "on": True})):
        bad(u.req(cmd, **f)[0], "unlinked")
    u.stop()
finally:
    u.stop(check=False)

e = Eng("1", data_dir("d"), ready=True)
try:
    e.events(0.8)
    # the sets: the null one is skipped, a cover with no file is left out, an empty set has none
    r, _ = e.req("stickers.sets")
    sets = r["result"]["sets"]
    assert [(s["set"], s["title"], s["count"]) for s in sets] == [("9001", "Cats", 3), ("9002", "Dogs", 120), ("9003", "Birds", 0), ("9004", "Ghosts", 5), ("9005", "Clips", 8)], sets
    assert sets[0]["cover"] == {"file": "9101", "emoji": "\U0001F600", "format": "webp", "pic": "9111"}, sets[0]
    assert "cover" not in sets[2] and "cover" not in sets[3]
    assert sets[1]["cover"]["format"] == "tgs" and sets[1]["cover"]["picPath"] == "/files/t9112", sets[1]
    assert sets[4]["cover"]["format"] == "webm" and sets[4]["cover"]["picPath"] == "/files/t9115", sets[4]
    sfail(e, "getInstalledStickerSets", 500, "Internal")
    bad(e.req("stickers.sets")[0], "td", "500 Internal")

    # a set: every format and thumbnail
    r, _ = e.req("stickers.get", set="9002")
    got = {s["file"]: s for s in r["result"]["stickers"]}
    assert list(got) == ["9104", "9105", "9106", "9107", "9108", "9109", "9110", "9121", "9122", "9123", "9124"], list(got)
    assert got["9104"] == {"file": "9104", "emoji": "❤", "format": "tgs", "pic": "9104", "picPath": "/files/s9104"}, got["9104"]
    assert got["9105"]["format"] == "webm" and got["9105"]["pic"] == "9115", got["9105"]
    assert "pic" not in got["9106"] and "pic" not in got["9107"]
    assert got["9108"]["pic"] == "9108" and got["9109"]["pic"] == "9109"
    assert got["9110"]["pic"] == "9120" and got["9121"]["pic"] == "9131"
    assert got["9122"]["pic"] == "9122" and got["9123"]["pic"] == "9123" and got["9123"]["picPath"] == "/files/s9123"
    assert got["9124"]["format"] == "webp"
    r, _ = e.req("stickers.get", set="9001")
    assert [s["file"] for s in r["result"]["stickers"]] == ["9101", "9102", "9103"], r  # the null and the file-less are left out
    r, _ = e.req("stickers.get", set="recent")
    assert [s["file"] for s in r["result"]["stickers"]] == ["9103", "9101"], r
    r, _ = e.req("stickers.get", set="faves")
    assert [s["file"] for s in r["result"]["stickers"]] == ["9102"], r
    bad(e.req("stickers.get", set="9999")[0], "td", "STICKERSET_INVALID")
    sfail(e, "getRecentStickers", 500, "Internal")
    bad(e.req("stickers.get", set="recent")[0], "td", "500 Internal")
    sfail(e, "getFavoriteStickers", 500, "Internal")
    bad(e.req("stickers.get", set="faves")[0], "td", "500 Internal")
    for f in ({}, {"set": 9001}, {"set": "later"}, {"set": ""}, {"set": "12x"}):
        bad(e.req("stickers.get", **f)[0], "bad_request", "set")

    # a file: here at once, downloaded, and every failure
    r, _ = e.req("stickers.file", file="9104")
    assert r["result"] == {"path": "/files/s9104"}, r
    r, _ = e.req("stickers.file", file="9101")
    assert r["result"] == {"path": "/files/dl9101"}, r
    r, _ = e.req("stickers.file", file="9101")  # downloaded by the last one
    assert r["result"]["path"].startswith("/files/")
    bad(e.req("stickers.file", file="404404")[0], "not_found", "no such file")
    bad(e.req("stickers.file", file="9300")[0], "not_found")  # getFile: 400
    bad(e.req("stickers.file", file="9190")[0], "download_failed", "500 Internal")
    bad(e.req("stickers.file", file="9191")[0], "download_failed", "Download failed")
    bad(e.req("stickers.file", file="9192")[0], "download_failed", "did not finish")
    for f in ({}, {"file": 9101}, {"file": "0"}, {"file": "-4"}, {"file": "x"}, {"file": "2147483648"}):
        bad(e.req("stickers.file", **f)[0], "bad_request", "file")

    # the favourites
    r, _ = e.req("sticker.fave", file="9101", on=True)
    assert r["ok"], r
    r, _ = e.req("stickers.get", set="faves")
    assert [s["file"] for s in r["result"]["stickers"]] == ["9102", "9101"], r
    r, _ = e.req("sticker.fave", file="9102", on=False)
    assert r["ok"], r
    r, _ = e.req("stickers.get", set="faves")
    assert [s["file"] for s in r["result"]["stickers"]] == ["9101"], r
    bad(e.req("sticker.fave", file="9190", on=True)[0], "td", "STICKER_ID_INVALID")
    bad(e.req("sticker.fave", file="9101")[0], "bad_request", "on")
    bad(e.req("sticker.fave", file="9101", on="yes")[0], "bad_request", "on")
    bad(e.req("sticker.fave", on=True)[0], "bad_request", "file")

    # sending
    r, evs = e.req("sticker.send", chat="2", file="9101")
    evs += e.events(0.5)
    assert r["ok"] and r["result"]["id"], r
    assert e.q("select count(*) from messages where id = '%s' and chat = '2'" % r["result"]["id"]) == [["1"]]
    r, _ = e.req("sticker.send", chat="2", file="9102", quote="10")
    assert r["ok"], r
    r, _ = e.req("sticker.send", chat="2", file="9103", topic=3)
    assert r["ok"], r
    r, _ = e.req("sticker.send", chat="2", file="9104", thread="10")
    assert r["ok"], r
    bad(e.req("sticker.send", chat="2", file="9103", topic=3, thread="10")[0], "bad_request")
    bad(e.req("sticker.send", chat="2", file="9103", quote="x")[0], "bad_request")
    bad(e.req("sticker.send", chat="2", file="x")[0], "bad_request", "file")
    bad(e.req("sticker.send", file="9101")[0], "bad_request")
    bad(e.req("sticker.send", chat="x", file="9101")[0], "bad_request")
    e.events(0.5)
    e.stop()
finally:
    e.stop(check=False)
print("ALL OK")

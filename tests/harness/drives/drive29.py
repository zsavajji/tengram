"""A finished call's own Hub item, apart from its chat's, and msg.info. The fake numbers a notification's message 1101, 1102, ...
in the order the notifications are made, so a call's message can come first, as TDLib sends it."""
from harness import *
import json
import re

DATA = data_dir("data")
HJ = DATA + "/hub.json"


def lines(e):
    return e.logtext().splitlines()


def step(e, *cmds, t=0.35):
    """The fake does cmds; the Hub calls they caused."""
    k = len(lines(e))
    for c in cmds:
        e.cmd(c)
    time.sleep(t)
    return [l.split("hub: ", 1)[1] for l in lines(e)[k:] if re.search(r"hub: (call item|item|remove)", l)]


def saved():
    return json.load(open(HJ))


def bare(items):
    return [re.sub(r" body=.*", "", i) for i in items]


e = Eng("29a", DATA, ready=True, exe="tengramd_host")
try:
    e.events(0.8)
    # a missed call: its message first (read), then its notification (unread, alerts); the chat has no item
    assert bare(step(e, "newmsg 2 1101 12 0 0 call")) == ["call item 2 unread=0 alert=0 new=1"]
    assert step(e, "notif 2 m 1 5 0 6000 1 call") == ["call item 2 unread=1 alert=1 new=0 body=17 bytes"]  # "Missed voice call"
    assert saved()["chats"] == [] and [(c["msg"], c["unread"], c["counted"]) for c in saved()["calls"]] == [("1101", True, True)]
    # a text after it: the chat's item says one message, though TDLib counts two
    assert bare(step(e, "notif 2 m 2 5 0 6001 1 text hello")) == ["item 2 unread=1 alert=1 new=1"]
    # a second missed call leaves the chat's item as it is
    assert bare(step(e, "newmsg 2 1103 12 0 0 call", "notif 2 m 3 5 0 6002 1 call")) == [
        "call item 2 unread=0 alert=0 new=1", "call item 2 unread=1 alert=1 new=0"]
    # read up to the text: the first call and the text are read, the second call isn't
    assert bare(step(e, "readin 2 1102 1", "notifclear 2 m 1")) == ["call item 2 unread=0 alert=0 new=0", "item 2 unread=0 alert=0 new=0"]
    # the first call's notification again (a newer one was deleted): nothing changes. The rest is read
    assert bare(step(e, "readin 2 1103 0", "notifclear 2 m 0")) == ["call item 2 unread=0 alert=0 new=0"]
    print("missed calls and the chat's own item ok")

    # calls that weren't missed: read, no alert, with their length
    assert step(e, "newmsg 2 1200 99 1 0 callok") == ["call item 2 unread=0 alert=0 new=1 body=25 bytes"]  # "Outgoing video call, 1:05"
    assert step(e, "newmsg 2 1201 12 0 0 callok") == ["call item 2 unread=0 alert=0 new=1 body=25 bytes"]
    # missed in a chat read past it already (another device): nothing of it is counted
    assert bare(step(e, "readin 1 1300 0", "newmsg 1 1250 12 0 0 call")) == ["call item 1 unread=0 alert=0 new=1"]
    assert [c["counted"] for c in saved()["calls"]] == [False] * 5
    print("outgoing and answered calls ok")

    # the Hub's menu on one call: that item alone
    uri = "pim:application/vnd.zsavajji.tengram.call:1413960269:call_chat_2_1201"
    k = len(lines(e))
    assert bare(step(e, "invoke com.zsavajji.tengram.MARKUNREAD %s -" % uri)) == ["call item 2 unread=1 alert=0 new=0"]
    assert bare(step(e, "invoke com.zsavajji.tengram.MARKREAD %s -" % uri)) == ["call item 2 unread=0 alert=0 new=0"]
    assert step(e, "invoke bb.action.DELETE %s -" % uri) == ["remove call 2"]
    assert step(e, "invoke bb.action.DELETE pim:x:1:call_chat_2 -") == ["remove call 2"]  # the ringing one
    assert not [l for l in lines(e)[k:] if "FAKE viewMessages" in l or "FAKE toggleChat" in l], "the chat is left alone"
    assert "1201" not in [c["msg"] for c in saved()["calls"]]
    # deleted in Telegram
    assert step(e, "delete 2 1 1200") == ["remove call 2"]
    # Mark Prior Read takes the unread calls too, one Hub call at a time
    step(e, "newmsg 3 1104 12 0 0 call", "notif 3 m 1 5 0 6010 1 call")
    # (the fake asks from its own thread: the update after it wakes the engine, as a real invoke does itself)
    assert bare(step(e, "invoke bb.action.MARKPRIORREAD - 6100000", "readout 3 1", t=0.6)) == ["call item 3 unread=0 alert=0 new=0"]
    assert [c["counted"] for c in saved()["calls"] if c["msg"] == "1104"] == [True], "read in the Hub alone"
    # deleted from the Hub before it was read: gone there, still left out of the chat's count
    assert step(e, "invoke bb.action.DELETE pim:x:1:call_chat_3_1104 -") == ["remove call 3"]
    assert [(c["shown"], c["counted"]) for c in saved()["calls"] if c["msg"] == "1104"] == [(False, True)]
    print("the items' actions ok")

    # thirty stay in the Hub
    got = step(e, *["newmsg 2 %d 99 1 0 callok" % (2000 + i) for i in range(31)], t=0.8)
    assert len([g for g in got if g.startswith("remove call")]) == 4 and sum(c["shown"] for c in saved()["calls"]) == 30, got
    print("the oldest leave ok")

    # msg.info
    e.cmd("newmsg 2 2104 99 1 0 text x")
    for m in ("2 2004", "2 2005", "2 2006", "2 2007", "4 4001"):
        e.cmd("newmsg %s 99 1 0 text ours" % m)
    e.cmd("chatnew 5020 1 Sandbox")
    e.cmd("smsg 101 text hello")
    e.cmd("readout 2 2005")
    e.events(0.5)

    def info(chat, id):
        r, _ = e.req("msg.info", chat=chat, id=id)
        assert r["ok"], r
        return r["result"]

    none = {"edited": 0, "read": False, "readAt": 0, "why": "", "played": False, "people": []}
    assert info("2", "2004") == dict(none, sent=6000, read=True, readAt=5555)
    assert info("2", "2005") == dict(none, sent=6000, read=True)
    assert info("2", "2006") == dict(none, sent=6000), "TDLib has no properties: what is known still comes"
    assert info("2", "2007") == dict(none, sent=6000)
    assert info("4", "4001")["why"] == "theirs"
    r = info("5020", "101")
    assert [(p["jid"], p["name"], p["at"]) for p in r["people"]] == [("12", "Bob Brown", 5600), ("11", r["people"][1]["name"], 5500)], r
    r, _ = e.req("msg.info", chat="2", id="424242")
    assert r["error"]["code"] == "td", r
    r, _ = e.req("msg.info", chat="2")
    assert r["error"]["code"] == "bad_request", r
    print("msg.info ok")
    e.stop()

    # a restart: TDLib counts chat 3's missed call still, the Hub hears nothing of it
    e = Eng("29b", DATA, ready=True, exe="tengramd_host")
    time.sleep(0.5)
    assert bare(step(e, "active 3:m:1:6100")) == []
    assert bare(step(e, "notif 3 m 2 5 0 6200 1 text one")) == ["item 3 unread=1 alert=1 new=1"]
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

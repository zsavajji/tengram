"""An incoming call's ringtone and its Hub item (ring.cpp): the item goes in once the tone plays, or after 1 s, and alerts only when the app isn't
on screen; the chosen tone, with the stock one behind it. The fake's `ring <user>` and `ringoff <user>` are the call, its tone starts in 0.1 s,
one with "slow" in its path in 2 s, one with "gone" never."""
from harness import *

STOCK = "/usr/share/sounds/notification_phone_ringer.wav"
e = Eng("1", data_dir("data"), ready=True)


def wait(what, most=5):
    end = time.time() + most
    while not what():
        assert time.time() < end, "waited in vain"
        time.sleep(0.01)


def ring(off=True):
    """A call from chat 1, until its item is in the Hub: the log's lines on the tone and the item, in order, and how long the item took."""
    k = len(e.logtext())
    got = lambda: [l.split("] ", 1)[1] for l in e.logtext()[k:].splitlines() if "] ringtone" in l or "] hub: call item" in l]
    start = time.time()
    e.cmd("ring 1")
    wait(lambda: any("call item" in l for l in got()))
    took = time.time() - start
    if off:
        e.cmd("ringoff 1")
        wait(lambda: "hub: remove call 1" in e.logtext()[k:])
    return [l.split(" new=")[0] for l in got()], took


ITEM = "hub: call item 1 unread=1 alert=%d"
try:
    e.events(0.8)
    # the app is not on screen: the tone, then an alerting item
    assert ring()[0] == ["ringtone " + STOCK, ITEM % 1]
    # the chosen tone; one that is gone
    assert e.req("prefs.set", ringtone="/tones/mine ü.mp3")[0]["ok"]
    assert json.load(open(os.path.join(HERE, "data", "prefs.json")))["ringtone"] == "/tones/mine ü.mp3"
    assert ring()[0] == ["ringtone /tones/mine ü.mp3", ITEM % 1]
    assert e.req("prefs.set", ringtone="/tones/gone.mp3")[0]["ok"]
    assert ring()[0] == ["ringtone /tones/gone.mp3: mm-renderer failed at step 6", "ringtone " + STOCK, ITEM % 1]
    for bad in ("mine.mp3", 5, "/" + "x" * 1024):
        assert e.req("prefs.set", ringtone=bad)[0]["error"]["code"] == "bad_request", bad
    # a tone that takes long: the item comes after 1 s all the same, once
    assert e.req("prefs.set", ringtone="/tones/slow.mp3")[0]["ok"]
    k = len(e.logtext())
    lines, took = ring(off=False)
    assert lines == [ITEM % 1] and 0.9 < took < 1.8, (lines, took)
    wait(lambda: "ringtone /tones/slow.mp3" in e.logtext()[k:])
    time.sleep(0.2)
    assert e.logtext()[k:].count("hub: call item") == 1
    e.cmd("ringoff 1")
    wait(lambda: "hub: remove call 1" in e.logtext()[k:])
    # a call over before its tone plays leaves no item
    k = len(e.logtext())
    e.cmd("ring 1")
    e.cmd("ringoff 1")
    wait(lambda: "hub: remove call 1" in e.logtext()[k:])
    time.sleep(1.2)
    assert "hub: call item" not in e.logtext()[k:]
    # the app on screen shows the call: no alert; the Hub card doesn't
    assert e.req("prefs.set", ringtone="")[0]["ok"]
    assert e.req("ui.state", fullscreen=True, openChat="", card=False)[0]["ok"]
    assert ring()[0] == ["ringtone " + STOCK, ITEM % 0]
    assert e.req("ui.state", fullscreen=True, openChat="", card=True)[0]["ok"]
    assert ring()[0] == ["ringtone " + STOCK, ITEM % 1]
    assert e.req("ui.state", fullscreen=True, card="x")[0]["error"]["code"] == "bad_request"
    e.stop()
finally:
    e.stop(check=False)
print("drive31: ok")

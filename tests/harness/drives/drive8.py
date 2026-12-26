from harness import *

Eng.exe = "tengramd_fast"
Eng.auto_download = True  # this drive compares prefs.json whole

def login(e):
    assert e.req("link.phone", phone="+39 1")[0]["ok"]
    assert e.req("link.code", code="12345")[0]["ok"]
    e.events(0.6)

def lines(e):
    return open(e.logpath).read().splitlines()

def find(e, text, start=0):
    for i, l in enumerate(lines(e)):
        if i >= start and text in l:
            return i
    return -1

def at(line):  # the ms in "[   123] text"
    return int(line[1:line.index("]")])

def wait_for(e, text, t=6.0, start=0):
    end = time.time() + t
    while time.time() < end:
        i = find(e, text, start)
        if i >= 0: return i
        time.sleep(0.02)
    raise AssertionError("not in the log: %s\n%s" % (text, "\n".join(lines(e)[-25:])))

def wait_any(e, texts, t=1.5, start=0):
    end = time.time() + t
    while time.time() < end:
        for x in texts:
            i = find(e, x, start)
            if i >= 0: return i
        time.sleep(0.02)
    raise AssertionError("not in the log: %s\n%s" % (texts, "\n".join(lines(e)[-25:])))

def count(e, text): return sum(1 for l in lines(e) if text in l)

def second_conn(e):
    info = json.load(open(e.data + "/engine.json"))
    s = socket.create_connection(("127.0.0.1", info["port"]))
    s.sendall(json.dumps({"@": "h", "cmd": "hello", "token": info["token"], "proto": 1}).encode() + b"\n")
    s.recv(4096)
    return s

def ui_state(s, full, id="u"):
    s.sendall(json.dumps({"@": id, "cmd": "ui.state", "fullscreen": full}).encode() + b"\n")
    return json.loads(s.recv(4096))


def ui_open(s, full, chat):
    s.sendall(json.dumps({"@": "u", "cmd": "ui.state", "fullscreen": full, "openChat": chat}).encode() + b"\n")
    return json.loads(s.recv(4096))

def item_lines(e, chat, start=0):
    return [l for i, l in enumerate(lines(e)) if i >= start and "] hub: item %s " % chat in l]

def expect_item(e, chat, rest, start=0, t=2.0):
    want = "hub: item %s %s" % (chat, rest)
    return wait_for(e, want, t, start)

DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
try:
    e = Eng("15", DATA, exe="tengramd_host")
    time.sleep(0.2)
    login(e)
    log = e.logtext()
    assert "FAKE setOption notification_group_count_max=20" in log and "FAKE setOption notification_group_size_max=1" in log, log
    assert "hub: log backend" in log
    # a first audible notification: the account, then the item
    k = len(lines(e))
    e.cmd("notif 2 m 1 5 0 6000 1 text hello")
    i = expect_item(e, 2, "unread=1 alert=1 new=1 body=10 bytes", k)      # "Bob: hello"
    a = find(e, "hub: account add", k)
    assert 0 <= a < i and count(e, "hub: account add") == 1
    # a second one, then a mention: the totals add up, the item is not new
    e.cmd("notif 2 m 2 5 0 6001 1 text second"); expect_item(e, 2, "unread=2 alert=1 new=0 body=11 bytes", i)
    e.cmd("notif 2 n 1 5 0 6002 1 text mention"); expect_item(e, 2, "unread=3 alert=1 new=0 body=12 bytes", i)
    # silent, and without a sound
    e.cmd("notif 1 m 1 5 1 6003 1 text silent msg"); expect_item(e, 1, "unread=1 alert=0 new=1 body=10 bytes", i)
    e.cmd("notif 3 m 1 0 0 6004 1 text soundless"); expect_item(e, 3, "unread=1 alert=0 new=1 body=9 bytes", i)
    assert count(e, "hub: account add") == 1
    print("items, totals, silent ok")

    # the chat open in a UI that is in front does not alert
    b = second_conn(e)
    assert ui_open(b, True, "2")["ok"]
    k = len(lines(e))
    e.cmd("notif 2 m 3 5 0 6005 1 text front"); expect_item(e, 2, "unread=4 alert=0 new=0", k)
    assert ui_open(b, True, "1")["ok"]
    e.cmd("notif 2 m 4 5 0 6006 1 text other chat open"); expect_item(e, 2, "unread=5 alert=1 new=0", k)
    assert ui_open(b, False, "2")["ok"]                                      # open, but not in front
    e.cmd("notif 2 m 5 5 0 6007 1 text not front"); expect_item(e, 2, "unread=6 alert=1 new=0", k)
    b.close(); wait_for(e, "ui: not in front", 1.5)
    print("open chat in front ok")

    # the group going to 0: read; a partial read keeps the count honest
    k = len(lines(e))
    prev = item_lines(e, 2)[-1]; body = prev.split("body=")[1]
    e.cmd("notifclear 2 m 0"); expect_item(e, 2, "unread=1 alert=0 new=0 body=" + body, k)   # the mention is still there
    e.cmd("notifclear 2 n 0"); expect_item(e, 2, "unread=0 alert=0 new=0 body=" + body, k)
    n = len(item_lines(e, 2)); e.cmd("notifclear 2 n 0"); time.sleep(0.3)
    assert len(item_lines(e, 2)) == n, "no second update for the same total"
    print("read ok")

    r, _ = e.req("prefs.set"); assert r["error"]["code"] == "bad_request"
    r, _ = e.req("prefs.set", notifyPreview="no"); assert r["error"]["code"] == "bad_request"
    r, _ = e.req("prefs.set", notifyPreview=False); assert r["ok"], r
    assert json.load(open(DATA + "/prefs.json")) == {"mode": "auto", "batchSecs": 300, "nightBatched": False, "nightFrom": 1380, "nightTo": 420, "notifyPreview": False, "hubDeleteChat": False, "ringtone": "", "language": "", "googleKey": "", "cacheMB": 64, "autoNet": "wifi", "autoPhotos": True, "autoVideoMB": 15, "autoFileMB": 3, "galleryPrivate": False, "galleryGroups": False, "galleryChannels": False, "keepMB": 2048}
    k = len(lines(e))
    e.cmd("notif 1 m 2 5 0 6010 1 text something private"); expect_item(e, 1, "unread=2 alert=1 new=0 body=11 bytes", k)   # "New message"
    r, _ = e.req("prefs.set", notifyPreview=True); assert r["ok"]
    e.cmd("notif 1 m 3 5 0 6011 0 text hidden"); expect_item(e, 1, "unread=3 alert=1 new=0 body=11 bytes", k)           # the notification says no preview
    e.cmd("notifother 1 m 4 5 0 6012 1 text x"); expect_item(e, 1, "unread=4 alert=1 new=0 body=15 bytes", k)          # not a new message: the body is "New secret chat"
    e.cmd("notif 1 m 5 5 0 6013 1 text abcdef"); expect_item(e, 1, "unread=5 alert=1 new=0 body=6 bytes", k)
    print("notifyPreview ok")

    # groups of other types are logged once and ignored
    k = len(lines(e)); n1 = len(item_lines(e, 1))
    for _ in range(2):
        e.cmd("notif 1 s 1 5 0 6014 1 text z"); e.cmd("notif 1 c 1 5 0 6015 1 text z")
    time.sleep(0.4)
    # a secret chat's group ('s') is the chat's Messages group: it updates the item (the two 's' notifications are two item lines) and is not
    # logged as ignored; only the calls' group ('c') is, once.
    assert sum(1 for l in lines(e)[k:] if "notification groups of type" in l) == 1, lines(e)[k:]
    assert "notificationGroupTypeCalls are ignored" in "\n".join(lines(e)[k:])
    assert len(item_lines(e, 1)) == n1 + 2

    hj = DATA + "/hub.json"
    # mknotif numbers messages from 1101. Only the id of the latest preview per chat survives.
    state = {"account": True, "glyph": 5, "lang": "", "chats": ["1", "2", "3"], "read": ["2"],
             "messages": {"1": "1115", "2": "1108", "3": "1105"}}
    assert json.load(open(hj)) == state
    assert oct(os.stat(hj).st_mode & 0o777) == "0o600" and not os.path.exists(hj + ".tmp")
    e.cmd("action read 2"); wait_for(e, "FAKE viewMessages chat=2 ids=1 first=20 force=1", 1.5)
    e.cmd("action unread 2"); wait_for(e, "FAKE toggleChatIsMarkedAsUnread chat=2 1", 1.5)
    k = len(lines(e))
    e.cmd("action delete 3"); wait_for(e, "hub: remove 3", 1.5, k)
    time.sleep(0.2)
    state["chats"].remove("3")
    del state["messages"]["3"]
    assert json.load(open(hj)) == state
    # two UIs, the app and the Hub card: a state for each connection. The card in front on 2 keeps 2 quiet, also when the app
    # says again that it is not in front (its ui.state at a reconnect); with the card off screen 2 alerts. Read again at the
    # end, as the restart below expects.
    app, card = second_conn(e), second_conn(e)
    k = len(lines(e))
    assert ui_open(app, False, "")["ok"] and ui_open(card, True, "2")["ok"]
    e.cmd("notif 2 m 1 5 0 6020 1 text card"); expect_item(e, 2, "unread=1 alert=0 new=0", k)
    assert ui_open(app, False, "")["ok"]
    e.cmd("notif 2 m 2 5 0 6021 1 text app again"); expect_item(e, 2, "unread=2 alert=0 new=0", k)
    assert ui_open(card, False, "2")["ok"]
    e.cmd("notif 2 m 3 5 0 6022 1 text card gone"); expect_item(e, 2, "unread=3 alert=1 new=0", k)
    app.close(); card.close(); wait_for(e, "ui: not in front", 1.5, k)
    e.cmd("notifclear 2 m 0"); expect_item(e, 2, "unread=0 alert=0 new=0", k)
    time.sleep(0.2)
    assert json.load(open(hj))["read"] == ["2"]
    print("two UIs ok")
    log = e.stop()
    secrets = ["hello", "silent msg", "soundless", "something private", "abcdef", "mention"]
    assert all(not any(x in l for x in secrets) for l in log.splitlines() if not l.startswith("FAKE")), "text in the log"
    print("hub.json, actions, no text in the log ok")

    # a restart: the Hub kept chats 1 and 2; TDLib has a group for chat 1 only
    e = Eng("16", DATA, ready=True, exe="tengramd_host")
    wait_for(e, "hub: account known, 2 items from the last run", 2)
    time.sleep(0.3)
    e.cmd("active 1:m:2:6100"); 
    expect_item(e, 1, "unread=2 alert=0 new=0 body=3 bytes", 0, 2)
    # chat 2's item was read when the last run ended (hub.json "read": ["2"]), so the start leaves it: no item line, not "read, once"
    time.sleep(0.3)
    assert count(e, "hub: account add") == 0
    assert len(item_lines(e, 2)) == 0
    assert "FAKE setOption notification_group_count_max=20" in e.logtext()
    # A read preview from the previous run and a restored active notification. Cache eviction, an
    # older message in the same chat and the same id in a different chat all leave them alone.
    assert json.load(open(hj))["messages"] == {"1": "1101", "2": "1119"}
    e.cmd("delete 2 0 1119")
    e.cmd("delete 2 1 1118 1101")
    e.cmd("delete 1 1 1119")
    e.events(0.3)
    assert count(e, "hub: remove") == 0
    e.cmd("delete 2 1 1117 1119")
    wait_for(e, "hub: remove 2")
    e.cmd("delete 1 1 1101")
    wait_for(e, "hub: remove 1")
    e.cmd("notifclear 1 m 0")
    e.events(0.3)
    assert json.load(open(hj))["chats"] == []
    k = len(lines(e))
    e.cmd("notif 1 m 1 5 0 6200 1 text next")
    expect_item(e, 1, "unread=1 alert=1 new=1", k)
    # logout removes the account, and the next login adds it again
    e.events(0.5)  # harness: wait for quiet, the start-up's chats events (photo, rows) must not mix with the logout's
    k = len(lines(e))
    r, _ = e.req("link.logout"); assert r["ok"]
    wait_for(e, "hub: account remove", 2, k)
    e.events(0.6)
    assert json.load(open(hj)) == {"account": False, "glyph": 5, "lang": "", "chats": [], "read": []}
    time.sleep(0.5)                                  # the fake's new client is ready at once (a saved session)
    k = len(lines(e))
    e.cmd("notif 2 m 1 5 0 7000 1 text again"); expect_item(e, 2, "unread=1 alert=1 new=1 body=10 bytes", k)
    assert find(e, "hub: account add", k) >= 0
    e.stop()
    print("restart and logout ok")

    # no Hub: logged once, nothing asked of TDLib, nothing written
    shutil.rmtree(DATA + "x", ignore_errors=True)
    e = Eng("17", DATA + "x", exe="tengramd_nohub")
    time.sleep(0.2); login(e)
    e.cmd("notif 2 m 1 5 0 6000 1 text hello"); time.sleep(0.4)
    log = e.logtext()
    assert log.count("hub: not available") == 1 and "hub: item" not in log and "notification_group" not in log
    assert not os.path.exists(DATA + "x/hub.json")
    e.stop()
    print("no hub ok")
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    for f in sorted(os.listdir(HERE)):
        if f.startswith("eng-1") and f.endswith(".log") and os.path.getmtime(os.path.join(HERE, f)) > time.time() - 120:
            print("=====", f); print("\n".join(open(os.path.join(HERE, f)).read().splitlines()[-25:]))
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

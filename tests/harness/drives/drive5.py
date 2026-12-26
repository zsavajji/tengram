from harness import *

Eng.exe = "tengramd_fast"
Eng.auto_download = True  # this drive checks that no prefs.json is there before the first prefs.set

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

DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
try:
    T0 = time.time()
    e = Eng("10", DATA)
    time.sleep(0.2)
    for cmd, f in [("ui.state", {}), ("ui.state", {"fullscreen": "true"}), ("ui.state", {"fullscreen": 1}), ("ui.state", {"fullscreen": True, "openChat": 5}),
                   ("prefs.set", {}), ("prefs.set", {"mode": "x"}), ("prefs.set", {"mode": 5}), ("prefs.set", {"batchSecs": 0}), ("prefs.set", {"batchSecs": 3601}),
                   ("prefs.set", {"batchSecs": "60"}), ("prefs.set", {"batchSecs": 1.5}), ("prefs.set", {"mode": "auto", "batchSecs": 7200})]:
        r, _ = e.req(cmd, **f)
        assert r["ok"] is False and r["error"]["code"] == "bad_request", (cmd, f, r)
    assert not os.path.exists(DATA + "/prefs.json")
    r, _ = e.req("ui.state", fullscreen=False, openChat=""); assert r["ok"], r      # accepted before the login
    print("bad requests ok")
    login(e)
    assert find(e, "FAKE setOption online=0") >= 0
    assert find(e, "FAKE setNetworkType") < 0
    time.sleep(0.3)
    assert idle_timeout(int(open(os.path.join(HERE, "poll-10.txt")).read().split("\n")[-2].split()[1]))
    print("instant at start: no network call, poll(-1)")

    # batched, nobody in front: offline, then a sync, then offline
    r, evs = e.req("prefs.set", mode="batched", batchSecs=2); assert r["ok"], r
    assert os.path.exists(DATA + "/prefs.json") and not os.path.exists(DATA + "/prefs.json.tmp")
    assert oct(os.stat(DATA + "/prefs.json").st_mode & 0o777) == "0o600"
    assert json.load(open(DATA + "/prefs.json")) == {"mode": "batched", "batchSecs": 2, "nightBatched": False, "nightFrom": 1380, "nightTo": 420, "notifyPreview": True, "hubDeleteChat": False, "ringtone": "", "language": "", "googleKey": "", "cacheMB": 64, "autoNet": "wifi", "autoPhotos": True, "autoVideoMB": 15, "autoFileMB": 3, "galleryPrivate": False, "galleryGroups": False, "galleryChannels": False, "keepMB": 2048}
    i = wait_for(e, "mode: offline, next sync in 2 s")
    assert find(e, "FAKE setNetworkType none") >= 0
    evs += e.events(0.2)
    assert {"ev": "conn", "state": "offline"} in evs, evs
    s1 = wait_for(e, "mode: sync", 4, i)
    d1 = wait_for(e, "mode: sync done", 4, s1)
    off2 = wait_for(e, "mode: offline, next sync in 2 s", 2, d1)
    L = lines(e)
    ms = at(L[d1]) - at(L[s1])
    sync_line = L[d1]
    print(sync_line, "| offline again at", at(L[off2]) - at(L[d1]), "ms after, sync started", at(L[s1]) - at(L[i]), "ms after the first offline")
    assert 1900 <= at(L[s1]) - at(L[i]) <= 2400, (L[i], L[s1])
    assert 650 <= ms <= 1200, sync_line          # ready at ~200, last update at ~500, quiet 300
    assert "4 updates" in sync_line, sync_line   # connecting, ready, two chat titles
    assert find(e, "FAKE setNetworkType wifi", s1 - 2) >= 0
    print("batched cycle ok")

    # the UI comes to the front while offline: online at once; its connection closes: offline again
    while True:                                      # an offline period: the last mode line says offline
        mode_lines = [l for l in lines(e) if l.startswith("[") and "] mode: " in l]
        if "mode: offline" in mode_lines[-1] and at(mode_lines[-1]) < int((time.time() - T0) * 1000) - 150: break
        time.sleep(0.05)
    n_online = count(e, "FAKE setOption online=1")
    b = second_conn(e)
    t = time.time()
    r = ui_state(b, True); assert r["ok"], r
    wait_for(e, "mode: online (", 1.5)
    assert time.time() - t < 1.0
    assert count(e, "FAKE setOption online=1") == n_online + 1
    assert find(e, "ui: in front") >= 0
    time.sleep(2.6)                                   # longer than batchSecs: no sync while the UI is in front
    L = lines(e)
    k = max(i for i, l in enumerate(L) if "mode: online (" in l)
    assert not any(l.endswith("] mode: sync") for l in L[k:]), L[k:]
    b.close()
    wait_for(e, "ui: not in front", 2)
    j = wait_for(e, "mode: offline, next sync in 2 s", 2, k)
    assert count(e, "FAKE setOption online=0") >= 2
    print("ui in front / connection closed ok")

    # the UI comes during a sync: the sync ends at once, the network stays on
    wait_for(e, "mode: sync", 4, j)
    s2 = find(e, "mode: sync", j)
    b = second_conn(e)
    ui_state(b, True)
    d = wait_for(e, "mode: sync done", 1.5, s2)
    on = wait_for(e, "ui: in front", 1.5, s2)
    assert find(e, "mode: offline", s2) < 0 or find(e, "mode: offline", s2) > d + 1
    b.close()
    wait_for(e, "mode: offline, next sync in 2 s", 2, d)
    print("ui during a sync ok")

    # instant: online at once; and idle with poll(-1)
    r, _ = e.req("prefs.set", mode="instant"); assert r["ok"]
    wait_for(e, "mode: online (", 2)
    time.sleep(0.6)
    assert idle_timeout(int(open(os.path.join(HERE, "poll-10.txt")).read().split("\n")[-2].split()[1]))
    time.sleep(2.5)
    assert sum(1 for l in lines(e) if l.endswith("] mode: sync")) == count(e, "mode: sync done"), "no sync once instant"
    print("instant ok")

    # night schedule: batched inside its hours once the screen has been off (1 s here), whatever the mode
    m = time.localtime().tm_hour * 60 + time.localtime().tm_min
    k = len(lines(e))
    # the hours depend on the clock: over a side connection, which the transcript does not record
    def hours(**f):
        b = second_conn(e)
        b.sendall(json.dumps(dict(f, **{"@": "n", "cmd": "prefs.set"})).encode() + b"\n")
        assert json.loads(b.recv(4096))["ok"]
        b.close()
    hours(nightBatched=True, nightFrom=(m - 1) % 1440, nightTo=(m + 5) % 1440)
    time.sleep(1.5)
    assert find(e, "mode: offline", k) < 0, "\n".join(lines(e)[k:])                    # the screen is on
    e.cmd("screen 0"); k = wait_for(e, "screen: off", 1, k)
    assert e.req("ui.state", fullscreen=False)[0]["ok"]                              # wakes the idle loop: the fake calls from its own thread
    j = wait_for(e, "mode: offline, next sync in", 3, k)
    assert lines(e)[j].endswith("(night)"), lines(e)[j]
    e.cmd("screen 1"); k = wait_for(e, "screen: on", 1, j)
    wait_for(e, "mode: online (instant)", 1, k)
    k = len(lines(e))
    hours(nightFrom=(m + 60) % 1440, nightTo=(m + 120) % 1440)
    e.cmd("screen 0"); wait_for(e, "screen: off", 1, k)
    assert e.req("ui.state", fullscreen=False)[0]["ok"]
    time.sleep(2.5)
    assert find(e, "mode: offline", k) < 0, "\n".join(lines(e)[k:])                    # outside the hours
    e.cmd("screen 1"); wait_for(e, "screen: on", 1, k)
    for f in [{"nightFrom": 1440}, {"nightBatched": "x"}]:
        r, _ = e.req("prefs.set", **f)
        assert r["ok"] is False and r["error"]["code"] == "bad_request", (f, r)
    r, _ = e.req("prefs.set", nightBatched=False, nightFrom=1380, nightTo=420); assert r["ok"], r
    print("night schedule ok")

    # auto follows our own status
    r, _ = e.req("prefs.set", mode="auto"); assert r["ok"]
    k = len(lines(e))
    e.cmd("otherstatus 11 online"); time.sleep(0.2)
    assert find(e, "own status", k) < 0
    e.cmd("ownstatus online -5"); wait_for(e, "own status: online, expires in -", 1, k)       # already expired: not online
    time.sleep(0.2); assert find(e, "mode: offline", k) < 0
    e.cmd("ownstatus online 600"); wait_any(e, ["own status: online, expires in 600 s", "own status: online, expires in 599 s"], 1, k)
    wait_for(e, "mode: offline, next sync in 2 s", 1, k)
    k2 = len(lines(e))
    e.cmd("ownstatus offline"); wait_for(e, "own status: offline", 1, k2)
    wait_for(e, "mode: online (", 1, k2)
    e.cmd("ownstatus online 600"); wait_for(e, "mode: offline", 1.5, k2)
    # the UI in front: online, and our status updates are not believed
    b = second_conn(e); ui_state(b, True)
    k3 = wait_for(e, "ui: in front", 1.5, k2)
    e.cmd("ownstatus online 600"); wait_for(e, "(ignored: the UI is in front)", 1, k3)
    time.sleep(0.3)
    b.close()                                          # the value stayed false: no batched mode
    wait_for(e, "ui: not in front", 1.5, k3)
    time.sleep(2.5)
    assert find(e, "mode: offline", k3) < 0 and find(e, "mode: sync", k3) < 0, "\n".join(lines(e)[k3:])
    e.cmd("ownstatus online 600"); wait_for(e, "mode: offline, next sync in 2 s", 1.5, k3)    # until an update says so
    print("auto and own status ok")

    # a logout with the network off: it goes on, so that the logout can get through
    k4 = len(lines(e))
    r, _ = e.req("link.logout"); assert r["ok"], r
    wait_for(e, "mode: online (", 2, k4)
    wait_for(e, "mode: online (", 2, k4)
    e.events(0.5)
    print("logout ok")
    e.stop()

    # prefs.json survives a restart; a missing or bad file means the defaults
    assert json.load(open(DATA + "/prefs.json")) == {"mode": "auto", "batchSecs": 2, "nightBatched": False, "nightFrom": 1380, "nightTo": 420, "notifyPreview": True, "hubDeleteChat": False, "ringtone": "", "language": "", "googleKey": "", "cacheMB": 64, "autoNet": "wifi", "autoPhotos": True, "autoVideoMB": 15, "autoFileMB": 3, "galleryPrivate": False, "galleryGroups": False, "galleryChannels": False, "keepMB": 2048}
    open(DATA + "/prefs.json", "w").write('{"mode":"batched","batchSecs":7}')
    e = Eng("11", DATA, ready=True)
    wait_for(e, "prefs: mode batched, every 7 s", 2)
    wait_for(e, "mode: offline, next sync in 7 s", 3)     # (a first sync only when the engine is not busy at the start)
    e.stop()
    for content in ['{"mode":"bogus","batchSecs":99}', 'not json', '']:
        open(DATA + "/prefs.json", "w").write(content)
        e = Eng("12", DATA, ready=True)
        time.sleep(0.5)
        want = "mode auto, every 99 s" if "99" in content else None
        assert (find(e, "prefs: " + want) >= 0) if want else (find(e, "prefs:") < 0), "\n".join(lines(e))
        assert find(e, "FAKE setNetworkType") < 0                            # auto, nobody elsewhere: instant
        e.stop()
    os.remove(DATA + "/prefs.json")
    e = Eng("13", DATA, ready=True); time.sleep(0.4)
    assert find(e, "prefs:") < 0 and find(e, "FAKE setNetworkType") < 0
    e.stop()
    print("prefs.json ok")

    # a sync that never gets ready ends at its limit (3 s in the test build)
    shutil.rmtree(DATA + "x", ignore_errors=True)
    e = Eng("14", DATA + "x", ready=False, extra={"FAKE_NEVER_READY": "1"})
    time.sleep(0.2); login(e)
    r, _ = e.req("prefs.set", mode="batched", batchSecs=1); assert r["ok"]
    s = wait_for(e, "mode: sync", 4)
    d = wait_for(e, "mode: sync done", 6, s)
    L = lines(e)
    print(L[d])
    assert 2900 <= at(L[d]) - at(L[s]) <= 3400 and "never ready" in L[d], (L[s], L[d])
    wait_for(e, "mode: offline, next sync in 1 s", 2, d)
    e.stop()
    print("never ready ok")
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    for f in sorted(os.listdir(HERE)):
        if f.startswith("eng-1") and f.endswith(".log") and os.path.getmtime(os.path.join(HERE, f)) > time.time() - 120:
            print("=====", f); print("\n".join(open(os.path.join(HERE, f)).read().splitlines()[-30:]))
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

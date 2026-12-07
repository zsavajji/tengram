from harness import *

Eng.exe = "tengramd_fast"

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



HOST = os.path.join(BIN, "tengramd_host")
FAST = os.path.join(BIN, "tengramd_fast")
DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
HOME = os.path.join(HERE, "home")
os.makedirs(HOME)
env = dict(os.environ, TG_API_ID="1", TG_API_HASH="h", HOME=HOME)  # never the real HOME: without --data the engine works in it
try:
    # ---- the flag
    out = subprocess.run([HOST, "-h"], capture_output=True, text=True)
    assert out.returncode == 0 and "[--service]" in out.stdout and "headless service" in out.stdout, out
    # CHANGED: the data folder is --data <dir> (c8d1fb8, 2026-11-17: "a stray argument is no longer the data folder"), and without it the
    # engine is the packaged service working in HOME, its log in HOME/logs/tengramd.log. What is a usage error (exit 2) now is no HOME at all.
    nohome = {k: v for k, v in env.items() if k != "HOME"}
    for args in ([], ["--service"], ["-x"], [DATA, "--bogus"]):
        r = subprocess.run([HOST] + args, capture_output=True, text=True, env=nohome)
        assert r.returncode == 2 and "usage" in r.stderr, (args, r)
    # A stray argument is logged and ignored, the engine runs in HOME as the service (was: exit 2 for [DATA, "--bogus"] and [DATA, "other"]).
    p = subprocess.Popen([HOST, DATA, "--bogus"], env=dict(env, FAKE_STDIN="1"), stdin=subprocess.PIPE, stderr=subprocess.DEVNULL)
    end = time.time() + 5
    while not os.path.exists(HOME + "/engine.json"):
        assert time.time() < end, "no engine.json in HOME"
        time.sleep(0.05)
    p.send_signal(signal.SIGTERM); assert p.wait(10) == 0
    hlog = open(HOME + "/logs/tengramd.log").read()
    assert "start: service, data " + HOME + ", ignored: [" + DATA + "] [--bogus]" in hlog, hlog
    # --data names the folder and a stray argument beside it is ignored too
    p = subprocess.Popen([HOST, "--data", DATA, "other"], env=dict(env, FAKE_STDIN="1"), stdin=subprocess.PIPE, stderr=subprocess.PIPE)
    end = time.time() + 5
    while not os.path.exists(DATA + "/engine.json"):
        assert time.time() < end, "no engine.json"
        time.sleep(0.05)
    p.send_signal(signal.SIGTERM); assert p.wait(10) == 0
    assert "start: test run, data " + DATA + ", ignored: [other]" in p.stderr.read().decode()
    shutil.rmtree(DATA, ignore_errors=True)
    print("flag ok")

    # ---- the network before the login: remembered, told to TDLib when it is ready
    e = Eng("20", DATA, exe="tengramd_host")
    time.sleep(0.2)
    e.cmd("network 0 1"); wait_for(e, "network: none", 1)
    time.sleep(0.2); assert find(e, "FAKE setNetworkType") < 0
    login(e)
    wait_for(e, "FAKE setNetworkType none", 1)
    # ---- instant mode: none while wanted on -> None, back -> the type
    k = len(lines(e))
    e.cmd("network 1 1"); wait_for(e, "network: wifi", 1, k); wait_for(e, "FAKE setNetworkType wifi", 1, k)
    k = len(lines(e))
    e.cmd("network 1 0"); wait_for(e, "network: mobile", 1, k); wait_for(e, "FAKE setNetworkType mobile", 1, k)
    e.cmd("network 0 0"); wait_for(e, "network: none", 1, k); wait_for(e, "FAKE setNetworkType none", 1, k)
    k = len(lines(e))
    e.cmd("network 1 1"); wait_for(e, "FAKE setNetworkType wifi", 1, k)
    time.sleep(0.5)                                   # the fake's connection settles
    k = len(lines(e))
    e.cmd("network 1 1"); time.sleep(0.3)
    assert not any("network:" in l or "setNetworkType" in l for l in lines(e)[k:]), "no change, no line, no call"
    print("network types ok")
    e.stop()

    # ---- batched: a change during the offline period sends nothing; the sync then goes on with the type
    shutil.rmtree(DATA + "b", ignore_errors=True)
    e = Eng("21", DATA + "b", exe="tengramd_fast"); time.sleep(0.2); login(e)
    r, _ = e.req("prefs.set", mode="batched", batchSecs=2); assert r["ok"]
    i = wait_for(e, "mode: offline, next sync in 2 s", 2)
    wait_for(e, "FAKE setNetworkType none", 1)
    n = count(e, "FAKE setNetworkType")
    e.cmd("network 0 1"); wait_for(e, "network: none", 1, i)
    e.cmd("network 1 0"); wait_for(e, "network: mobile", 1, i)
    time.sleep(0.3)
    assert count(e, "FAKE setNetworkType") == n, "nothing sent while the mode keeps the network off"
    s = wait_for(e, "mode: sync", 4, i)
    wait_for(e, "FAKE setNetworkType mobile", 1, i)                  # the sync's network is the last known type
    assert find(e, "FAKE setNetworkType wifi", i) < 0
    k = len(lines(e))
    e.cmd("network 0 0"); wait_for(e, "FAKE setNetworkType none", 1, k)     # no network during a sync: told so
    e.cmd("network 1 1"); wait_for(e, "FAKE setNetworkType wifi", 1, k)
    wait_for(e, "mode: sync done", 4, s)
    print("network in batched mode ok")
    e.stop()

    # ---- the ids, and an item action to notifier_action
    shutil.rmtree(DATA + "c", ignore_errors=True)
    e = Eng("22", DATA + "c", exe="tengramd_host"); time.sleep(0.2); login(e)
    for chat, want in ((1001, "chat_1001"), (-1001234567890, "chat_n1001234567890"), (7, "chat_7"), (-5, "chat_n5")):
        e.cmd("idtest %d" % chat); wait_for(e, "FAKE id %d %s -> 1 %d" % (chat, want, chat), 1)
    uri = "pim:application/vnd.zsavajji.tengram.chat:1413960269:chat_2"
    k = len(lines(e))
    e.cmd("invoke com.zsavajji.tengram.MARKREAD %s -" % uri)                       # the id in the URI
    wait_for(e, "FAKE viewMessages chat=2 ids=1 first=20 force=1", 1, k)
    assert find(e, "invoke: com.zsavajji.tengram.MARKREAD mime application/vnd.zsavajji.tengram.chat uri " + uri, k) >= 0
    k = len(lines(e))
    e.cmd("invoke com.zsavajji.tengram.MARKUNREAD - " + '{"attributes":{"sourceId":"chat_n1001234567890","messageid":"x"}}')   # in the data, a negative chat
    wait_for(e, "FAKE toggleChatIsMarkedAsUnread chat=-1001234567890 1", 1, k)
    k = len(lines(e))
    # CHANGED: com.zsavajji.tengram.DELETE is gone; the Hub's own Delete is bb.action.DELETE, unbound (hub.cpp hub_invoked, 5075412)
    e.cmd("invoke bb.action.DELETE - {\"userData\":\"chat_3\"}"); wait_for(e, "hub: remove 3", 1, k)
    k = len(lines(e))
    e.cmd("invoke bb.action.START - -"); wait_for(e, "invoke: bb.action.START", 1, k); time.sleep(0.2)
    e.cmd("invoke com.zsavajji.tengram.MARKREAD - nothing"); wait_for(e, "invoke: no chat in it", 1, k)
    e.cmd("invoke com.zsavajji.tengram.MARKREAD - chat_x12"); wait_for(e, "invoke: no chat in it", 1, k)
    assert count(e, "FAKE viewMessages") == 1 and count(e, "FAKE toggleChatIsMarkedAsUnread") == 1
    print("ids and invoke ok")
    e.stop()

    # ---- --service: the UDS backend, and a fresh registration forgets hub.json
    shutil.rmtree(DATA + "d", ignore_errors=True); os.makedirs(DATA + "d")
    # CHANGED: the file is written as the engine writes it now, with glyph 5 and lang (a file without a glyph is an old account: the engine
    # removes and re-adds it, "the account has glyph 0, re-added with 5"; notifier.cpp kGlyph, 5075412)
    open(DATA + "d/hub.json", "w").write('{"account":true,"glyph":5,"lang":"","chats":["1","2"],"read":[]}')
    def service_run(tag, extra):  # as Eng, with the engine's own flag --service (its stub Hub backend traces: transcript)
        return Eng(tag, DATA + "d", ready=True, extra=extra, args=["--service"], hello=False)
    p = service_run("23", {})
    time.sleep(1.0)
    log = p.logtext()
    assert "FAKE bb10_start" in log and "FAKE hubuds_open" in log and "hub: log backend" not in log, log
    assert "hub: account known, 2 items from the last run" in log
    # CHANGED: "read": the two items nothing is shown for are read at the start and hub.json says so (notifier.cpp active_update, 2026-11-20)
    assert json.load(open(DATA + "d/hub.json")) == {"account": True, "glyph": 5, "lang": "", "chats": ["1", "2"], "read": ["1", "2"]}
    p.cmd("notif 2 m 1 5 0 6000 1 text hello"); time.sleep(0.4)
    assert "FAKE hubuds_item chat_2 unread=1 alert=1 new=0" in p.logtext()
    p.stop()
    p = service_run("24", {"FAKE_HUB_FRESH": "1"})
    time.sleep(1.0)
    log = p.logtext()
    assert "hub: new to the Hub, hub.json is forgotten" in log, log
    assert json.load(open(DATA + "d/hub.json")) == {"account": False, "glyph": 5, "lang": "", "chats": [], "read": []}  # CHANGED: glyph, lang, read
    p.cmd("notif 2 m 1 5 0 6000 1 text hello"); time.sleep(0.4)
    log = p.logtext()
    assert "FAKE hubuds_account 1" in log and "FAKE hubuds_item chat_2 unread=1 alert=1 new=1" in log
    p.stop()
    print("--service backend ok")
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    for f in sorted(os.listdir(HERE)):
        if f.startswith("eng-2") and f.endswith(".log") and os.path.getmtime(os.path.join(HERE, f)) > time.time() - 120:
            print("=====", f); print("\n".join(open(os.path.join(HERE, f)).read().splitlines()[-25:]))
    sys.exit(1)
finally:
    pass

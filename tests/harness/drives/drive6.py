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


scenario = sys.argv[1] if len(sys.argv) > 1 else "normal"  # "never": TDLib never gets ready
DATA = os.path.join(HERE, "data-real-" + scenario)
shutil.rmtree(DATA, ignore_errors=True)
e = None
try:
    extra = {"FAKE_NEVER_READY": "1"} if scenario == "never" else {}
    e = Eng("real-" + scenario, DATA, exe="tengramd_host", extra=extra)
    time.sleep(0.2); login(e)
    for secs in (59, 3601, 0, "60"):
        r, _ = e.req("prefs.set", batchSecs=secs); assert r["error"]["code"] == "bad_request", (secs, r)
    r, _ = e.req("prefs.set", batchSecs=3600); assert r["ok"]
    r, _ = e.req("prefs.set", mode="batched", batchSecs=60); assert r["ok"]
    i = wait_for(e, "mode: offline, next sync in 60 s", 14)  # CHANGED: was 2 s; the network stays on for kBusy (10 s here, 300 ms in tengramd_fast) after a request (mode.cpp busy(), 1f169e9)
    s = wait_for(e, "mode: sync", 70, i)
    d = wait_for(e, "mode: sync done", 70, s)
    L = lines(e)
    print(scenario, "| first sync after", at(L[s]) - at(L[i]), "ms |", L[d])
    assert 59900 <= at(L[s]) - at(L[i]) <= 60700
    if scenario == "never":
        assert 59900 <= at(L[d]) - at(L[s]) <= 60700 and "never ready" in L[d]
    else:
        assert 2300 <= at(L[d]) - at(L[s]) <= 3200 and "never ready" not in L[d]   # ready at 200 ms, last update at 500, quiet 2 s
    wait_for(e, "mode: offline, next sync in 60 s", 2, d)
    e.stop()
    print(scenario, "ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

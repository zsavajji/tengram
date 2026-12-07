"""Idle and slow-reader behaviour of the socket server: an idle engine uses (almost) no CPU; a client that never reads is cut once
1 MiB of its output is unsent (server.cpp kLimit) and the others are served; a client with output pending under the limit costs no CPU
(no POLLOUT spin). CHANGED: the 17 November script printed these; they are asserts now, with bounds a busy Mac can meet."""
from harness import *

DATA = data_dir("data")
e = Eng("1", DATA, hello=False)
try:
    def cpu():  # seconds of CPU the engine has used
        out = subprocess.check_output(["ps", "-o", "time=", "-p", str(e.p.pid)], text=True).split()[0]
        m, s = out.split(":")
        return float(m) * 60 + float(s)
    def conn():
        c = e.conn(hello=False)
        c.s.sendall(json.dumps({"@": "h", "cmd": "hello", "token": e.info["token"], "proto": 1}).encode() + b"\n")  # not in the transcript: raw
        return c
    time.sleep(1.0)
    c0 = cpu(); time.sleep(3); c1 = cpu()
    print("idle cpu over 3 s: %.2f s" % (c1 - c0))
    assert c1 - c0 < 0.3, "the idle engine spins"
    # a client that never reads: its replies pile up in the engine until the limit closes it
    slow = conn()
    ok = conn()
    time.sleep(0.2)
    req = json.dumps({"@": "x", "cmd": "link.code", "code": "1"}).encode() + b"\n"
    slow.s.setblocking(False)
    sent = 0
    t = time.time()
    while time.time() - t < 20:
        try:
            slow.s.send(req * 200); sent += 200
        except BlockingIOError:
            time.sleep(0.01)
        except OSError as x:
            print("slow client send ended:", x); break
        if "too much unsent" in e.logtext(): break
    time.sleep(0.5)
    assert "too much unsent" in e.logtext(), "the slow client was never cut"
    print("the slow client was cut")
    # the other client still works
    ok.s.sendall(json.dumps({"@": "q", "cmd": "nope"}).encode() + b"\n")
    got = None
    while got is None or got.get("@") != "q":
        got = ok.recv(3)
        assert got not in (None, "EOF"), "the other client was not answered"
    assert got["error"]["code"] == "unknown_cmd", got
    print("other client still answered")
    # a client with pending output under the limit: no spin
    slow2 = conn(); time.sleep(0.2)
    slow2.s.setblocking(False)
    for _ in range(300):
        try: slow2.s.send(req * 20)
        except BlockingIOError: break
    c0 = cpu(); time.sleep(3); c1 = cpu()
    print("cpu over 3 s with a non-reading client: %.2f s" % (c1 - c0))
    assert c1 - c0 < 0.5, "a client that does not read makes the engine spin"
    e.section.tail.append("# flood: idle cpu ok, slow client cut, other client answered, no spin")
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

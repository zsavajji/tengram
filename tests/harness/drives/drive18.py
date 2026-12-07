"""Voice notes (engine/voice.cpp, opus_ogg.cpp, docs/protocol.md "voice.*"): voice.start (the recording action, again every 4 s, a new start
cancels the old one), voice.send (the recorder's WAV, with the sizes of an unfinished one, at every rate and channel count; what it refuses),
voice.cancel, voice.play (a note that is here, one to download, ours, theirs, the cached WAV, files that cannot be decoded). The WAVs are made
here; the OGG a note plays is one voice.send made. The engine's file names hold the clock: the transcript masks them."""
from harness import *
import math, struct


def bad(r, code="bad_request", part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r


def wav(path, rate=48000, channels=2, seconds=1.0, bits=16, header=0xFFFFFFFF, chunks=b""):
    """What the recorder writes: a RIFF header whose sizes are 0 or 0xFFFFFFFF, then the samples."""
    n = int(rate * seconds)
    data = b"".join(struct.pack("<" + "h" * channels, *[int(9000 * math.sin(i * 0.05 * (c + 1))) for c in range(channels)]) for i in range(n))
    if bits == 8:
        data = bytes(b >> 8 & 255 for b in data)
    fmt = struct.pack("<HHIIHH", 1, channels, rate, rate * channels * bits // 8, channels * bits // 8, bits)
    with open(path, "wb") as f:
        f.write(b"RIFF" + struct.pack("<I", header) + b"WAVE" + b"fmt " + struct.pack("<I", 16) + fmt + chunks + b"data" + struct.pack("<I", header) + data)


def td_lines(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]


def until(cond, what):
    end = time.time() + 15
    while not cond():
        assert time.time() < end, what
        time.sleep(0.02)


DATA = data_dir("data")

# not logged in
u = Eng("u", data_dir("u"))
try:
    for cmd in ("voice.start", "voice.send", "voice.play"):
        bad(u.req(cmd, chat="2", path=u.data + "/a.wav", id="1")[0], "unlinked")
    bad(u.req("voice.cancel", path="/x")[0], "bad_request", "inside the data folder")
    u.stop()
finally:
    u.stop(check=False)

e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    P = lambda n: DATA + "/" + n
    # the path rules, for the three that take a WAV
    for cmd in ("voice.start", "voice.send", "voice.cancel"):
        for path in ("/tmp/a.wav", DATA + "/a.mp3", DATA + "/../a.wav", DATA + "/.wav", DATA + "x/a.wav", DATA + "/"):
            bad(e.req(cmd, chat="2", path=path)[0], "bad_request", "inside the data folder")
        bad(e.req(cmd, chat="2")[0], "bad_request", "path")
        bad(e.req(cmd, chat="2", path=5)[0], "bad_request", "path")
    bad(e.req("voice.start", path=P("a.wav"))[0], "bad_request")  # no chat
    bad(e.req("voice.start", chat="2", path=P("a.wav"), topic=2, thread="5")[0], "bad_request")
    bad(e.req("voice.send", chat="2", path=P("a.wav"), quote="x")[0], "bad_request")

    # start: the recording action, repeated every 4 s until the note goes
    wav(P("a.wav"))
    r, _ = e.req("voice.start", chat="2", path=P("a.wav"))
    assert r["ok"], r
    until(lambda: len(td_lines(e, "chatActionRecordingVoiceNote")) >= 2, "the second recording action")
    # a new start cancels the old one: its WAV goes, its chat is told we stopped
    wav(P("b.wav"))
    r, _ = e.req("voice.start", chat="4", path=P("b.wav"), topic=7)
    assert r["ok"] and not os.path.exists(P("a.wav")), r
    # cancel of a WAV that is not the recording: only the file goes; of the recording: the chat is told too
    wav(P("c.wav"))
    r, _ = e.req("voice.cancel", path=P("c.wav"))
    assert r["ok"] and not os.path.exists(P("c.wav")), r
    assert e.req("voice.cancel", path=P("nothing.wav"))[0]["ok"]
    assert os.path.exists(P("b.wav"))
    r, _ = e.req("voice.cancel", path=P("b.wav"))
    assert r["ok"] and not os.path.exists(P("b.wav")), r
    wav(P("t.wav"))
    assert e.req("voice.start", chat="2", path=P("t.wav"), thread="10")[0]["ok"]

    # send: every rate, mono and stereo, the recorder's sizes; the recording's chat is told we stopped
    r, _ = e.req("voice.send", chat="2", path=P("t.wav"), quote="10")
    assert r["ok"] and r["result"]["id"] and not os.path.exists(P("t.wav")), r
    sent = [r["result"]["id"]]
    for rate, ch, header in ((48000, 1, 0), (24000, 2, 0xFFFFFFFF), (16000, 1, 0), (12000, 2, 0), (8000, 1, 0xFFFFFFFF)):
        wav(P("s.wav"), rate=rate, channels=ch, seconds=0.5, header=header)
        r, _ = e.req("voice.send", chat="2", path=P("s.wav"))
        assert r["ok"] and not os.path.exists(P("s.wav")), (rate, r)
        sent.append(r["result"]["id"])
    wav(P("s.wav"), seconds=0.5)
    r, _ = e.req("voice.send", chat="2", path=P("s.wav"), topic=3)
    assert r["ok"], r
    # a chunk before the data (LIST), padded to an even size
    wav(P("s.wav"), seconds=0.3, chunks=b"LIST" + struct.pack("<I", 3) + b"abc\0")
    r, _ = e.req("voice.send", chat="2", path=P("s.wav"))
    assert r["ok"], r
    e.events(0.6)
    assert len(td_lines(e, "inputMessageVoiceNote")) == 8, td_lines(e, "inputMessageVoiceNote")

    # what it refuses
    wav(P("s.wav"), seconds=0.1)
    bad(e.req("voice.send", chat="2", path=P("s.wav"))[0], "bad_request", "shorter than 0.2 s")
    assert not os.path.exists(P("s.wav"))
    wav(P("s.wav"), rate=44100)
    bad(e.req("voice.send", chat="2", path=P("s.wav"))[0], "bad_request", "44100 Hz")
    assert not os.path.exists(P("s.wav"))
    wav(P("s.wav"), bits=8)
    bad(e.req("voice.send", chat="2", path=P("s.wav"))[0], "bad_request", "unsupported format")
    open(P("s.wav"), "wb").write(b"not a wav at all")
    bad(e.req("voice.send", chat="2", path=P("s.wav"))[0], "bad_request", "not RIFF/WAVE")
    open(P("s.wav"), "wb").write(b"RIFF\0\0\0\0WAVE" + b"fmt " + struct.pack("<I", 8) + b"\0" * 8)
    bad(e.req("voice.send", chat="2", path=P("s.wav"))[0], "bad_request", "short fmt chunk")
    open(P("s.wav"), "wb").write(b"RIFF\0\0\0\0WAVE" + b"fmt " + struct.pack("<I", 16) + struct.pack("<HHIIHH", 1, 1, 48000, 96000, 2, 16))
    bad(e.req("voice.send", chat="2", path=P("s.wav"))[0], "bad_request", "no data chunk")
    bad(e.req("voice.send", chat="2", path=P("missing.wav"))[0], "bad_request", "cannot open")
    # a WAV in the data folder that is a directory is not a file
    os.makedirs(P("dir.wav"), exist_ok=True)
    bad(e.req("voice.send", chat="2", path=P("dir.wav"))[0], "bad_request")

    # play
    oggs = sorted(os.listdir(P("voice")))
    assert len(oggs) == 8, oggs
    good = P("voice/" + oggs[0])
    fix = P("fixtures")
    os.makedirs(fix)
    body = open(good, "rb").read()
    open(fix + "/garbage.ogg", "wb").write(b"this is not an ogg file at all, it is longer than a page header")
    open(fix + "/empty.ogg", "wb").write(b"")
    open(fix + "/short.ogg", "wb").write(body[:40])
    open(fix + "/nohead.ogg", "wb").write(body.replace(b"OpusHead", b"OpusHeaX", 1))
    open(fix + "/chopped.ogg", "wb").write(body[:len(body) // 2])
    for i, (who, kind, arg) in enumerate((("12", "voicefile", good), ("99", "voicefile", good), ("12", "voicedl", P("voice/" + oggs[1]))), 8001):
        e.cmd("newmsg 2 %d %s %d 0 %s %s" % (i, who, 0 if who == "12" else 1, kind, arg))
    for i, name in enumerate(("garbage", "empty", "short", "nohead", "chopped"), 8010):
        e.cmd("newmsg 2 %d 12 0 0 voicefile %s/%s.ogg" % (i, fix, name))
    e.cmd("newmsg 2 8020 12 0 0 voice")
    e.cmd("newmsg 2 8021 12 0 0 text hello")
    e.events(0.6)
    r, _ = e.req("voice.play", chat="2", id="8001")
    wavp = r["result"]["path"]
    assert wavp == P("cache/voice/" + oggs[0] + ".wav") and os.path.getsize(wavp) > 44, r
    assert len(td_lines(e, "openMessageContent")) == 1
    t = os.path.getmtime(wavp)
    r, _ = e.req("voice.play", chat="2", id="8001")   # the cached WAV is reused
    assert r["result"]["path"] == wavp and os.path.getmtime(wavp) == t and len(td_lines(e, "openMessageContent")) == 2
    r, _ = e.req("voice.play", chat="2", id="8002")   # ours: not marked
    assert r["ok"] and len(td_lines(e, "openMessageContent")) == 2
    r, _ = e.req("voice.play", chat="2", id="8003")   # to download first
    assert r["ok"] and r["result"]["path"].startswith(P("cache/voice/")) and len(td_lines(e, "openMessageContent")) == 3, r
    for i, why in ((8010, "ogg: bad page"), (8011, "ogg: no pages"), (8012, "ogg: short page"), (8013, "opus: no OpusHead"), (8014, "")):
        r, _ = e.req("voice.play", chat="2", id=str(i))
        bad(r, "not_found", why)
    bad(e.req("voice.play", chat="2", id="8020")[0], "download_failed", "did not download")
    bad(e.req("voice.play", chat="2", id="8021")[0], "not_found", "no such voice note")
    bad(e.req("voice.play", chat="2", id="424242")[0], "not_found", "no such voice note")
    bad(e.req("voice.play", chat="2", id="x")[0], "bad_request")
    bad(e.req("voice.play", chat="2")[0], "bad_request")
    e.events(0.5)
    e.stop()
finally:
    e.stop(check=False)
print("ALL OK")

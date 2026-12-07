from harness import *

def msgs(evs):
    return [(e["chat"], e["ids"]) for e in evs if e.get("ev") == "msgs"]

def ids_of(evs, chat):
    return sorted(sum([i for c, i in msgs(evs) if c == chat], []), key=int)

def login(e):
    assert e.req("link.phone", phone="+39 1")[0]["ok"]
    assert e.req("link.code", code="12345")[0]["ok"]
    e.events(0.6)

def wave_expected(inp):
    n = len(inp) * 8 // 5
    bit = lambda k: (inp[k // 8] >> (k % 8)) & 1
    out = bytearray()
    for i in range(64):
        idx = i * n // 64
        v = sum(bit(idx * 5 + j) << j for j in range(5))
        out.append(v * 100 // 31)
    return out.hex().upper()


DATA = data_dir("data")
shutil.rmtree(DATA, ignore_errors=True)
e = None
def extra(mid, chat="1"):
    r = e.q("select ifnull(extra,'NULL'), ifnull(text,'NULL') from messages where chat='%s' and id='%d'" % (chat, mid))
    assert len(r) == 1, r
    return (None if r[0][0] == "NULL" else json.loads(r[0][0])), r[0][1]
try:
    e = Eng("30", DATA); time.sleep(0.2); login(e)
    cases = [
        ("textent", {"ent": [[0, 4, "b"], [5, 4, "a", "http://x.org/"], [10, 4, "m", "11"]]}, "bold link @ann"),
        ("textentlink", {"title": "Site title", "ent": [[0, 3, "b"]]}, "see this"),
        ("text plain words", None, "plain words"),
        ("textonlyskipped", None, "only skipped"),
        ("textall", {"ent": [[0, 1, "i"], [1, 1, "u"], [2, 1, "s"], [3, 1, "sp"], [4, 1, "c"], [5, 1, "p"], [6, 1, "p", "cpp"], [7, 1, "p"],
                             [8, 1, "q"], [9, 1, "q"], [10, 1, "a"], [11, 1, "m"], [12, 1, "h"], [13, 1, "cmd"], [14, 1, "e"], [15, 1, "t"]]}, "abcdefghijklmnopq"),
        ("photoent", {"ent": [[0, 7, "i"], [8, 4, "p", "cpp"]]}, "caption here"),
        ("docent", {"caption": "doc caption", "ent": [[0, 3, "u"]]}, "d.pdf"),
        ("voiceent", {"ent": [[0, 5, "b"]]}, "voice cap"),
        ("videoent", {"ent": [[6, 3, "b"]]}, "video cap"),
        ("animent", {"gif": True, "ent": [[0, 3, "sp"]]}, "gif cap"),
        ("audioent", {"title": "Song", "ent": [[0, 5, "b"]]}, "audio cap"),
        ("photo cap", None, "cap"),                       # a caption with no entities: extra stays NULL
        ("docfull", {"caption": "doc cap"}, "report.pdf"),
    ]
    for i, (kind, want, text) in enumerate(cases):
        mid = 9000 + i
        e.cmd("newmsg 1 %d 11 0 0 %s" % (mid, kind)); e.events(0.15)
        got, t = extra(mid)
        assert got == want and t == text, (kind, got, want, t)
        print("%-16s %s" % (kind, json.dumps(got)))
    # the same message again: nothing is written
    wal = e.data + "/chats.db-wal"; size = os.path.getsize(wal)
    e.cmd("newmsg 1 9000 11 0 0 textent"); evs = e.events(0.3)
    assert [x for x in evs if x.get("ev") == "msgs"] == [] and os.path.getsize(wal) == size
    log = e.stop()
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    print("\n".join(open(os.path.join(HERE, "eng-30.log")).read().splitlines()[-20:]))
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

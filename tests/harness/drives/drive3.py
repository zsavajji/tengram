from harness import *

DATA = data_dir("data")
def q(sql): return query(DATA, sql)

def jids(evs):
    return [e["jids"] for e in evs if e.get("ev") == "chats"]

try:
    e = Eng("3", DATA, ready=False)
    time.sleep(0.2)
    assert e.req1("1", "link.phone", phone="+39 1")["ok"]
    assert e.req1("2", "link.code", code="12345")["ok"]
    e.events(0.5)
    assert q("select count(*) from chats") == [["4"]]
    r = e.req1("3", "link.logout"); assert r["ok"], r
    evs = e.events(0.8)
    print([x for x in evs if x.get("ev") == "chats"])
    assert any(x.get("ev") == "chats" and sorted(x["jids"]) == ["1", "2", "3", "4"] for x in evs), evs
    assert [x["state"] for x in evs if x.get("ev") == "link"][-1] == "unlinked"
    assert q("select count(*) from chats") == [["0"]]
    assert q("select count(*) from engine_state") == [["0"]]
    # a new login loads everything again
    assert e.req1("4", "link.phone", phone="+39 2")["ok"]
    assert e.req1("5", "link.code", code="12345")["ok"]
    evs = e.events(0.6)
    assert any(x.get("ev") == "chats" for x in evs), evs
    assert q("select count(*) from chats") == [["4"]]
    assert q("select value from engine_state where key='chatlist_complete'") == [["1"]]
    log = e.stop()
    assert log.count("FAKE loadChats main 100") == 4 and "chat list loaded: 4 chats" in log, log
    print("ALL OK")
except BaseException:
    import traceback; traceback.print_exc()
    print(open(os.path.join(HERE, "eng-3.log")).read()[-2000:])
    sys.exit(1)
finally:
    try: e.p.kill()
    except Exception: pass

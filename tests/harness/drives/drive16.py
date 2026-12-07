"""Translation (engine/translate.cpp, docs/protocol.md "Translation"): msg.translate through Telegram (translateMessageText: four at
once, the cache in messages.tr, texts that are not sent, a secret chat, every refusal and the pause that follows one) and through Google's
v2 API (the key from prefs.set googleKey; the fake HTTPS answers: batches by count and by bytes, the source language, every error code
and the Retry-After pause), and chat.set's translate. The fake's translation of a message is "<to>:<chat>/<id>" (fake_translate.cpp)."""
from harness import *


def bad(r, code="bad_request", part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r


def fc(e, who, line):
    """A command to the fake's group `who`; returns once it has run (its ack is in the engine's log)."""
    n = e.logtext().count("FAKE %s ack" % who)
    e.cmd(line)
    end = time.time() + 10
    while e.logtext().count("FAKE %s ack" % who) <= n:
        assert time.time() < end, line
        time.sleep(0.01)


def td_count(e, text):
    return sum(1 for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)) if text in l)


def tr_rows(e, ids):
    return {r[0]: (r[1], r[2]) for r in e.q("select id, tr, tr_lang from messages where chat = '2' and id in (%s) order by id" % ",".join("'%s'" % i for i in ids))}


def texts(r):
    return [(i["id"], i["text"]) for i in r["result"]["items"]]


def start(tag, extra=None, key=None):
    e = Eng(tag, data_dir("d" + tag), ready=True, extra=extra)
    e.events(0.8)
    if key:
        r, _ = e.req("prefs.set", googleKey=key)
        assert r["ok"], r
    for i, t in ((7001, "hello world"), (7002, "12345 ... 678"), (7003, "ciao mondo"), (7004, "SAME text")):
        e.cmd("newmsg 2 %d 12 0 0 text %s" % (i, t))
    e.cmd("newmsg 2 7005 12 0 0 photocap")
    e.events(0.6)
    return e


# ------------------------------------------------------------------ Telegram
e = start("tg")
try:
    # the request's own errors
    bad(e.req("msg.translate", ids=["7001"], to="it")[0])                       # no chat
    bad(e.req("msg.translate", chat="x", ids=["7001"], to="it")[0])
    for f in ({}, {"ids": []}, {"ids": "7001"}, {"ids": [7001]}, {"ids": ["x"]}, {"ids": ["7001"], "to": "x"}, {"ids": ["7001"], "to": "it_IT"},
              {"ids": ["7001"], "to": 5}, {"ids": ["7001"], "to": "a" * 17}, {"ids": [str(i) for i in range(1, 202)], "to": "it"}):
        bad(e.req("msg.translate", chat="2", **f)[0], "bad_request", "msg.translate needs chat")
    assert td_count(e, "translateMessageText") == 0

    # one text: asked, kept in the row, a msgs event
    r, evs = e.req("msg.translate", chat="2", ids=["7001"], to="it")
    evs += e.events(0.4)
    assert r["ok"] and texts(r) == [("7001", "it:2/7001")], r
    assert tr_rows(e, ["7001"]) == {"7001": ("it:2/7001", "it")}
    assert any(x.get("ev") == "msgs" for x in evs), evs
    # the same again: from the table, no request
    r, _ = e.req("msg.translate", chat="2", ids=["7001"], to="it")
    assert texts(r) == [("7001", "it:2/7001")] and td_count(e, "translateMessageText") == 1
    # another language is asked again
    r, _ = e.req("msg.translate", chat="2", ids=["7001"], to="de")
    assert texts(r) == [("7001", "de:2/7001")] and td_count(e, "translateMessageText") == 2
    # a text with no letters is not sent; a caption is; the unknown and the non-text are left out; the order is the ids'
    fc(e, "translate", "trset 7004 SAME text")
    r, _ = e.req("msg.translate", chat="2", ids=["7005", "7002", "999999", "7004", "7003", "7001"], to="it")
    assert texts(r) == [("7005", "it:2/7005"), ("7002", ""), ("7004", ""), ("7003", "it:2/7003"), ("7001", "it:2/7001")], r
    assert tr_rows(e, ["7002", "7004"]) == {"7002": ("", "it"), "7004": ("", "it")}
    bad(e.req("msg.translate", chat="2", ids=["999999"], to="it")[0], "not_found", "no such text")
    # six ids: four at once
    for i in range(7010, 7016):
        e.cmd("newmsg 2 %d 12 0 0 text word %d" % (i, i))
    e.events(0.5)
    before = td_count(e, "translateMessageText")
    r, _ = e.req("msg.translate", chat="2", ids=[str(i) for i in range(7010, 7016)], to="fr")
    assert [t for _, t in texts(r)] == ["fr:2/%d" % i for i in range(7010, 7016)], r
    assert td_count(e, "translateMessageText") == before + 6
    # no `to`: "en", then the base of the language preference
    r, _ = e.req("msg.translate", chat="2", ids=["7003"])
    assert texts(r) == [("7003", "en:2/7003")], r
    assert e.req("prefs.set", language="pt-BR")[0]["ok"]
    r, _ = e.req("msg.translate", chat="2", ids=["7003"])
    assert texts(r) == [("7003", "pt:2/7003")], r
    # an edit clears the translation
    e.cmd("edit 2 7003 ciao di nuovo")
    e.events(0.5)
    assert tr_rows(e, ["7003"])["7003"][0] in (None, "", "NULL"), tr_rows(e, ["7003"])
    # a secret chat is refused before anything is asked
    fc(e, "people", "pboot")
    e.events(0.6)
    sec = [r[0] for r in e.q("select jid from chats where secret > 0")][0]
    bad(e.req("msg.translate", chat=sec, ids=["1"], to="it")[0], "translate_failed", "not in a secret chat")
    # chat.set translate: stored with no TDLib call
    n = td_count(e, "")
    for lang in ("it", "pt-BR", ""):
        r, _ = e.req("chat.set", chat="2", translate=lang)
        assert r["ok"], r
        e.events(0.4)
        assert e.q("select translate from chats where jid = '2'") == [[lang]], lang
    for lang in ("x", "it_IT", 5):
        assert e.req("chat.set", chat="2", translate=lang)[0]["error"]["code"] == "bad_request"
    # a chat with its own language keeps its rows in that language: the reply for another one is not written
    e.cmd("newmsg 2 7006 12 0 0 text another one")
    assert e.req("chat.set", chat="2", translate="de")[0]["ok"]
    e.events(0.5)
    r, _ = e.req("msg.translate", chat="2", ids=["7006"], to="it")
    assert texts(r) == [("7006", "it:2/7006")]
    assert tr_rows(e, ["7006"])["7006"] == (None, None) or tr_rows(e, ["7006"])["7006"][0] in ("", "NULL"), tr_rows(e, ["7006"])
    r, _ = e.req("msg.translate", chat="2", ids=["7006"], to="de")
    assert tr_rows(e, ["7006"])["7006"] == ("de:2/7006", "de"), tr_rows(e, ["7006"])
    assert e.req("chat.set", chat="2", translate="")[0]["ok"]
    e.events(0.4)

    # every refusal: the first failure is the answer, the pause after the rate limit
    e.cmd("newmsg 2 7020 12 0 0 text refused one")
    e.cmd("newmsg 2 7021 12 0 0 text refused two")
    e.events(0.5)
    fc(e, "translate", "trfail 7020 400 LANGUAGE_NOT_SUPPORTED")
    bad(e.req("msg.translate", chat="2", ids=["7020"], to="it")[0], "unsupported", "LANGUAGE_NOT_SUPPORTED")
    fc(e, "translate", "trfail 7020 500 INTERNAL boom")
    bad(e.req("msg.translate", chat="2", ids=["7020"], to="it")[0], "translate_failed", "boom")
    fc(e, "translate", "trfail 7020 420 FLOOD_WAIT_9")
    fc(e, "translate", "trfail 7021 420 FLOOD_WAIT_9")
    bad(e.req("msg.translate", chat="2", ids=["7020", "7021"], to="it")[0], "rate_limited", "FLOOD")
    # paused now: answered at once, nothing sent
    n = td_count(e, "translateMessageText")
    bad(e.req("msg.translate", chat="2", ids=["7021"], to="it")[0], "rate_limited", "paused")
    assert td_count(e, "translateMessageText") == n
    e.stop()
finally:
    e.stop(check=False)

# a 429 that says how long (the pause is that long), four requests in flight that all fail
e = start("tg2")
try:
    for i in range(7030, 7034):
        e.cmd("newmsg 2 %d 12 0 0 text limited %d" % (i, i))
        fc(e, "translate", "trfail %d 429 Too Many Requests: retry after 600" % i)
    e.events(0.5)
    bad(e.req("msg.translate", chat="2", ids=[str(i) for i in range(7030, 7034)], to="it")[0], "rate_limited", "retry after 600")
    assert "paused for 600 s" in e.logtext()
    bad(e.req("msg.translate", chat="2", ids=["7001"], to="it")[0], "rate_limited", "paused")
    # QUOTA too, with no number: the next pause is 60 s (a fresh engine below)
    e.stop()
finally:
    e.stop(check=False)
e = start("tg3")
try:
    fc(e, "translate", "trfail 7001 403 QUOTA_EXCEEDED")
    bad(e.req("msg.translate", chat="2", ids=["7001"], to="it")[0], "rate_limited", "QUOTA")
    assert "paused for 60 s" in e.logtext()
    e.stop()
finally:
    e.stop(check=False)

# ------------------------------------------------------------------ Google
KEY = "k-test-123"
e = start("g", key=KEY)
try:
    r, _ = e.req("msg.translate", chat="2", ids=["7001", "7002", "7003", "7004"], to="en")
    # 7001 is English already, 7002 has no letters (not sent), 7003 is Italian, 7004 comes back as it was
    assert texts(r) == [("7001", ""), ("7002", ""), ("7003", "en: ciao mondo"), ("7004", "")], r
    assert tr_rows(e, ["7001", "7003"]) == {"7001": ("", "en"), "7003": ("en: ciao mondo", "en")}
    # the source language is the target: nothing to show
    r, _ = e.req("msg.translate", chat="2", ids=["7003"], to="it")
    assert texts(r) == [("7003", "")], r
    # fifty texts a request, ten of them in the second; the key never reaches the log
    e.cmd("burstmsgs 2 60")
    e.events(1.0)
    r, _ = e.req("msg.translate", chat="2", ids=[str(10000 + i) for i in range(60)], to="de")
    assert [t for _, t in texts(r)] == ["de: b%d" % i for i in range(60)], r
    # a text of 6000 bytes: two of them are two requests, as the 10000 bytes of one request hold one
    big = "x" * 6000
    e.cmd("newmsg 2 7101 12 0 0 text %s" % big)
    e.cmd("newmsg 2 7102 12 0 0 text %s" % big.replace("x", "y"))
    e.events(0.6)
    r, _ = e.req("msg.translate", chat="2", ids=["7101", "7102"], to="de")
    assert [t[:6] for _, t in texts(r)] == ["de: xx", "de: yy"], r
    # the preference back to "" (no key): Telegram again
    assert e.req("prefs.set", googleKey="")[0]["ok"]
    r, _ = e.req("msg.translate", chat="2", ids=["7001"], to="fr")
    assert texts(r) == [("7001", "fr:2/7001")], r
    assert KEY not in e.logtext() and KEY not in "".join(open(os.path.join(HERE, "td-g.txt")).read().replace("***", ""))
    e.stop()
finally:
    e.stop(check=False)

ERRORS = [  # tag, the fake HTTPS's answer, the code, what the message holds
    ("g429", {"FAKE_HTTPS_STATUS": "429", "FAKE_HTTPS_RETRY_AFTER": "300", "FAKE_HTTPS_BODY": "{}"}, "rate_limited", "HTTP 429"),
    ("g403r", {"FAKE_HTTPS_STATUS": "403", "FAKE_HTTPS_BODY": '{"error":{"errors":[{"reason":"dailyLimitExceeded"}]}}'}, "rate_limited", "HTTP 403"),
    ("g403s", {"FAKE_HTTPS_STATUS": "400", "FAKE_HTTPS_BODY": '{"error":{"status":"RESOURCE_EXHAUSTED"}}'}, "rate_limited", "HTTP 400"),
    ("g403k", {"FAKE_HTTPS_STATUS": "403", "FAKE_HTTPS_BODY": '{"error":{}}'}, "no_key", "HTTP 403"),
    ("g400k", {"FAKE_HTTPS_STATUS": "400", "FAKE_HTTPS_BODY": '{"error":{"details":[{"reason":"API_KEY_INVALID"}]}}'}, "no_key", "HTTP 400"),
    ("g400", {"FAKE_HTTPS_STATUS": "400", "FAKE_HTTPS_BODY": "not json"}, "unsupported", "HTTP 400"),
    ("g500", {"FAKE_HTTPS_STATUS": "500"}, "translate_failed", "HTTP 500"),
    ("g0", {"FAKE_HTTPS_STATUS": "0"}, "offline", "no answer from Google"),
    ("g200", {"FAKE_HTTPS_STATUS": "200", "FAKE_HTTPS_BODY": '{"data":{"translations":[{"x":1}]}}'}, "translate_failed", "not what Google sends"),
    ("g200b", {"FAKE_HTTPS_STATUS": "200", "FAKE_HTTPS_BODY": '{"data":{"translations":[]}}'}, "translate_failed", "not what Google sends"),
    ("g200c", {"FAKE_HTTPS_STATUS": "200", "FAKE_HTTPS_BODY": '{"translations":[{"translatedText":"top level"}]}'}, None, None),
]
for tag, env, code, part in ERRORS:
    e = start(tag, extra=env, key=KEY)
    try:
        r, _ = e.req("msg.translate", chat="2", ids=["7001"], to="it")
        if code:
            bad(r, code, part)
            if code == "rate_limited":
                bad(e.req("msg.translate", chat="2", ids=["7001"], to="it")[0], "rate_limited", "paused")
        else:  # the list at the top of the answer is taken as well
            assert texts(r) == [("7001", "top level")], r
        e.stop()
    finally:
        e.stop(check=False)
print("ALL OK")

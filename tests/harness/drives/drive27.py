"""Forum topics' icons: a topic whose icon is a custom emoji gets topics.icon_id at once, then topics.icon (and icon_paint) and a
`topics` event when the emoji's picture is downloaded; one getCustomEmojiStickers for the ids of a list, each id once a run; a
list read again keeps the icon with no NULL in between, also after a restart while the answer is slow; a topic without an emoji has
NULLs; an emoji with no picture, and one Telegram does not know. The emoji are the fake's (fake_topics.cpp: 7770001 a WebP with a
thumbnail, 7770002 a TGS to paint, 7770003 a WebM with no still picture; `ticon` sets a topic's emoji, `edelay` slows the answer)."""
from harness import *

OK = lambda r: r["ok"] is True
Q = "select topic, ifnull(icon_id, '-'), ifnull(icon, '-'), icon_paint from topics where chat='5000' order by topic"

def td_lines(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]

def tc(e, line):
    """A command to the fake's topics group; returns once it has run."""
    n = e.logtext().count("FAKE topics ack")
    e.cmd(line)
    end = time.time() + 10
    while e.logtext().count("FAKE topics ack") <= n:
        assert time.time() < end, line
        time.sleep(0.01)

def topics_events(evs):
    return [x for x in evs if x.get("ev") == "topics"]

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    e.cmd("forum 5000"); e.cmd("chatnew 5000 2 Forum5000")
    e.events(0.5)
    # topic 2 has the WebP emoji, 4 the one to paint, 5 the WebM one with no picture, 6 an emoji Telegram does not know; 1, 3 none
    tc(e, "ticon 5000 2 7770001"); tc(e, "ticon 5000 4 7770002"); tc(e, "ticon 5000 5 7770003"); tc(e, "ticon 5000 6 7770099")
    tc(e, "edelay 400")
    r, evs = e.req("topics.list", chat="5000"); assert OK(r) and r["result"] == {"count": 6}, r
    # the rows are written with the ids, before the pictures come
    got = e.q(Q)
    assert got == [["1", "-", "-", "0"], ["2", "7770001", "-", "0"], ["3", "-", "-", "0"], ["4", "7770002", "-", "0"],
                   ["5", "7770003", "-", "0"], ["6", "7770099", "-", "0"]], got
    # one call for each page of the list (the fake gives three topics a page)
    assert [l.split("{")[2].strip(" }") for l in td_lines(e, "getCustomEmojiStickers")] == ["7770001", "7770002 7770003 7770099"], td_lines(e, "getCustomEmojiStickers")
    evs = e.events(1.2)
    assert any(x["chat"] == "5000" for x in topics_events(evs)), evs
    got = e.q(Q)
    # the picture of 7770001 is its thumbnail (9201), of 7770002 its own TGS (9202); the WebM has none; the unknown id is never answered
    assert got == [["1", "-", "-", "0"], ["2", "7770001", "/files/emoji9201", "0"], ["3", "-", "-", "0"],
                   ["4", "7770002", "/files/emoji9202", "1"], ["5", "7770003", "-", "0"], ["6", "7770099", "-", "0"]], got
    assert sorted(sum([x["topics"] for x in topics_events(evs)], [])) == [2, 4], evs  # only the rows that got a picture

    # a list read again: every id is known or was asked for already, so nothing is asked; the icons are never NULL
    tc(e, "edelay 0")
    r, evs = e.req("topics.list", chat="5000"); assert OK(r), r
    evs += e.events(0.6)
    assert e.q(Q) == got
    assert len(td_lines(e, "getCustomEmojiStickers")) == 2, td_lines(e, "getCustomEmojiStickers")
    assert not topics_events(evs), evs  # no row changed

    # an emoji already known on other topics: no new ask
    tc(e, "ticon 5000 3 7770001"); tc(e, "ticon 5000 1 7770002")
    r, evs = e.req("topics.list", chat="5000"); assert OK(r), r
    e.events(0.6)
    got2 = e.q(Q)
    assert got2[0] == ["1", "7770002", "/files/emoji9202", "1"] and got2[2] == ["3", "7770001", "/files/emoji9201", "0"], got2
    assert len(td_lines(e, "getCustomEmojiStickers")) == 2
    e.stop()

    # a restart: the table has the icons; the list read again while the answer is slow keeps them (no NULL in between)
    e = Eng("2", DATA, ready=True)
    e.events(0.8)
    # Telegram's icons are there before the chat: the engine lists a mirrored forum's topics again once a run (its unread count)
    e.cmd("forum 5000")
    tc(e, "ticon 5000 2 7770001"); tc(e, "ticon 5000 4 7770002"); tc(e, "ticon 5000 5 7770003"); tc(e, "ticon 5000 6 7770099")
    tc(e, "ticon 5000 3 7770001"); tc(e, "ticon 5000 1 7770002")
    e.cmd("chatnew 5000 2 Forum5000")
    e.events(0.4)
    assert e.q(Q) == got2, e.q(Q)  # the refresh's rows keep the pictures
    tc(e, "edelay 1500")
    r, evs = e.req("topics.list", chat="5000"); assert OK(r), r
    time.sleep(0.4)
    now = e.q(Q)
    assert now == got2, now  # the rows were written again by the list, the pictures are still there
    evs = e.events(2.0)
    assert e.q(Q) == got2

    # a topic taken off its emoji: NULLs again
    tc(e, "edelay 0")
    for topic in (1, 2, 3, 4, 5, 6):
        tc(e, "ticon 5000 %d 0" % topic)
    r, evs = e.req("topics.list", chat="5000"); assert OK(r), r
    e.events(0.5)
    assert e.q(Q) == [[str(t), "-", "-", "0"] for t in range(1, 7)], e.q(Q)
    e.stop()
finally:
    e.stop(check=False)

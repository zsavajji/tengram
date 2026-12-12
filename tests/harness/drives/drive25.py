"""Bots, part three: bot.share.options (which chats and people a reply keyboard's pick button accepts, as TDLib's only_check
answers them), bot.recent, `bot` for a bot's chat after Clear chat (Start comes back), the service messages a bot's buttons
make (users and chat shared, write access), and group.info's participants' usernames and contact.info's `bot`. The bots are the
fake's (fake_bots.cpp, ids 7700 to 7799; `bboot`, `bextra`, `bclear` and `bsvc` are its commands)."""
from harness import *

OK = lambda r: r["ok"] is True
def bad(r, code, part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r

def bc(e, line):
    """A command to the fake's bots group; returns once it has run (its ack is in the engine's log)."""
    n = e.logtext().count("FAKE bots ack")
    e.cmd(line)
    end = time.time() + 10
    while e.logtext().count("FAKE bots ack") <= n:
        assert time.time() < end, line
        time.sleep(0.01)

def only(evs, ev):
    return [x for x in evs if x.get("ev") == ev]

def td_lines(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]

# not logged in: bot.recent is `unlinked`, as contacts.list
U = Eng("u", data_dir("unlinked"))
try:
    bad(U.req("bot.recent")[0], "unlinked", "not logged in")
    U.stop()
finally:
    U.stop(check=False)

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    for line in ("bboot", "bextra", "bmsg 7701 12 7701 rk 0 Use the keyboard", "bkb 7701 12", "bmsg 7701 13 7701 - 0 Hello"):
        bc(e, line)
        e.events(0.3)

    # bot.recent: TDLib's recent ones in its order, then the top inline bots not listed yet; a bot with no username left out
    r, _ = e.req("bot.recent"); assert OK(r), r
    assert r["result"] == [{"name": "gif", "title": "Gif"}, {"name": "kb_bot", "title": "Kbot"}, {"name": "near_bot", "title": "Near"}], r
    assert len(td_lines(e, "getTopChats")) == 1 and "topChatCategoryInlineBots" in td_lines(e, "getTopChats")[0], td_lines(e, "getTopChats")
    # getTopChats refused (top chats turned off): the recent ones alone
    e.cmd("pfail getTopChats 1 400 Top chat computation is disabled"); e.events(0.3)
    r, _ = e.req("bot.recent"); assert OK(r), r
    assert r["result"] == [{"name": "gif", "title": "Gif"}, {"name": "kb_bot", "title": "Kbot"}], r

    # contact.info of a bot: its username, and as `about` the short description, else the description (a bot has no bio)
    r, _ = e.req("contact.info", chat="7702"); assert OK(r), r
    assert (r["result"]["username"], r["result"]["about"], r["result"]["bot"]) == ("gif", "Short gif text", True), r
    r, _ = e.req("contact.info", chat="7701"); assert OK(r), r
    assert (r["result"]["username"], r["result"]["about"], r["result"]["bot"]) == ("kb_bot", "I press buttons", True), r

    # bot.share.options: only_check on every candidate; the fake accepts an odd user id, any chat but the supergroup
    def options(row_, col, text, chat="7701", id="12"):
        return e.req("bot.share.options", chat=chat, id=id, row=row_, col=col, text=text)[0]
    r = options(2, 1, "A group"); assert OK(r), r
    assert r["result"] == {"chats": ["-1000000007730", "-7710", "2", "3"]}, r  # the supergroup refused; the chat list's own 2 and 3
    # sorted as contacts.list: by name, the same by id; only an odd user id accepted (the contacts and 7701's chat, no duplicate)
    r = options(2, 0, "Friends"); assert OK(r), r
    assert r["result"] == {"people": [{"jid": j, "name": ""} for j in ("1", "6001", "6003", "6005", "6007")] + [{"jid": "7701", "name": "Kbot"}]}, r
    # every candidate refused: an empty list, still one reply
    assert e.req("bot.share.options", chat="7701", id="12", row=2, col=2, text="A channel")[0]["result"] == {"chats": []}
    assert e.req("bot.share.options", chat="7701", id="12", row=2, col=3, text="Anyone")[0]["result"] == {"people": []}
    assert len(td_lines(e, "shareChatWithBot")) == 10 and all("only_check = true" in l for l in td_lines(e, "shareChatWithBot"))
    assert all("only_check = true" in l for l in td_lines(e, "shareUsersWithBot")) and len(td_lines(e, "shareUsersWithBot")) == 20
    assert td_lines(e, "getRecentInlineBots") != []
    bad(options(0, 0, "Hello"), "bad_request", "not a share button")
    bad(options(0, 1, "Send phone"), "bad_request", "not a share button")
    bad(options(2, 0, "Friend"), "changed")
    bad(options(2, 0, "Friends", id="13"), "changed")  # no keyboard on that message
    bad(e.req("bot.share.options", chat="7701", id="12", row=2, col=0)[0], "bad_request", "text")
    bad(e.req("bot.share.options", chat="7701", row=2, col=0, text="Friends")[0], "bad_request", "id")

    # the service messages: who + what, the names the engine knows; a shared chat by its title in the mirror, else its own
    for i, kind in enumerate(("users1", "users3", "chat", "chat2", "chat3", "write"), 30):
        bc(e, "bsvc 7701 %d 7701 %s" % (i, kind))
        e.events(0.3)
    got = e.q("select id, kind, text from messages where chat='7701' and id >= '30' order by cast(id as integer)")
    assert got == [["30", "6", "Kbot shared Gif with the bot"], ["31", "6", "Kbot shared 3 people with the bot"],
                   ["32", "6", "Kbot shared Bot club with the bot"], ["33", "6", "Kbot shared Elsewhere with the bot"],
                   ["34", "6", "Kbot shared a chat with the bot"], ["35", "6", "You allowed this bot to message you"]], got

    # Clear chat on a bot's open chat: the bot event says empty again, so the UI offers Start; not for a closed chat
    r, evs = e.req("chat.open", chat="7701"); assert OK(r), r
    evs = only(evs + e.events(0.3), "bot")
    assert len(evs) == 1 and evs[0]["empty"] is False, evs
    bc(e, "bclear 7701")
    evs = only(e.events(0.4), "bot")
    assert [dict(x, desc=0, commands=0) for x in evs] == [{"ev": "bot", "chat": "7701", "bot": True, "desc": 0, "commands": 0, "empty": True, "blocked": False}], evs
    assert evs[0]["desc"] == "I press buttons" and [c["c"] for c in evs[0]["commands"]] == ["start", "help"], evs
    e.req("chat.close", chat="7701")
    bc(e, "bmsg 7701 40 7701 - 0 Again")
    e.events(0.3)
    bc(e, "bclear 7701")  # closed: no event
    assert only(e.events(0.4), "bot") == []
    e.stop()
finally:
    e.stop(check=False)
print("ALL OK")

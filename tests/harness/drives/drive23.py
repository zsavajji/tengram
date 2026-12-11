"""Bots, part one: inline keyboards (extra.kb and extra.via in chats.db; bot.press of every kind, `changed` when the button
is gone or the bot renamed it; bot.login), the `bot` event (after chat.open and at a full info update, for a bot's chat and
for groups), bot.start and t.me/bot?start= links. The bots, their chats and answers are the fake's (fake_bots.cpp, ids
7700 to 7799; `bboot` announces them)."""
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

def extra(e, chat, id):
    rows = e.q("select extra from messages where chat='%s' and id='%s'" % (chat, id))
    assert rows, (chat, id)
    return None if rows[0][0] == "NULL" else json.loads(rows[0][0])

# the fake's keyboard `ik` as the UI gets it: its web app button and its row of a buy and a game button are left out
KB = [[["Yes", "c", "p"], ["Alert", "c", "d"]], [["Site", "u"], ["Login", "l"], ["Confirm", "l"]],
      [["Maker", "p", "s"], ["Copy", "y"], ["Secret", "pw"], ["Off", "x"]],
      [["Here", "s"], ["Pick", "s"], ["There", "s"], ["Odd", "s"], ["Inv", "s"]], [["Open", "c", "l"], ["Fail", "c"]]]

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    # each command's updates flush before the next command: the transcript's events are the same every run
    for line in ("bboot", "bmsg 7701 10 7701 ik 0 Pick one", "bmsg 7701 11 7701 iv 7702 Found via gif",
                 "bmsg 7701 12 7701 - 7799 via a bot nobody knows", "bmsg -7710 20 7701 ik 0 Group buttons"):
        bc(e, line)
        e.events(0.3)

    # the rows: kb as filtered, kinds and styles; via by the bot's username, left out for one the engine doesn't know
    assert extra(e, "7701", "10") == {"kb": KB}, extra(e, "7701", "10")
    assert extra(e, "7701", "11") == {"kb": [[["Again", "s"]]], "via": "gif"}, extra(e, "7701", "11")
    assert extra(e, "7701", "12") is None
    assert extra(e, "-7710", "20") == {"kb": KB, "bot": "kb_bot"}  # a bot's message in a group: its username for /cmd@bot
    # chats.bot: 1 for a bot's private chat only; a chat whose user turns out to be a bot is written again
    assert e.q("select jid, bot from chats where jid in ('7701', '-7710', '-1000000007720', '1') order by jid") == [
        ["-1000000007720", "0"], ["-7710", "0"], ["1", "0"], ["7701", "1"]]
    e.cmd("chatnew 900 0 Robo"); e.events(0.4)
    assert e.q("select bot from chats where jid='900'") == [["0"]]
    e.cmd("userupd 900 bot"); evs = e.events(0.4)
    assert {"ev": "chats", "jids": ["900"]} in evs and e.q("select bot from chats where jid='900'") == [["1"]], evs

    def press(row, col, text, chat="7701", id="10", **f):
        return e.req("bot.press", chat=chat, id=id, row=row, col=col, text=text, **f)[0]
    bad(e.req("bot.press", id="10", row=0, col=0, text="Yes")[0], "bad_request", "chat")
    for f in ({}, {"id": "10"}, {"id": "10", "row": 0}, {"id": "10", "row": 0, "col": 0}, {"id": "x", "row": 0, "col": 0, "text": "Yes"},
              {"id": "10", "row": -1, "col": 0, "text": "Yes"}, {"id": "10", "row": "0", "col": 0, "text": "Yes"},
              {"id": "10", "row": 0, "col": 0, "text": 5}, {"id": "10", "row": 0, "col": 0.5, "text": "Yes"}):
        bad(e.req("bot.press", chat="7701", **f)[0], "bad_request")
    bad(press(2, 2, "Secret", password=5), "bad_request", "password")

    # callbacks: a toast, an alert, a URL to open at once, a bot that doesn't answer
    assert press(0, 0, "Yes")["result"] == {"text": "You said yes", "alert": False}
    assert press(0, 1, "Alert")["result"] == {"text": "Careful", "alert": True}
    assert press(4, 0, "Open")["result"] == {"text": "", "alert": False, "url": "https://t.me/kb_bot?start=fromcb", "now": True}
    bad(press(4, 1, "Fail"), "td", "BOT_RESPONSE_TIMEOUT")
    # a URL, a login URL that opens at once or asks first, a person, a text to copy, a disabled button
    assert press(1, 0, "Site")["result"] == {"url": "https://example.org/"}
    assert press(1, 1, "Login")["result"] == {"url": "https://login.example.org/ok", "now": True}
    assert press(1, 2, "Confirm")["result"] == {"login": {"domain": "site.example.org", "bot": "Kbot", "write": True}}
    assert press(2, 0, "Maker")["result"] == {"person": "6001"}
    assert press(2, 1, "Copy")["result"] == {"copy": "the code"}
    bad(press(2, 3, "Off"), "bad_request", "disabled")
    # the password button: none, an empty one, a wrong one, the right one
    bad(press(2, 2, "Secret"), "bad_request", "password")
    bad(press(2, 2, "Secret", password=""), "bad_request", "password")
    bad(press(2, 2, "Secret", password="nope"), "bad_password", "PASSWORD_HASH_INVALID")
    assert press(2, 2, "Secret", password="pw")["result"] == {"text": "Unlocked", "alert": False}
    # switch inline: this chat, chats of some types, a public chat its link names, a link to nobody, another kind of link
    q = lambda query: {"bot": "kb_bot", "query": query}
    ALL = {"users": True, "bots": True, "groups": True, "channels": True}
    assert press(3, 0, "Here")["result"] == {"inline": q("cats"), "here": True}
    assert press(3, 1, "Pick")["result"] == {"inline": q("dogs"), "pick": {"users": True, "bots": False, "groups": True, "channels": False}}
    assert press(3, 2, "There")["result"] == {"inline": q("x"), "chat": "-1000000006200", "name": "Supergroup", "kind": "group"}
    assert press(3, 3, "Odd")["result"] == {"inline": q("y"), "pick": ALL}
    assert press(3, 4, "Inv")["result"] == {"inline": q("z"), "pick": ALL}
    # a message that came through an inline bot: that bot's queries; and the same keyboard in a group
    assert press(0, 0, "Again", id="11")["result"] == {"inline": {"bot": "gif", "query": "more"}, "here": True}
    assert press(0, 0, "Yes", chat="-7710", id="20")["result"]["text"] == "You said yes"

    # changed: a place the keyboard doesn't have, another text, a message without a keyboard; a message that is gone is td
    bad(press(9, 0, "Yes"), "changed")
    bad(press(0, 5, "Yes"), "changed")
    bad(press(0, 0, "No"), "changed")
    bad(press(0, 0, "x", id="12"), "changed")
    bad(press(0, 0, "Yes", id="99"), "td", "Message not found")
    # the bot renames a button: the row follows (a `msgs` event), the old text is changed, the new one works
    bc(e, "bedit 7701 10 ik2")
    evs = e.events(0.4)
    assert {"ev": "msgs", "chat": "7701", "ids": ["10"]} in evs, evs
    assert extra(e, "7701", "10")["kb"][0] == [["Yes!", "c", "p"], ["Alert", "c", "d"]]
    bad(press(0, 0, "Yes"), "changed")
    assert press(0, 0, "Yes!")["result"]["text"] == "You said yes"

    # bot.login: the login button's URL, with or without the bot's right to write
    def login(row, col, text, **f):
        return e.req("bot.login", chat="7701", id="10", row=row, col=col, text=text, **f)[0]
    bad(login(1, 2, "Confirm"), "bad_request", "write")
    bad(login(1, 2, "Confirm", write="yes"), "bad_request", "write")
    assert login(1, 2, "Confirm", write=True)["result"] == {"url": "https://site.example.org/auth?button=32&write=1"}
    assert login(1, 1, "Login", write=False)["result"] == {"url": "https://site.example.org/auth?button=31&write=0"}
    bad(login(1, 0, "Site", write=True), "bad_request", "login")
    bad(login(1, 2, "Nope", write=True), "changed")

    # the `bot` event: once after chat.open, again at a full info update while the chat is open, not after chat.close.
    # Every open also says the chat's keyboard: none in these chats.
    def opened(chat):
        r, evs = e.req("chat.open", chat=chat)
        assert OK(r), r
        evs += e.events(0.3)
        assert only(evs, "keyboard") == [{"ev": "keyboard", "chat": chat, "id": ""}], evs
        return only(evs, "bot")
    CMDS = [{"c": "start", "d": "Start it"}, {"c": "help", "d": "Help me"}]
    def kbot(desc):
        return [{"ev": "bot", "chat": "7701", "bot": True, "desc": desc, "commands": CMDS, "empty": False, "blocked": False}]
    assert opened("7701") == kbot("I press buttons")
    bc(e, "bfull user")
    assert only(e.events(0.3), "bot") == kbot("I press buttons (1)")
    e.req("chat.close", chat="7701")
    bc(e, "bfull user")
    assert only(e.events(0.3), "bot") == []
    # a bot never written to (empty), one we stopped (blocked, no commands)
    assert opened("7702") == [{"ev": "bot", "chat": "7702", "bot": True, "desc": "GIFs for you", "commands": [{"c": "gif", "d": "Find a GIF"}],
                               "empty": True, "blocked": False}]
    assert opened("7703") == [{"ev": "bot", "chat": "7703", "bot": True, "desc": "Places near you", "commands": [], "empty": True, "blocked": True}]
    # groups: every bot's commands with its username; a bot without commands adds none; a change while open
    assert opened("-7710") == [{"ev": "bot", "chat": "-7710", "commands": [{"c": "start", "d": "Start it", "bot": "kb_bot"},
                                                                           {"c": "help", "d": "Help me", "bot": "kb_bot"}]}]
    bc(e, "bfull basic")
    assert [c["c"] for c in only(e.events(0.3), "bot")[0]["commands"]] == ["start", "help", "settings"]
    SUPER = "-1000000007720"
    assert opened(SUPER) == [{"ev": "bot", "chat": SUPER, "commands": [{"c": "help", "d": "Help me", "bot": "kb_bot"},
                                                                      {"c": "gif", "d": "Find a GIF", "bot": "gif"}]}]
    bc(e, "bfull super")
    assert [c["bot"] for c in only(e.events(0.3), "bot")[0]["commands"]] == ["kb_bot"]
    bc(e, "bfull super")  # no bot has commands any more: an empty list, not silence
    assert only(e.events(0.3), "bot") == [{"ev": "bot", "chat": SUPER, "commands": []}]
    # a group without bots: an empty list; a person's chat: nothing (and no request at all)
    assert opened("-6100") == [{"ev": "bot", "chat": "-6100", "commands": []}]
    assert opened("1") == []
    for chat in ("7702", "7703", "-7710", SUPER, "1", "-6100"):
        e.req("chat.close", chat=chat)

    # bot.start: the start message, with a parameter or none; only in a bot's chat
    r, _ = e.req("bot.start", chat="7702"); assert OK(r) and r["result"] == {"id": "7000"}, r
    assert e.q("select text, out, state from messages where chat='7702' and id='7000'") == [["/start", "1", "0"]]
    r, _ = e.req("bot.start", chat="7702", param="inline"); assert OK(r), r
    bad(e.req("bot.start", chat="7702", param=5)[0], "bad_request", "param")
    bad(e.req("bot.start")[0], "bad_request", "chat")
    for chat in ("6001", "-7710"):
        bad(e.req("bot.start", chat=chat)[0], "bad_chat", "not a bot's chat")
    bad(e.req("bot.start", chat="999999")[0], "bad_chat", "no such chat")

    # t.me/bot?start=: the bot's chat with its parameter, `auto` when the link starts at once; a person's link opens the person
    def link(url):
        return e.req("link.open", url=url)[0]
    assert link("https://t.me/kb_bot?start=abc")["result"] == {"bot": "7701", "name": "Kbot", "start": "abc", "auto": False}
    assert link("https://t.me/kb_bot?start=now")["result"] == {"bot": "7701", "name": "Kbot", "start": "now", "auto": True}
    assert link("https://t.me/dora_d?start=go")["result"] == {"person": "6001", "name": "Dora Dunn"}
    bad(link("https://t.me/nobody_here?start=go"), "link_invalid", "USERNAME_NOT_OCCUPIED")
    e.events(0.4)
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

"""Chat folders: the mirror (folders, folder_chats, engine_state's folders_main and folders_tags, chats.peer, people.contact), the
view folder_members (one case for each branch of TDLib's rule), and every folder.* request, chat.set / chat.pinOrder /
chat.readAll with `folder`, and link.open of an addlist link. The folders and the chats are the fake's (fake_folders.cpp; its
commands fset, fdel, fresend, fchat, fuser, fnew, ffail, fpremium, fmain, ftags; ids 8001 to 8016 are the chats made here)."""
from harness import *

OK = lambda r: r["ok"] is True
def bad(r, code, part=""):
    assert r["ok"] is False and r["error"]["code"] == code and part in r["error"]["message"], r
    return r

def fc(e, line, quiet=0.2):
    """A command to the fake's folders group; returns the events that follow it, once it has run (its ack is in the engine's log) and the
    engine has been quiet for `quiet` s: what a flush groups in one event does not depend on how fast the next command is sent."""
    n = e.logtext().count("FAKE folders ack")
    e.cmd(line)
    end = time.time() + 10
    while e.logtext().count("FAKE folders ack") <= n:
        assert time.time() < end, line
        time.sleep(0.01)
    return e.events(quiet)

def only(evs, ev):
    return [x for x in evs if x.get("ev") == ev]

def td_lines(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]

def mem(e, folder):
    return [r[0] for r in e.q("select chat from folder_members where folder=%d order by cast(chat as integer)" % folder)]

def rows(e, sql):
    return e.q(sql)

ME = "123456789012345"
NAMES = ["folder.get", "folder.save", "folder.delete", "folder.leave.options", "folder.order", "folder.tags", "folder.recommended",
         "folder.recommended.add", "folder.chat", "folder.chat.options", "folder.links", "folder.link.options", "folder.link.save",
         "folder.link.delete", "folder.join", "folder.news", "folder.news.done"]

# not logged in: every folder request is `unlinked`
U = Eng("u", data_dir("unlinked"))
try:
    for name in NAMES:
        bad(U.req(name, folder=2, chat="1", name="x", ids=[2], on=True, n=0, link="l", chats=["1"], **{"in": True})[0], "unlinked", "not logged in")
    U.stop()
finally:
    U.stop(check=False)

DATA = data_dir("data")
e = Eng("1", DATA, ready=True, extra={"FAKE_FOLDERS": "1"})
try:
    evs = e.events(0.9)
    assert len(only(evs, "folders")) >= 1, evs

    # the folders at start: rows, the chats a folder names, our own person (updateUser came before getMe's answer)
    assert rows(e, "select id, pos, name, color, shareable, links, contacts, non_contacts, bots, groups, channels, no_muted, no_read, no_archived from folders order by id") == [
        ["2", "0", "Work", "-1", "0", "0", "1", "0", "0", "1", "0", "0", "0", "0"],
        ["3", "1", "Reading", "3", "0", "0", "0", "0", "0", "0", "1", "0", "0", "0"]]
    assert rows(e, "select folder, chat, how, pin from folder_chats order by folder, cast(chat as integer)") == [
        ["2", "1", "1", "0"], ["2", "2", "1", "1"], ["2", "3", "0", "0"]]
    assert rows(e, "select key, value from engine_state where key like 'folders_%' order by key") == [["folders_main", "0"], ["folders_tags", "0"]]
    assert rows(e, "select contact from people where user='%s'" % ME) == [["1"]]
    assert rows(e, "select jid, peer from chats order by cast(jid as integer)") == [["1", "1"], ["2", "NULL"], ["3", "NULL"], ["4", "4"]]

    # the first definition that fails to come leaves the folder as it was; the next update brings it
    fc(e, "ffail getChatFolder 500 boom")
    evs = fc(e, "fset 2 Work2 pin=2,1 inc=4 exc=3 kinds=contacts,groups")
    assert len(only(evs, "folders")) == 1, evs
    assert rows(e, "select name from folders where id=2") == [["Work2"]]
    assert rows(e, "select chat, how, pin from folder_chats where folder=2 order by cast(chat as integer)") == [["1", "1", "0"], ["2", "1", "1"], ["3", "0", "0"]]
    evs = fc(e, "fresend")
    assert len(only(evs, "folders")) == 1, evs
    assert rows(e, "select chat, how, pin from folder_chats where folder=2 order by cast(chat as integer)") == [
        ["1", "1", "1"], ["2", "1", "2"], ["3", "0", "0"], ["4", "1", "0"]]

    # an identical update writes nothing and says nothing
    snap = rows(e, "select * from folders") + rows(e, "select * from folder_chats")
    assert only(fc(e, "fresend", 0.5), "folders") == []
    assert rows(e, "select * from folders") + rows(e, "select * from folder_chats") == snap

    # the chats the view is tried on (and their users): 8001 and 8013 are contacts, 8003 is a bot
    fc(e, "fuser 8001 contact"); fc(e, "fuser 8013 contact"); fc(e, "fuser 8003 bot"); fc(e, "fuser %s me" % ME)
    for line in ("fchat 8001 private P1", "fchat 8002 private P2", "fchat 8003 private Bot3", "fchat -8004 group G4",
                 "fchat -8005 channel C5", "fchat -8006 secret S6 user=8001", "fchat 8007 private M7 muted",
                 "fchat 8008 private M8 muted mention=1", "fchat 8009 private R9 unread=0", "fchat 8010 private A10 archive",
                 "fchat 8011 private P11", "fchat 8012 private P12", "fchat 8013 private P13", "fchat -8014 secret S14 user=8012",
                 "fchat -8015 secret S15 user=8013", "fchat 8016 private U16 unread=0 marked", "fchat %s private Self" % ME):
        fc(e, line)
    e.events(0.6)
    assert rows(e, "select jid, peer, bot, secret > 0 from chats where jid in ('8001','8003','-8006','-8005','%s') order by cast(jid as integer)" % ME) == [
        ["-8006", "8001", "0", "1"], ["-8005", "NULL", "0", "0"], ["8001", "8001", "0", "0"], ["8003", "8003", "1", "0"], [ME, ME, "0", "0"]]
    assert rows(e, "select name from chats where jid='%s'" % ME) == [["Saved Messages"]]
    assert rows(e, "select user, contact from people where user in ('8001','8013','8003') order by user") == [["8001", "1"], ["8003", "0"], ["8013", "1"]]

    # the rule, one case for each branch. F20: pinned, included, excluded, and a secret chat following its person
    fc(e, "fset 20 All pin=8011,8002 inc=8012 exc=8013 kinds=contacts,nonContacts,bots,groups,channels")
    fc(e, "fset 21 Contacts kinds=contacts")
    fc(e, "fset 22 Others kinds=nonContacts")
    fc(e, "fset 23 Bots kinds=bots")
    fc(e, "fset 24 Groups kinds=groups")
    fc(e, "fset 25 Channels kinds=channels")
    fc(e, "fset 26 Quiet kinds=contacts,nonContacts,bots,groups,channels ex=muted")
    fc(e, "fset 27 Unread kinds=contacts,nonContacts,bots,groups,channels ex=read")
    fc(e, "fset 28 Live kinds=contacts,nonContacts,bots,groups,channels ex=archived")
    fc(e, "fset 29 Mix kinds=nonContacts inc=8007,8009,8010 exc=8002 ex=muted,read,archived")
    e.events(0.8)
    every = {"1", "2", "3", "4", "8001", "8002", "8003", "-8004", "-8005", "-8006", "8007", "8008", "8009", "8010", "8011", "8012",
             "8013", "-8014", "-8015", "8016", ME}
    assert set(mem(e, 20)) == every - {"8013", "-8015"}, mem(e, 20)              # excluded; a secret chat with an excluded person
    assert "-8014" in mem(e, 20) and "8012" in mem(e, 20) and "8011" in mem(e, 20)
    assert rows(e, "select chat, pin from folder_members where folder=20 and pin > 0 order by pin desc") == [["8011", "2"], ["8002", "1"]]
    assert set(mem(e, 21)) == {"8001", "-8006", "8013", "-8015", ME}, mem(e, 21)  # contacts, their secret chats, Saved Messages
    assert set(mem(e, 22)) == {"1", "4", "8002", "8007", "8008", "8009", "8010", "8011", "8012", "-8014", "8016"}, mem(e, 22)
    assert set(mem(e, 23)) == {"8003"}, mem(e, 23)
    assert set(mem(e, 24)) == {"2", "-8004"}, mem(e, 24)
    assert set(mem(e, 25)) == {"3", "-8005"}, mem(e, 25)
    assert set(mem(e, 26)) == every - {"2", "3", "8007"}, mem(e, 26)             # muted out (3: the channels' own default), unless it has a mention (8008)
    assert set(mem(e, 27)) == every - {"2", "4", "8009"}, mem(e, 27)             # read out; marked unread (3, 8016) and mentions stay
    assert set(mem(e, 28)) == every - {"4", "8010"}, mem(e, 28)
    assert set(mem(e, 29)) == {"1", "8007", "8008", "8009", "8010", "8011", "8012", "-8014", "8016"}, mem(e, 29)  # included beat the switches

    # a secret chat follows its person's inclusion; a mention keeps a muted chat; the clock is read by the view
    assert "8008" in mem(e, 26) and "8007" not in mem(e, 26)

    # a removed folder's rows go, with its chats
    assert len(only(fc(e, "fdel 29"), "folders")) == 1
    assert rows(e, "select count(*) from folders where id=29") == [["0"]]
    assert rows(e, "select count(*) from folder_chats where folder=29") == [["0"]]
    assert mem(e, 29) == []

    def ref(jid, name, kind=0, pin=None):
        r = {"jid": jid, "name": name, "kind": kind}
        if pin is not None:
            r["pin"] = pin
        return r
    def folder_ids():
        return [int(r[0]) for r in rows(e, "select id from folders order by pos")]
    def edit_line(n=-1):
        return td_lines(e, "editChatFolder")[n]

    # folder.get: the pinned chats first, in order, then the included ones; the excluded
    r, _ = e.req("folder.get", folder=20); assert OK(r), r
    assert r["result"] == {"name": "All", "color": -1, "shareable": False, "contacts": True, "nonContacts": True, "bots": True, "groups": True,
                           "channels": True, "noMuted": False, "noRead": False, "noArchived": False,
                           "included": [ref("8011", "P11", pin=True), ref("8002", "P2", pin=True), ref("8012", "P12", pin=False)],
                           "excluded": [ref("8013", "P13")]}, r
    r, _ = e.req("folder.get", folder=26); assert r["result"]["noMuted"] is True and r["result"]["included"] == [], r
    for f in ({}, {"folder": 0}, {"folder": "2"}, {"folder": 2.5}, {"folder": -1}):
        bad(e.req("folder.get", **f)[0], "bad_request")
    bad(e.req("folder.get", folder=999)[0], "not_found")

    # folder.save, a new folder: Telegram's own rules are the td error
    r, _ = e.req("folder.save", name="New one", contacts=True, included=["8001", "8002"], excluded=["8003"]); assert OK(r), r
    new = r["result"]["folder"]
    assert isinstance(new, int) and new >= 30 and len(only(e.events(0.5), "folders")) == 1
    assert rows(e, "select name, color, shareable, contacts, non_contacts from folders where id=%d" % new) == [["New one", "-1", "0", "1", "0"]]
    assert rows(e, "select chat, how, pin from folder_chats where folder=%d order by cast(chat as integer)" % new) == [["8001", "1", "0"], ["8002", "1", "0"], ["8003", "0", "0"]]
    line = td_lines(e, "createChatFolder")[-1]
    assert "color_id = -1" in line and "is_shareable = false" in line and "icon = chatFolderIcon" not in line, line
    for f in ({}, {"name": ""}, {"name": 5}, {"name": "x", "included": "8001"}, {"name": "x", "included": ["a"]}, {"name": "x", "excluded": [8001]},
              {"name": "x", "contacts": "yes"}, {"name": "x", "color": 7}, {"name": "x", "color": 1.5}, {"name": "x", "folder": 0}, {"name": "x", "folder": "3"}):
        bad(e.req("folder.save", **f)[0], "bad_request")
    bad(e.req("folder.save", name="x" * 13)[0], "td", "title")            # Telegram: 1 to 12 characters
    bad(e.req("folder.save", name="Colour", color=3)[0], "td", "Premium")  # a colour needs Premium
    bad(e.req("folder.save", name="x", folder=999)[0], "not_found")

    # folder.save, an existing folder keeps its icon, its shared mark, its name's entities and its pins that stay
    fc(e, "fset 40 Keep icon=Work animate share links pin=8011,8002 inc=8012")
    e.events(0.5)
    r, _ = e.req("folder.save", folder=40, name="Keep", contacts=True, included=["8002", "8012", "8013"], excluded=["8001"]); assert OK(r), r
    assert r["result"] == {"folder": 40}, r
    line = edit_line()
    assert 'icon = chatFolderIcon { name = "Work" }' in line and "animate_custom_emoji = true" in line and "is_shareable = true" in line, line
    assert "pinned_chat_ids = vector[1] { 8002 }" in line and "included_chat_ids = vector[2] { 8012 8013 }" in line, line
    assert "excluded_chat_ids = vector[1] { 8001 }" in line and "include_contacts = true" in line and "color_id = -1" in line, line
    e.events(0.5)
    r, _ = e.req("folder.get", folder=40)
    assert r["result"]["included"] == [ref("8002", "P2", pin=True), ref("8012", "P12", pin=False), ref("8013", "P13", pin=False)], r
    assert rows(e, "select chat, how, pin from folder_chats where folder=40 order by cast(chat as integer)") == [
        ["8001", "0", "0"], ["8002", "1", "1"], ["8012", "1", "0"], ["8013", "1", "0"]]
    r, _ = e.req("folder.save", folder=40, name="Renamed", included=["8002"]); assert OK(r), r  # a new name: a plain one; the rest is as given
    line = edit_line()
    assert "animate_custom_emoji = false" in line and 'icon = chatFolderIcon { name = "Work" }' in line and "include_contacts = false" in line, line
    assert "pinned_chat_ids = vector[1] { 8002 }" in line and "included_chat_ids = vector[0]" in line, line
    e.events(0.5)
    assert rows(e, "select name from folders where id=40") == [["Renamed"]]

    # folder.delete, with the chats to leave; folder.leave.options
    fc(e, "fset 41 Gone pin=8001 inc=8002 share")
    e.events(0.4)
    r, _ = e.req("folder.leave.options", folder=41); assert OK(r), r
    assert r["result"] == {"chats": [ref("8001", "P1"), ref("8002", "P2")]}, r
    bad(e.req("folder.leave.options", folder=999)[0], "td", "Chat folder not found")
    bad(e.req("folder.leave.options")[0], "bad_request")
    r, _ = e.req("folder.delete", folder=41, leave=["8001"]); assert OK(r), r
    assert "leave_chat_ids = vector[1] { 8001 }" in td_lines(e, "deleteChatFolder")[-1]
    assert len(only(e.events(0.5), "folders")) == 1 and rows(e, "select count(*) from folders where id=41") == [["0"]]
    fc(e, "fset 42 Empty")
    r, _ = e.req("folder.delete", folder=42); assert OK(r), r
    assert "leave_chat_ids = vector[0]" in td_lines(e, "deleteChatFolder")[-1]
    e.events(0.4)
    for f in ({}, {"folder": 0}, {"folder": 40, "leave": "8001"}, {"folder": 40, "leave": ["x"]}):
        bad(e.req("folder.delete", **f)[0], "bad_request")
    bad(e.req("folder.delete", folder=999)[0], "td")

    # folder.order; a place for All chats other than the first, and tags, need Premium
    ids = folder_ids()
    r, _ = e.req("folder.order", ids=ids[::-1]); assert OK(r), r
    assert "main_chat_list_position = 0" in td_lines(e, "reorderChatFolders")[-1]
    assert len(only(e.events(0.5), "folders")) == 1 and folder_ids() == ids[::-1]
    for f in ({}, {"ids": "2"}, {"ids": ["2"]}, {"ids": [0]}, {"ids": [2.5]}, {"ids": ids, "main": -1}, {"ids": ids, "main": "1"}):
        bad(e.req("folder.order", **f)[0], "bad_request")
    bad(e.req("folder.order", ids=ids[1:])[0], "td", "Wrong chat folder identifiers")
    bad(e.req("folder.order", ids=ids, main=1)[0], "td", "Premium")
    bad(e.req("folder.tags", on=True)[0], "td", "Premium")
    for f in ({}, {"on": "yes"}, {"on": 1}):
        bad(e.req("folder.tags", **f)[0], "bad_request")
    fc(e, "fpremium 1")
    r, _ = e.req("folder.order", ids=ids, main=1); assert OK(r), r
    e.events(0.5)
    assert rows(e, "select value from engine_state where key='folders_main'") == [["1"]] and folder_ids() == ids
    r, _ = e.req("folder.order", ids=ids[::-1]); assert OK(r), r  # main absent: where it is
    assert "main_chat_list_position = 1" in td_lines(e, "reorderChatFolders")[-1]
    e.events(0.4)
    r, _ = e.req("folder.tags", on=True); assert OK(r), r
    assert len(only(e.events(0.5), "folders")) == 1 and rows(e, "select value from engine_state where key='folders_tags'") == [["1"]]
    r, _ = e.req("folder.save", folder=40, name="Renamed", color=4, included=["8002"]); assert OK(r), r
    e.events(0.4)
    r, _ = e.req("folder.save", folder=40, name="Renamed", included=["8002"]); assert OK(r), r  # no colour: the folder's own stays
    assert "color_id = 4" in edit_line(), edit_line()
    e.events(0.4)
    assert rows(e, "select color from folders where id=40") == [["4"]]

    # folder.recommended, per connection
    r, _ = e.req("folder.recommended"); assert OK(r), r
    assert r["result"] == {"folders": [{"n": 0, "name": "Bots", "desc": "All Bots"}, {"n": 1, "name": "Unread", "desc": "All Unread"}]}, r
    c2 = e.conn()
    bad(c2.rpc("a1", "folder.recommended.add", n=0)[0], "bad_request")  # not this connection's list
    r, _ = e.req("folder.recommended.add", n=0); assert OK(r), r
    added = r["result"]["folder"]
    assert "include_bots = true" in td_lines(e, "createChatFolder")[-1]
    e.events(0.5)
    assert rows(e, "select name, bots from folders where id=%d" % added) == [["Bots", "1"]]
    bad(e.req("folder.recommended.add", n=0)[0], "bad_request")  # once
    bad(e.req("folder.recommended.add", n=7)[0], "bad_request")
    for f in ({}, {"n": -1}, {"n": "0"}):
        bad(e.req("folder.recommended.add", **f)[0], "bad_request")
    r, _ = e.req("folder.recommended.add", n=1); assert OK(r), r  # the other one, still there
    e.events(0.5)
    c2.s.close()

    # folder.chat: out of the included chats, out of the pinned ones, out of a kind (excluded); in again
    fc(e, "fset 50 Inc inc=8001")
    fc(e, "fset 51 ByKind kinds=contacts")
    fc(e, "fset 52 Pin pin=8011 inc=8012")
    e.events(0.5)
    assert "8001" in mem(e, 51) and "8001" in mem(e, 50)
    r, _ = e.req("folder.chat", folder=50, chat="8001", **{"in": False}); assert OK(r), r
    line = edit_line()
    assert "included_chat_ids = vector[0]" in line and "excluded_chat_ids = vector[0]" in line, line  # no kind holds it: no exclusion
    r, _ = e.req("folder.chat", folder=51, chat="8001", **{"in": False}); assert OK(r), r
    assert "excluded_chat_ids = vector[1] { 8001 }" in edit_line(), edit_line()
    r, _ = e.req("folder.chat", folder=51, chat="8001", **{"in": False}); assert OK(r), r  # already excluded: once
    assert "excluded_chat_ids = vector[1] { 8001 }" in edit_line(), edit_line()
    r, _ = e.req("folder.chat", folder=52, chat="8011", **{"in": False}); assert OK(r), r
    assert "pinned_chat_ids = vector[0]" in edit_line() and "included_chat_ids = vector[1] { 8012 }" in edit_line(), edit_line()
    e.events(0.6)
    assert "8001" not in mem(e, 50) and "8001" not in mem(e, 51) and "8011" not in mem(e, 52)
    r, _ = e.req("folder.chat", folder=52, chat="8011", **{"in": True}); assert OK(r), r
    assert "chatListFolder { chat_folder_id = 52 }" in td_lines(e, "addChatToList")[-1], td_lines(e, "addChatToList")[-1]
    e.events(0.5)
    assert "8011" in mem(e, 52)
    for f in ({"folder": 52, "chat": "8011"}, {"folder": 52, "chat": "8011", "in": "yes"}, {"folder": 52, "in": True}, {"chat": "8011", "in": True},
              {"folder": 0, "chat": "8011", "in": True}, {"folder": 52, "chat": 8011, "in": True}):
        bad(e.req("folder.chat", **f)[0], "bad_request")
    bad(e.req("folder.chat", folder=999, chat="8011", **{"in": True})[0], "not_found")
    bad(e.req("folder.chat", folder=999, chat="8011", **{"in": False})[0], "not_found")

    # folder.chat.options: the folders among the lists the chat can be added to
    r, _ = e.req("folder.chat.options", chat="8011"); assert OK(r), r
    want = [int(x[0]) for x in rows(e, "select id from folders where id not in (select folder from folder_chats where chat='8011' and how=1) order by id")]
    assert sorted(r["result"]["add"]) == want and 52 not in want and 20 not in want, (r, want)
    bad(e.req("folder.chat.options")[0], "bad_request")

    # the pins and reading of a folder's list
    fc(e, "fset 60 Pins pin=8011")
    e.events(0.4)
    r, _ = e.req("chat.set", chat="8002", pin=True, folder=60); assert OK(r), r
    assert "chatListFolder { chat_folder_id = 60 }" in td_lines(e, "toggleChatIsPinned")[-1], td_lines(e, "toggleChatIsPinned")[-1]
    e.events(0.5)
    assert rows(e, "select chat, pin from folder_chats where folder=60 order by pin desc") == [["8002", "2"], ["8011", "1"]]
    assert rows(e, "select pinned from chats where jid='8002'") == [["0"]]  # the main list's pin is not touched
    r, _ = e.req("chat.set", chat="8001", pin=True, folder=60); assert OK(r), r
    r, _ = e.req("chat.set", chat="8003", pin=True, folder=60)
    bad(r, "td", "pinned")                                                  # Telegram's limit
    r, _ = e.req("chat.set", chat="8002", pin=False, folder=60); assert OK(r), r
    e.events(0.5)
    assert rows(e, "select chat, how, pin from folder_chats where folder=60 order by cast(chat as integer)") == [["8001", "1", "2"], ["8002", "1", "0"], ["8011", "1", "1"]], \
        rows(e, "select chat, how, pin from folder_chats where folder=60 order by cast(chat as integer)")
    r, _ = e.req("chat.set", chat="8003", pin=True); assert OK(r), r
    assert "chatListMain" in td_lines(e, "toggleChatIsPinned")[-1], td_lines(e, "toggleChatIsPinned")[-1]
    for f in ({"mute": 0, "folder": 60}, {"pin": True, "folder": 0}, {"pin": True, "folder": "60"}, {"pin": True, "folder": 1.5}):
        bad(e.req("chat.set", chat="8002", **f)[0], "bad_request")
    bad(e.req("chat.set", chat="8002", pin=True, folder=999)[0], "td", "Chat folder not found")
    r, _ = e.req("chat.pinOrder", ids=["8011", "8001"], folder=60); assert OK(r), r
    assert "chatListFolder { chat_folder_id = 60 }" in td_lines(e, "setPinnedChats")[-1], td_lines(e, "setPinnedChats")[-1]
    e.events(0.5)
    assert rows(e, "select chat, pin from folder_chats where folder=60 and pin > 0 order by pin desc") == [["8011", "2"], ["8001", "1"]]
    r, _ = e.req("chat.pinOrder", ids=["8011"]); assert OK(r), r
    assert "chatListMain" in td_lines(e, "setPinnedChats")[-1]
    bad(e.req("chat.pinOrder", ids=["8011"], folder=0)[0], "bad_request")
    bad(e.req("chat.pinOrder", ids=["8011"], folder="60")[0], "bad_request")
    before = len(td_lines(e, "readChatList"))
    r, _ = e.req("chat.readAll", folder=60); assert OK(r), r
    reads = td_lines(e, "readChatList")[before:]
    assert len(reads) == 1 and "chatListFolder { chat_folder_id = 60 }" in reads[0], reads  # only that folder's list
    r, _ = e.req("chat.readAll"); assert OK(r), r
    reads = td_lines(e, "readChatList")[before + 1:]
    assert len(reads) == 2 and "chatListMain" in reads[0] and "chatListArchive" in reads[1], reads
    bad(e.req("chat.readAll", folder=0)[0], "bad_request")
    bad(e.req("chat.readAll", folder=999)[0], "td", "Chat folder not found")

    # shared folders: the links, the addlist link of someone else, the news
    fc(e, "fset 70 Shared share pin=8001 inc=8002,8003")
    e.events(0.4)
    assert e.req("folder.links", folder=70)[0]["result"] == {"links": []}
    r, _ = e.req("folder.link.options", folder=70); assert OK(r), r
    assert r["result"] == {"chats": [ref("8001", "P1"), ref("8002", "P2"), ref("8003", "Bot3")]}, r
    r, _ = e.req("folder.link.save", folder=70, chats=["8001", "8002"], name="first"); assert OK(r), r
    link = r["result"]["link"]
    assert r["result"] == {"link": link, "name": "first", "chats": [ref("8001", "P1"), ref("8002", "P2")]} and link.startswith("https://t.me/addlist/"), r
    assert len(only(e.events(0.5), "folders")) == 1 and rows(e, "select shareable, links from folders where id=70") == [["1", "1"]]
    r, _ = e.req("folder.link.save", folder=70, chats=["8001"], link=link); assert OK(r), r  # a link given: changed, name ""
    assert r["result"] == {"link": link, "name": "", "chats": [ref("8001", "P1")]}, r
    assert "editChatFolderInviteLink" in td_lines(e, "ChatFolderInviteLink")[-1]
    assert e.req("folder.links", folder=70)[0]["result"] == {"links": [{"link": link, "name": "", "chats": [ref("8001", "P1")]}]}
    for f in ({"folder": 70}, {"folder": 70, "chats": []}, {"folder": 70, "chats": [1]}, {"folder": 70, "chats": ["8001"], "link": 5},
              {"folder": 70, "chats": ["8001"], "name": 5}, {"chats": ["8001"]}):
        bad(e.req("folder.link.save", **f)[0], "bad_request")
    bad(e.req("folder.link.save", folder=999, chats=["8001"])[0], "td", "Chat folder not found")
    bad(e.req("folder.link.delete", folder=70)[0], "bad_request")
    bad(e.req("folder.link.delete", folder=70, link="")[0], "bad_request")
    bad(e.req("folder.link.delete", folder=70, link="https://t.me/addlist/none")[0], "td", "INVITE_SLUG_INVALID")
    r, _ = e.req("folder.link.delete", folder=70, link=link); assert OK(r), r
    assert len(only(e.events(0.5), "folders")) == 1 and rows(e, "select links from folders where id=70") == [["0"]]
    bad(e.req("folder.links")[0], "bad_request")
    bad(e.req("folder.links", folder=999)[0], "td")
    bad(e.req("folder.link.options", folder=999)[0], "td")

    # link.open of an addlist link: what is missing, what we have; the folder's id when we have it
    r, _ = e.req("link.open", url="https://t.me/addlist/new1"); assert OK(r), r
    assert r["result"] == {"addlist": {"link": "https://t.me/addlist/new1", "folder": 0, "name": "Shared",
                                       "missing": [ref("3", "News", 3)], "added": [ref("1", "Anna"), ref("2", "Friends", 1)]}}, r
    r, _ = e.req("link.open", url="https://t.me/addlist/have1"); assert OK(r), r
    assert r["result"]["addlist"]["folder"] == 2 and r["result"]["addlist"]["name"] == "Work2", r
    bad(e.req("link.open", url="https://t.me/addlist/bad1")[0], "link_invalid")
    r, _ = e.req("folder.join", link="https://t.me/addlist/new1", chats=["3"]); assert OK(r), r
    assert "chat_ids = vector[1] { 3 }" in td_lines(e, "addChatFolderByInviteLink")[-1]
    assert len(only(e.events(0.5), "folders")) == 1
    joined = rows(e, "select id from folders where name='Shared' and id > 70")
    assert len(joined) == 1, joined
    bad(e.req("folder.join", link="https://t.me/addlist/bad1", chats=[])[0], "td", "INVITE_SLUG_EXPIRED")
    for f in ({"chats": []}, {"link": "x"}, {"link": "x", "chats": "3"}, {"link": "x", "chats": [3]}, {"link": "", "chats": []}):
        bad(e.req("folder.join", **f)[0], "bad_request")

    j = int(joined[0][0])
    fc(e, "fnew %d 3 4" % j)
    r, _ = e.req("folder.news", folder=j); assert OK(r), r
    assert r["result"] == {"chats": [ref("3", "News", 3), ref("4", "Carl")]}, r
    r, _ = e.req("folder.news.done", folder=j, chats=["3"]); assert OK(r), r
    assert "added_chat_ids = vector[1] { 3 }" in td_lines(e, "processChatFolderNewChats")[-1]
    e.events(0.5)
    assert rows(e, "select chat, how from folder_chats where folder=%d and chat='3'" % j) == [["3", "1"]]
    r, _ = e.req("folder.news.done", folder=j, chats=[]); assert OK(r), r  # dismiss
    assert e.req("folder.news", folder=j)[0]["result"] == {"chats": []}
    for f in ({"folder": j}, {"folder": j, "chats": "3"}, {"chats": []}, {"folder": j, "chats": [3]}):
        bad(e.req("folder.news.done", **f)[0], "bad_request")
    bad(e.req("folder.news", folder=999)[0], "td")
    bad(e.req("folder.news")[0], "bad_request")
    bad(e.req("folder.news.done", folder=999, chats=[])[0], "td")

    # back to the folders the fake starts with, as the tables hold them, and the stop
    for f in folder_ids():
        if f not in (2, 3):
            fc(e, "fdel %d" % f)
    fc(e, "fset 2 Work icon=Work pin=2 inc=1 exc=3 kinds=contacts,groups")
    fc(e, "fset 3 Reading color=3 kinds=channels")
    fc(e, "ftags 0")
    r, _ = e.req("folder.order", ids=[2, 3], main=0); assert OK(r), r
    e.events(0.8)
    assert folder_ids() == [2, 3] and rows(e, "select count(*) from folder_chats where folder not in (2, 3)") == [["0"]]
    assert rows(e, "select key, value from engine_state where key like 'folders_%' order by key") == [["folders_main", "0"], ["folders_tags", "0"]]
    e.stop()

    # the same folders again: nothing is written, so nothing is said
    e = Eng("2", DATA, ready=True, extra={"FAKE_FOLDERS": "1"})
    evs = e.events(1.0)
    assert only(evs, "folders") == [] and not any("syncing" in x for x in only(evs, "link")), evs
    assert folder_ids() == [2, 3] and rows(e, "select contact from people where user='%s'" % ME) == [["1"]]
    e.stop()

    # a start whose chat list was not marked complete, with rows there: loads everything again, without `syncing`
    assert rows(e, "select count(*) from engine_state where key='chatlist_complete'") == [["1"]]
    query(DATA, "delete from engine_state where key='chatlist_complete'")
    kept = rows(e, "select count(*) from chats")
    e = Eng("3", DATA, ready=True, extra={"FAKE_FOLDERS": "1"})
    evs = e.events(1.0)
    assert not any("syncing" in x for x in only(evs, "link")) and "loading all of it again" in e.logtext(), (evs, e.logtext())
    assert "FAKE loadChats main 100" in e.logtext() and rows(e, "select count(*) from engine_state where key='chatlist_complete'") == [["1"]]
    assert rows(e, "select count(*) from chats") == kept
    e.stop()
finally:
    e.stop(check=False)

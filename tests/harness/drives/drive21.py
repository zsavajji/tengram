"""The account's requests (engine/account.cpp, profile.cpp, sessions.cpp; docs/protocol.md "Privacy and security", profile.get, profile.set,
sessions.*): every request with valid fields and each error branch of its handler, the TDLib refusals that have a reply of their own
(bad_password, bad_email, bad_code, bad_name, too_fresh), and the replies that leave a field out when its call failed. The account is the
fake's (fake_account.cpp: privacy rules, the password, the sessions and websites keep what the requests change; `afail <request>` makes
the next request of that name fail, `me <n>` is the profile getMe gives); the people of the block list come from fake_people.cpp (`pboot`)."""
from harness import *

OK = lambda r: r["ok"] is True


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


def fail(e, request, code, message):
    fc(e, "account", "afail %s %d %s" % (request, code, message))


def td_lines(e, text):
    return [l for l in open(os.path.join(HERE, "td-%s.txt" % e.tag)).read().splitlines() if text in l]


RULES = {"phone": "contacts", "phoneFind": "everybody", "status": "nobody", "photo": "everybody", "forwards": "nobody", "calls": "nobody",
         "birthday": "contacts", "gifts": "nobody", "bio": "everybody", "music": "everybody", "invites": "contacts"}
EXC = {"phone": True, "status": True, "photo": True, "calls": True, "music": True, "invites": True}
PW = {"set": True, "hint": "pet", "recovery": True, "pendingEmail": "", "resetDate": 1900000000}

COMMANDS = ["profile.get", "profile.set", "privacy.get", "privacy.set", "password.set", "password.email", "password.code", "password.resend",
            "password.off", "autodelete.set", "blocked.list", "blocked.set", "account.ttl", "websites.list", "websites.disconnect",
            "payments.clear", "contacts.clearImported", "contacts.book", "topchats.set", "sessions.list", "sessions.terminate",
            "sessions.terminateOthers", "sessions.confirmQr"]

# ---- before the login every one of them says so
e0 = Eng("0", data_dir("out"))
try:
    for cmd in COMMANDS:
        bad(e0.req(cmd)[0], "unlinked", "not logged in")
    e0.stop()
finally:
    e0.stop(check=False)

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
PIC = os.path.join(HERE, "me.jpg")
open(PIC, "wb").write(b"\xff\xd8 not really a picture")
try:
    e.events(0.8)
    fc(e, "people", "pboot")
    e.events(0.8)

    # ---- profile.get: getMe, the big photo (here, downloaded, failing, never finishing), the bio from getUserFullInfo
    r, _ = e.req("profile.get")
    assert r["result"] == {"name": "Ann B", "about": "About me", "phone": "", "picture": ""}, r  # the fake's own getMe: no phone, no photo
    for n, want in ((1, {"name": "Ann Brown", "about": "About me", "phone": "+390000000", "picture": "/files/me9500.jpg"}),
                    (2, {"name": "Ann", "about": "About me", "phone": "", "picture": "/files/dl9501"}),
                    (3, {"name": "bob Bell", "about": "", "phone": "", "picture": ""}),       # the download fails
                    (4, {"name": "Ann", "about": "About me", "phone": "", "picture": ""}),    # and one that does not finish
                    (5, {"name": "Ann", "about": "About me", "phone": "+390000000", "picture": ""})):
        fc(e, "account", "me %d" % n)
        r, _ = e.req("profile.get")
        assert r["result"] == want, (n, r)
    fail(e, "getMe", 500, "ME_FAILED")
    bad(e.req("profile.get")[0], "td", "500 ME_FAILED")
    fc(e, "people", "pfail getUserFullInfo 1 400 USER_FULL_INFO_FAILED")
    bad(e.req("profile.get")[0], "td", "USER_FULL_INFO_FAILED")

    # ---- profile.set: the checks come first, nothing is sent for a request that fails them
    sent = len(td_lines(e, "setName")) + len(td_lines(e, "setBio")) + len(td_lines(e, "setProfilePhoto")) + len(td_lines(e, "deleteProfilePhoto"))
    for f in ({}, {"name": 5}, {"about": None}, {"picture": 5}, {"name": "x", "about": 7}, {"name": ""}, {"name": "   "}, {"name": "x" * 65},
              {"name": "é" * 65}, {"about": "ñ" * 71}, {"about": "x" * 71}, {"picture": "relative.jpg"}, {"picture": HERE},
              {"picture": os.path.join(HERE, "nothing.jpg")}, {"name": "ok", "about": "ok", "picture": "relative.jpg"}):
        bad(e.req("profile.set", **f)[0], "bad_request")
    assert sent == len(td_lines(e, "setName")) + len(td_lines(e, "setBio")) + len(td_lines(e, "setProfilePhoto")) + len(td_lines(e, "deleteProfilePhoto"))
    for f in ({"name": "Ann Marie  Brown "}, {"name": "Cher"}, {"name": "é" * 64}, {"about": ""}, {"about": "ñ" * 70, "name": " Zed "},
              {"picture": PIC}, {"name": "A B", "about": "bio", "picture": PIC}):
        assert OK(e.req("profile.set", **f)[0]), f
    fc(e, "account", "me 1")
    r, _ = e.req("profile.get")
    assert r["result"]["picture"] == "/files/me9500.jpg", r
    assert OK(e.req("profile.set", picture="")[0])  # deletes the photo that is there
    fc(e, "account", "me 5")
    assert OK(e.req("profile.set", picture="")[0])  # nothing to delete
    assert OK(e.req("profile.set", picture="", name="No Photo", about="x")[0])
    r, _ = e.req("profile.get")
    assert r["result"]["name"] == "No Photo", r
    # a failure ends it: the ones before stay done, the ones after are not sent
    fail(e, "setName", 400, "FIRSTNAME_INVALID")
    bad(e.req("profile.set", name="Bad", about="not sent", picture=PIC)[0], "bad_name", "400 FIRSTNAME_INVALID")
    fail(e, "setBio", 400, "BIO_TOO_LONG")
    bad(e.req("profile.set", name="Good", about="bad", picture=PIC)[0], "td", "BIO_TOO_LONG")
    fail(e, "setProfilePhoto", 400, "PHOTO_INVALID_DIMENSIONS")
    bad(e.req("profile.set", about="fine", picture=PIC)[0], "td", "PHOTO_INVALID_DIMENSIONS")
    fc(e, "account", "me 1")
    fail(e, "deleteProfilePhoto", 400, "PHOTO_ID_INVALID")
    bad(e.req("profile.set", picture="")[0], "td", "PHOTO_ID_INVALID")
    fail(e, "getMe", 500, "ME_FAILED")
    bad(e.req("profile.set", picture="")[0], "td", "ME_FAILED")
    fc(e, "account", "me 0")

    # ---- privacy.get: every rule, the exceptions, the password and the rest
    r, _ = e.req("privacy.get")
    assert r["result"] == {"rules": RULES, "exceptions": EXC, "password": PW, "autoDelete": 86400, "blocked": 75, "ttlDays": 180,
                           "topChats": True, "imported": 7}, r
    for opt, want in (("true", False), ("false", True)):
        fc(e, "account", "topopt " + opt)
        r, _ = e.req("privacy.get")
        assert r["result"]["topChats"] is want, r
    fc(e, "account", "topopt empty")
    # a call that fails leaves its field out and the reply goes on
    for key, field in (("getUserPrivacySettingRules/phone", None), ("getUserPrivacySettingRules/bio", None), ("getPasswordState", "password"),
                       ("getDefaultMessageAutoDeleteTime", "autoDelete"), ("getBlockedMessageSenders", "blocked"), ("getAccountTtl", "ttlDays"),
                       ("getOption", "topChats"), ("getImportedContactCount", "imported")):
        fail(e, key, 500, "BROKEN")
        r, _ = e.req("privacy.get")
        want = dict(RULES)
        if field is None:
            del want[key.split("/")[1]]
        else:
            assert field not in r["result"], r
        assert r["result"]["rules"] == want, r
    fail(e, "all", 500, "EVERYTHING_BROKEN")
    r, _ = e.req("privacy.get")
    assert r["result"] == {"rules": {}, "exceptions": {}}, r
    fc(e, "account", "aheal")

    # ---- privacy.set: the base changes, the exceptions stay in their order
    for key, value in (("phone", "everybody"), ("phoneFind", "contacts"), ("status", "contacts"), ("photo", "nobody"), ("forwards", "everybody"),
                       ("calls", "contacts"), ("birthday", "nobody"), ("gifts", "everybody"), ("bio", "contacts"), ("music", "nobody"),
                       ("invites", "everybody")):
        assert OK(e.req("privacy.set", key=key, value=value)[0]), (key, value)
    r, _ = e.req("privacy.get")
    assert r["result"]["rules"] == {"phone": "everybody", "phoneFind": "contacts", "status": "contacts", "photo": "nobody", "forwards": "everybody",
                                    "calls": "contacts", "birthday": "nobody", "gifts": "everybody", "bio": "contacts", "music": "nobody",
                                    "invites": "everybody"}, r
    assert r["result"]["exceptions"] == EXC, r  # the lists and the bots stayed, the empty lists were dropped
    assert OK(e.req("privacy.set", key="phone", value="nobody")[0])
    assert OK(e.req("privacy.set", key="phoneFind", value="everybody")[0])
    for f in ({}, {"key": "phone"}, {"value": "nobody"}, {"key": 5, "value": "nobody"}, {"key": "phone", "value": 5}):
        bad(e.req("privacy.set", **f)[0], "bad_request", "need the fields key and value")
    bad(e.req("privacy.set", key="nothing", value="nobody")[0], "bad_request", "key is phone")
    for v in ("", "everyone", "Nobody"):
        bad(e.req("privacy.set", key="phone", value=v)[0], "bad_request", "value is everybody")
    bad(e.req("privacy.set", key="phoneFind", value="nobody")[0], "bad_request", "phoneFind is everybody or contacts")
    fail(e, "getUserPrivacySettingRules/phone", 500, "READ_FAILED")
    bad(e.req("privacy.set", key="phone", value="contacts")[0], "td", "READ_FAILED")
    fail(e, "setUserPrivacySettingRules/phone", 400, "RULES_INVALID")
    bad(e.req("privacy.set", key="phone", value="contacts")[0], "td", "RULES_INVALID")

    # ---- password.*
    for cmd, fields in (("password.set", [{}, {"old": ""}, {"new": "x"}, {"old": 1, "new": "x"}, {"old": "", "new": ""}, {"old": "", "new": "x", "hint": 5},
                                        {"old": "", "new": "x", "email": 5}]),
                        ("password.email", [{}, {"password": "x"}, {"email": "a@b.c"}, {"password": "x", "email": ""}, {"password": 1, "email": "a@b.c"}]),
                        ("password.code", [{}, {"code": ""}, {"code": 5}]), ("password.off", [{}, {"old": 5}])):
        for f in fields:
            bad(e.req(cmd, **f)[0], "bad_request", "need the field")
    r, _ = e.req("password.set", old="", new="secret", hint="pet2")
    assert r["result"] == {"set": True, "hint": "pet2", "recovery": True, "pendingEmail": "", "resetDate": 1900000000}, r
    r, _ = e.req("password.set", old="secret", new="s2", hint="", email="me@example.com")  # the e-mail waits for its code
    assert r["result"]["pendingEmail"] == "n***@example.com" and r["result"]["hint"] == "", r
    bad(e.req("password.code", code="00000")[0], "bad_code", "the code was not accepted")  # the state still holds the pending e-mail
    r, _ = e.req("password.code", code="12345")
    assert r["result"]["pendingEmail"] == "" and r["result"]["recovery"] is True, r
    r, _ = e.req("password.email", password="s2", email="x@example.com")
    assert r["result"]["pendingEmail"] == "r***@example.com", r
    r, _ = e.req("password.resend")
    assert r["result"]["pendingEmail"] == "s***@example.com", r
    fail(e, "checkRecoveryEmailAddressCode", 400, "CODE_INVALID")
    bad(e.req("password.code", code="1")[0], "bad_code", "400 CODE_INVALID")
    fail(e, "checkRecoveryEmailAddressCode", 500, "CODE_CHECK_FAILED")
    bad(e.req("password.code", code="1")[0], "td", "500 CODE_CHECK_FAILED")
    r, _ = e.req("password.code", code="12345")
    assert r["result"]["pendingEmail"] == "", r
    # TDLib's words and the codes they become
    for call, fields in (("password.set", {"old": "o", "new": "n"}), ("password.email", {"password": "p", "email": "a@b.c"}), ("password.off", {"old": "o"})):
        req = {"password.set": "setPassword", "password.email": "setRecoveryEmailAddress", "password.off": "setPassword"}[call]
        for message, code, text in (("PASSWORD_HASH_INVALID", "bad_password", "400 PASSWORD_HASH_INVALID"), ("EMAIL_INVALID", "bad_email", "400 EMAIL_INVALID"),
                                    ("EMAIL_NOT_ALLOWED", "bad_email", "400 EMAIL_NOT_ALLOWED"), ("CODE_INVALID", "bad_code", "400 CODE_INVALID"),
                                    ("EMAIL_VERIFY_EXPIRED", "bad_code", "400 EMAIL_VERIFY_EXPIRED"), ("EMAIL_HASH_EXPIRED", "bad_code", "400 EMAIL_HASH_EXPIRED"),
                                    ("PASSWORD_TOO_FRESH_86400", "too_fresh", "86400"), ("SESSION_TOO_FRESH_3600_x", "too_fresh", "3600"),
                                    ("PASSWORD_TOO_FRESH_", "too_fresh", "PASSWORD_TOO_FRESH_"), ("FLOOD_WAIT_5", "td", "400 FLOOD_WAIT_5")):
            fail(e, req, 400, message)
            r = bad(e.req(call, **fields)[0], code)
            assert r["error"]["message"] == text, (call, message, r)
    r, _ = e.req("password.off", old="s2")
    assert r["result"]["set"] is False and r["result"]["recovery"] is False, r
    fail(e, "resendRecoveryEmailAddressCode", 400, "EMAIL_HASH_EXPIRED")
    bad(e.req("password.resend")[0], "bad_code", "400 EMAIL_HASH_EXPIRED")

    # ---- autodelete.set, account.ttl, topchats.set
    for secs in (0, 86400, 604800, 2678400):
        assert OK(e.req("autodelete.set", secs=secs)[0]), secs
    for f in ({}, {"secs": "86400"}, {"secs": 1}, {"secs": 3600}, {"secs": 86400.5}, {"secs": -1}, {"secs": True}):
        bad(e.req("autodelete.set", **f)[0], "bad_request", "need the field secs, one of 0, 86400, 604800, 2678400")
    fail(e, "setDefaultMessageAutoDeleteTime", 400, "AUTODELETE_FAILED")
    bad(e.req("autodelete.set", secs=0)[0], "td", "AUTODELETE_FAILED")
    for days in (30, 90, 180, 365, 548, 730):
        assert OK(e.req("account.ttl", days=days)[0]), days
    for f in ({}, {"days": "30"}, {"days": 31}, {"days": 0}, {"days": 365.5}):
        bad(e.req("account.ttl", **f)[0], "bad_request", "need the field days, one of 30, 90, 180, 365, 548, 730")
    fail(e, "setAccountTtl", 400, "TTL_FAILED")
    bad(e.req("account.ttl", days=30)[0], "td", "TTL_FAILED")
    for on in (False, True):
        assert OK(e.req("topchats.set", on=on)[0]), on
    for f in ({}, {"on": "true"}, {"on": 1}, {"on": None}):
        bad(e.req("topchats.set", **f)[0], "bad_request", "need the field on")
    r, _ = e.req("privacy.get")
    assert r["result"]["autoDelete"] == 2678400 and r["result"]["ttlDays"] == 730, r

    # ---- blocked.list: 50 a call, the photos of the users come after the reply
    r, evs = e.req("blocked.list")
    assert OK(r) and r["result"]["total"] == 75 and len(r["result"]["people"]) == 49, r  # the hole in the fake's list is left out
    evs += e.events(0.5)
    assert {x["jid"] for x in evs if x.get("ev") == "photo"} == {"6001", "6005"}, evs
    first = r["result"]["people"]
    assert first[0] == {"jid": "6002", "name": "bob Bell", "kind": "user"}, first[0]
    assert first[1] == {"jid": "-1000000006200", "name": "Supergroup", "kind": "chat"}, first[1]
    assert first[6] == {"jid": "-1000000006998", "name": "", "kind": "chat"}, first[6]
    assert first[7] == {"jid": "6999", "name": "", "kind": "user"}, first[7]
    r, evs = e.req("blocked.list", offset=0)  # the photos are here now
    assert {p["jid"]: p.get("photo") for p in r["result"]["people"]}["6001"] == "/files/photo6101.jpg", r
    r, _ = e.req("blocked.list", offset=50)
    assert len(r["result"]["people"]) == 25 and r["result"]["total"] == 75, r
    for offset in (75, 1000):
        r, _ = e.req("blocked.list", offset=offset)
        assert r["result"] == {"total": 75, "people": []}, r
    for offset in (-1, "5", 1.5, True):
        bad(e.req("blocked.list", offset=offset)[0], "bad_request", "offset is a whole number")
    fail(e, "getBlockedMessageSenders", 500, "BLOCKED_FAILED")
    bad(e.req("blocked.list")[0], "td", "BLOCKED_FAILED")

    # ---- blocked.set
    for f in ({"jid": "6003", "block": True}, {"jid": "6003", "block": False}, {"jid": "6003", "block": True, "kind": "user"},
              {"jid": "-1000000006200", "block": True, "kind": "chat"}, {"jid": "-1000000006200", "block": False, "kind": "chat"},
              {"jid": "6200", "block": True, "kind": "chat"}):
        assert OK(e.req("blocked.set", **f)[0]), f
    for f in ({}, {"block": True}, {"jid": "6003"}, {"jid": 6003, "block": True}, {"jid": "x", "block": True}, {"jid": "0", "block": True},
              {"jid": "6003", "block": "yes"}, {"jid": "6003", "block": True, "kind": 5}, {"jid": "6003", "block": True, "kind": "group"},
              {"jid": "-6003", "block": True}, {"jid": "-6003", "block": True, "kind": "user"}):
        bad(e.req("blocked.set", **f)[0], "bad_request", "need the fields jid")
    fc(e, "people", "pfail setMessageSenderBlockList 1 400 BLOCK_FAILED")
    bad(e.req("blocked.set", jid="6003", block=True)[0], "td", "BLOCK_FAILED")

    # ---- websites
    r, _ = e.req("websites.list")
    assert r["result"]["websites"] == [
        {"id": "5001", "domain": "example.org", "bot": "Botty", "browser": "Chrome", "platform": "macOS", "ip": "1.2.3.4", "location": "Rome, Italy",
         "login": 1700000000, "active": 1700000100},
        {"id": "90071992547409930", "domain": "other.net", "bot": "", "browser": "Firefox", "platform": "Linux", "ip": "::1", "location": "",
         "login": 1700000200, "active": 1700000300},
        {"id": "5003", "domain": "third.io", "bot": "", "browser": "", "platform": "", "ip": "", "location": "", "login": 0, "active": 0}], r
    assert OK(e.req("websites.disconnect", id="5001", all=False)[0])
    bad(e.req("websites.disconnect", id="5001")[0], "td", "WEBSITE_NOT_FOUND")  # gone already
    r, _ = e.req("websites.list")
    assert [w["id"] for w in r["result"]["websites"]] == ["90071992547409930", "5003"], r
    for f in ({}, {"all": False}, {"all": "yes"}, {"all": 1}, {"id": 5}, {"id": "x"}, {"id": "", "all": False}):
        bad(e.req("websites.disconnect", **f)[0], "bad_request")
    fail(e, "disconnectWebsite", 500, "SITE_FAILED")
    bad(e.req("websites.disconnect", id="5003")[0], "td", "SITE_FAILED")
    assert OK(e.req("websites.disconnect", all=True)[0])
    r, _ = e.req("websites.list")
    assert r["result"] == {"websites": []}, r
    fail(e, "disconnectAllWebsites", 500, "ALL_FAILED")
    bad(e.req("websites.disconnect", all=True)[0], "td", "ALL_FAILED")
    fail(e, "getConnectedWebsites", 500, "SITES_FAILED")
    bad(e.req("websites.list")[0], "td", "SITES_FAILED")

    # ---- payments.clear: both are sent, the first error answers
    assert OK(e.req("payments.clear")[0])
    fail(e, "deleteSavedCredentials", 400, "CARDS_FAILED")
    bad(e.req("payments.clear")[0], "td", "CARDS_FAILED")
    fail(e, "deleteSavedOrderInfo", 400, "SHIPPING_FAILED")
    fail(e, "deleteSavedCredentials", 400, "CARDS_FAILED")
    bad(e.req("payments.clear")[0], "td", "SHIPPING_FAILED")

    # ---- contacts.clearImported, contacts.book
    assert OK(e.req("contacts.clearImported")[0])
    r, _ = e.req("privacy.get")
    assert r["result"]["imported"] == 0, r
    fail(e, "clearImportedContacts", 500, "CLEAR_FAILED")
    bad(e.req("contacts.clearImported")[0], "td", "CLEAR_FAILED")
    r, _ = e.req("contacts.book", entries=[{"number": "+39 333 123-4567", "name": "Mario Rossi"}, {"number": "(999) 000", "name": "  Solo  "},
                                         {"number": "44 20 7946 0958", "name": "Ann  de Winter "}])
    assert r["result"] == {"imported": 2}, r
    r, _ = e.req("contacts.book", entries=[])
    assert r["result"] == {"imported": 0}, r
    for f in ({}, {"entries": "x"}, {"entries": [5]}, {"entries": [{"name": "A"}]}, {"entries": [{"number": "1"}]}, {"entries": [{"number": 1, "name": "A"}]},
              {"entries": [{"number": "abc", "name": "A"}]}, {"entries": [{"number": "1", "name": "  "}]}, {"entries": [{"number": "1", "name": "A"}, 7]}):
        bad(e.req("contacts.book", **f)[0], "bad_request")
    fail(e, "changeImportedContacts", 429, "FLOOD_WAIT_3")
    bad(e.req("contacts.book", entries=[{"number": "1", "name": "A"}])[0], "td", "FLOOD_WAIT_3")

    # ---- sessions: this device first, then by the last use (ties as they came)
    r, _ = e.req("sessions.list")
    ids = [s["id"] for s in r["result"]["sessions"]]
    assert ids == ["1002", "1004", "1001", "1003"], ids
    s = r["result"]["sessions"][1]
    assert s == {"id": "1004", "current": False, "app": "Unknown app", "version": "", "official": False, "device": "", "platform": "", "system": "",
                 "ip": "8.8.8.8", "location": "", "active": 1700000900, "login": 1700000800, "unconfirmed": True, "passwordPending": True}, s
    assert r["result"]["sessions"][0]["current"] is True and r["result"]["sessions"][2]["official"] is True, r
    assert OK(e.req("sessions.terminate", id="1001")[0])
    bad(e.req("sessions.terminate", id="1001")[0], "td", "SESSION_ID_INVALID")
    bad(e.req("sessions.terminate", id="1002")[0], "td", "SESSION_ID_INVALID")  # this device is not one to terminate
    for f in ({}, {"id": 1001}, {"id": "x"}, {"id": ""}):
        bad(e.req("sessions.terminate", **f)[0], "bad_request", "need the field id")
    r, _ = e.req("sessions.confirmQr", link="tg://login?token=abc")
    assert r["result"]["id"] == "1005" and r["result"]["app"] == "Tengram Desktop" and r["result"]["current"] is False, r
    for f in ({}, {"link": 5}, {"link": ""}, {"link": "tg://login?token"}, {"link": "https://example.org/?token=abc"}, {"link": " tg://login?token=abc"}):
        bad(e.req("sessions.confirmQr", **f)[0], "bad_request", "need the field link")
    bad(e.req("sessions.confirmQr", link="tg://login?token=expired")[0], "td", "AUTH_TOKEN_EXPIRED")
    r, _ = e.req("sessions.list")
    assert [s["id"] for s in r["result"]["sessions"]] == ["1002", "1005", "1004", "1003"], r
    assert OK(e.req("sessions.terminateOthers")[0])
    r, _ = e.req("sessions.list")
    assert [s["id"] for s in r["result"]["sessions"]] == ["1002"], r
    fail(e, "terminateAllOtherSessions", 500, "OTHERS_FAILED")
    bad(e.req("sessions.terminateOthers")[0], "td", "OTHERS_FAILED")
    fail(e, "terminateSession", 500, "TERMINATE_FAILED")
    bad(e.req("sessions.terminate", id="1002")[0], "td", "TERMINATE_FAILED")
    fail(e, "confirmQrCodeAuthentication", 500, "QR_FAILED")
    bad(e.req("sessions.confirmQr", link="tg://login?token=abc")[0], "td", "QR_FAILED")
    fail(e, "getActiveSessions", 500, "LIST_FAILED")
    bad(e.req("sessions.list")[0], "td", "LIST_FAILED")
    e.events(0.3)
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

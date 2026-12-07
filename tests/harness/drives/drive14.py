"""Routing of every request name in docs/protocol.md (new: the 17 November drives predate most of them). After a login, each name is sent
twice, with no fields and with {"chat": "1"}; the transcript records the answer (almost always bad_request, a TDLib error of the fake, or
not_found), the events that follow, and what each did to the fake TDLib. It says no more than "this command still reaches its handler and
still answers so": a refactor of engine/ that loses a handler or reorders the dispatch changes it. The names are written here, not read
from the document, so that a change to the document does not change the drive. location.get is left out too (it waits 30 s for a position the fake BPS never gives), as are call.* and calls.list: calls.cpp is not built
on the host (phone_stubs.cpp), and link.logout is drive.py's."""
from harness import *

NAMES = """account.ttl autodelete.set blocked.list blocked.set channel.discuss channel.info channel.unfollow chat.clear chat.close
chat.delete chat.export chat.find chat.history chat.mention chat.newer chat.open chat.pinOrder chat.pins chat.read chat.readAll
chat.reaction chat.set chat.ttl chat.typing contact.block contact.info contacts.book contacts.clearImported
contacts.list draft.get draft.set group.create group.info group.join group.participants invite.accept invite.info link.code
link.email link.emailCode link.open link.password link.phone link.qr link.register link.resend location.active location.alert
location.extend location.last location.live location.search location.send location.stop map.get media.album
media.cancel media.get media.send msg.delete msg.edit msg.forward msg.react msg.reactions msg.send msg.thread
msg.translate network.get network.reset password.code password.email password.off password.resend password.set payments.clear
poll.create poll.vote prefs.set privacy.get privacy.set profile.get profile.set search.chats search.messages search.recentAdd
search.recentClear secret.start senders.get sessions.confirmQr sessions.list sessions.terminate sessions.terminateOthers
sticker.fave sticker.send stickers.file stickers.get stickers.sets storage.clear storage.get topchats.set topics.list ui.state
voice.cancel voice.play voice.send voice.start websites.disconnect websites.list""".split()

DATA = data_dir("data")
e = Eng("1", DATA, ready=True)
try:
    e.events(0.8)
    for name in NAMES:
        for fields in ({}, {"chat": "1"}):
            r, evs = e.req(name, **fields)
            evs += e.events(0.12)
            code = r.get("error", {}).get("code", "ok") if isinstance(r, dict) else r
            print("%-26s %-18s %s" % (name, json.dumps(fields), code))
    e.stop()
    print("ALL OK")
finally:
    e.stop(check=False)

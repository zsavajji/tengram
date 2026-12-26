# Tengram: handoff, 2026-11-17 (evening)

**The latest state is the first block of §7 (2026-12-26).** The dated sections below are history.

For whoever picks this up next. It says what exists, what is proven on the phone and what only compiles,
how to build, install and test, what the user has decided, and where to resume. Details live in:

- `NOTES.md` — the plan and every measurement and finding, in the order they happened.
- `docs/protocol.md` — the contract between the engine and the UI. It changes with the code.
- `docs/ui-fork.md` — HyperBerry's UI survey, the traps of each change; **§8b lists what to test on the phone.**
- `docs/headless-cap.md` — the engine's memory cap, and the fix in `../rlimit-patch`.

## 1. What this is

A Telegram client for BlackBerry 10, in two processes:

- **`tengramd`, the engine** (`engine/`, C++20, clang through the user's `bb10-cxx20` toolchain): the only
  process that talks to Telegram, through TDLib (stock, pinned). It keeps an encrypted `chats.db` current
  and serves the UI over a loopback socket. Packaged, it is the app's headless service.
- **`tengram`, the UI** (`app/`, Cascades, Qt 4.8, QML and C++98, built with qcc): a fork of the user's
  WhatsApp client HyperBerry (`../hyperberry`). It reads `chats.db` and sends commands.

**Why it exists:** the other TDLib clients on BB10 drain the battery and their UI is slow. Battery and speed
come first; everything is measured on the phone.

## 2. Working with this user

From the user during the work, and from `~/.claude/CLAUDE.md`. Not optional.

- **Delegation:** the main model plans and verifies; sub-agents carry out a decided plan (`sonnet` for new code
  from a detailed brief). Up to 2 at once is allowed (2026-11-17). Never delegate debugging or design.
  Review every diff; the sub-agents' code needed fixes in review every time this session.
- **Surveys** (HyperBerry, meegram2, other repos) are done by the main model, by hand, pitfalls in focus.
- **Migrate as much of HyperBerry as possible;** change what Telegram or the engine forces. **The Telegram
  way wins** where HyperBerry follows WhatsApp (channels in the main list; a chat opens at its first unread).
- **One commit per step,** well separated, with what was verified and what only compiles. Nothing is pushed
  (no remote).
- **Report plainly:** verified on the phone, only compiles, failed. The user checks claims against the phone.
- **When told "stop and report", stop.**
- **Every user is rooted** (the user: "there is no 'without root' user"): root-side fixes are product routes.
  Don't spend effort on no-root alternatives.
- **The test phone is a BlackBerry Classic** (Q20, SQC100-1, OS 10.3.3.3216), not a Q10 as older notes say;
  the user has both. **Never hardcode the device:** read it (BPS `deviceinfo`, as `engine/link.cpp` does).
- **Rule zero of HyperBerry's code:** never remove a workaround the phone proved.
  `../hyperberry/docs/plan/pitfalls.md` is required reading before touching `app/`.
- **`-O2`, LTO, OpenSSL with ARM assembly** is the build.

## 3. The phone: what is allowed

Host `bb10rootx` in `~/.ssh/config`, **USB only** (169.254.0.1), a root shell.

- **Allowed without asking:** copy and run test binaries under `/root/tengram` (`scripts/push.sh`); read
  anything (logs, `pidin`, files).
- **Ask in the moment** before: installing a `.bar` or an addon; any change outside `/root/tengram` (OS state,
  `/var`, authman, PPS). The user approved each such step this session one at a time; approval doesn't carry
  over. **One of them broke every app launch until a reboot** (restarting authman, `../rlimit-patch`
  research): check how a system process's clients behave before touching it.
- **Never run `tengramd` as the service from the root shell** (a stray Hub account). With no `--data` it *is*
  the service now (below), so a test run always passes `--data`.
- **Never `link.logout`** a session the user needs. **Tests on the real account stay in Saved Messages.**
- **Telega** (the user's current Telegram app) may be running; leave it alone.
- **A new file runs only after `/proc/boot/pathtrust !<path>`;** a refused file stays refused even on the same
  inode. `scripts/push.sh` handles it.
- **The phone's shell lacks `head`, `tr`, `uniq`, `diff`, `printf`, `rmdir`, `sqlite3`, `grep -A/-B`:** filter on
  the Mac (`ssh … 'cat f' > local`).
- **The Telegram API id and hash are in no file.** Ask the user; pass them on the command line only
  (`TG_API_ID=… TG_API_HASH=… scripts/build-app.sh`), or from `.tg-keys` at the repo's root (gitignored, written at the
  user's ask, 2026-11-17), which `build-app.sh` reads. Never put them in a tracked file, notes or memory.

**On the phone now:**
- **Tengram is installed** (`com.zsavajji.tengram.testRel_jji_tengram30796029`), logged in by QR to the
  user's real account (listed as "BlackBerry Classic"). Sandbox data:
  `/accounts/1000/appdata/com.zsavajji.tengram.testRel_jji_tengram30796029/data/` — `logs/tengramd.log` (the
  engine), `logs/ui.log` (the UI), `chats.db`, `db.key`, `db/`, `files/`, `engine.json`, `hub.json`.
- **`/root/tengram` does not exist:** the old test session, binaries and logs were deleted at the user's request
  (they end that session from Telega's Devices list). `scripts/push.sh` makes the folder again when needed.
- **The `headless-mem` addon** (`../rlimit-patch`) is installed in `/var/addons`; authman's
  `_sys_headless_xlarge` is patched to 128 MiB in memory since the 11:22 boot. Authman also still holds a
  harmless `hmem` prefix from a failed experiment, until the next reboot.
- **Installed: Tengram 1.1.0.237** on the Passport that was on USB (2026-12-12; it was 0.1.0.14 when this section was written). The `headless-mem` addon is installed (by
  the app, 0.1.0.7) and authman is patched since 13:40 (boot 13:34).

## 4. Build and install

Everything builds in Docker (OrbStack) from the Mac.

| What | Command | Notes |
|---|---|---|
| TDLib, OpenSSL, zlib | `scripts/build-deps.sh` | Image `tengram-build` (`docker/Dockerfile`, base `bb10-cxx20:19.1.7-6-build`). TDLib `efc8bd09…` (tdlib/td, 1.8.72 and fixes), patches `patches/td/` 0001–0006, `patches/openssl/`. About 12 min, stamped. |
| The engine | `engine/build.sh` | `build/tengramd` (37 MB, static), `build/dbq`. With `TG_API_ID`/`TG_API_HASH` in the environment they are compiled in (`-D`). |
| The UI | `scripts/build-ui.sh` | Fetches, `lupdate` parse, `qmake`+`make` in `yamsergey/bb10-ndk:0.6` → `build/ui/app/libtengram.so`. Agents built in `build/ui-b` (the same `make`) to avoid clashing. |
| **The package** | `TG_API_ID=… TG_API_HASH=… scripts/build-app.sh` | Engine + UI + `build/tengram.bar`, unsigned, next build id. Prints `Package-Version`. |
| The memory-cap addon | `../rlimit-patch/build.sh` | `build/headless-mem.zip`; see that repo's README. |

**Installing a `.bar`** (ask first): HyperBerry's root route —
```sh
scp build/tengram.bar bb10rootx:/var/rootdata/tgN.bar
ssh bb10rootx 'chmod 644 /var/rootdata/tgN.bar; J=/pps/system/installer/upd/current/job.tgN.bar;
  (umask 000; touch $J; chmod 666 $J); echo "action::install" >> $J;
  echo "package_location::/var/rootdata/tgN.bar" >> $J; echo "extras::" >> $J;
  i=0; while [ $i -lt 60 ]; do grep -q "result::" $J && break; sleep 2; i=$((i+1)); done;
  grep -E "result::|actual_version::" $J; rm -f /var/rootdata/tgN.bar $J'
```
An install closes the app and its engine; the user reopens it. An addon installs with
`/var/rootdata/installer <zip>` (its log: `/var/log/installer.log`).

**Traps of this Mac:** it sleeps (start `caffeinate -i -m -s -t <s>` before long stretches); OrbStack can hang
after sleep (`orbctl stop`, 100 s, `orbctl start`); Docker may read a just-edited file at its old size (run
again); the editor's red C++ errors are noise (no SDK on the Mac). `../bb10-cxx20` is the user's; don't change it.

## 5. Test

- **The installed app** (the main way now): open it on the phone, then read its logs over SSH (paths above).
  `slog2info` has the UI's and the navigator's lines (`grep -i tengram`). The engine logs its start line
  (`start: service … ignored: [invoke://localhost]` — the navigator's argument), its memory limits
  (`rlimit DATA: soft …`), and `out of memory` before a `bad_alloc`.
- **A test engine under `/root`** (no Hub, no UI): `E=$(scripts/push.sh build/tengramd)`;
  `ssh bb10rootx "cd /root/tengram && TG_API_ID=… TG_API_HASH=… $E --data data >engine.log 2>&1 </dev/null &"`;
  `tests/engine_smoke.py`, `tests/engine_client.py <cmd> '<json>' --listen 10`. It needs its own login. **Don't
  run it beside the app on the same session.**
- **The engine's regression harness** (`tests/harness/run.sh`, on the Mac, no phone): builds the engine against a
  scripted fake of TDLib's `ClientManager` and runs 32 drives over the socket, `HARNESS_JOBS` (6) at a time; each asserts and leaves a transcript
  (requests, replies, events, the TDLib requests sent, Hub calls, every `chats.db` table) compared with
  `tests/harness/golden/`. `calls.cpp`, `bb10.cpp`, `hub_qnx.cpp` and `https.cpp` are stubbed. About two minutes (it was seven with the drives one after another).
  `tests/harness/README.md` says how to record and how to build TDLib's host libraries.
- **The UI's host tests** (`tests/ui/run.sh`, a Qt 5 container): 19 tests of the headers and classes that need no
  Cascades (`Markup.h`, `BigEmoji.h`, `Albums`, `Polls`, `Pins`, `colors.h`, `sizes.h`, …).
- **`tests/layers.py`**: fails when a folder of `app/src` includes a header of a folder above it (the order is in the
  script: core, media, video, stickers, settings, storage, account, chat, cards, chatlist, people, location, calls).

## 6. What happened today (2026-11-17), in commit order

All compile; **only the login, the chat list's first draw and the service start were seen on the phone.**

| Commit | What |
|---|---|
| `809fe98` | Login pages for Telegram's states (code by `codeType`, password + hint, flood wait). TDLib takes no phone number or new QR while a QR waits: from the QR, "Link with phone number" logs out first. |
| `b954fe0`, `1a2c5ea` | History paging against `chat.open`/`chat.history` (verified floor, `rowid` → message id, oldest day's header held back); the chat list does nothing out of front and patches rows that keep their place. |
| `07931ec`, `91ac018` | A gap below the newest page is bridged (up to 3 × 100) or dropped; meegram2's lessons on TDLib history (`docs/ui-fork.md` §3.6). |
| `5b41598`, `52c5ca3`, `e3e78a2` | **A chat opens at its first unread message** (the user's ask), an "Unread messages" divider; reading follows what is shown (`chat.read upto`); a *window* of history for long-unread chats (`chat.newer`), joined to the live end by paging down; search and pin jumps leave the window. Engine: `chats.read_inbox` (schema 3, migrated in place), `chat.open limit`, `chat.newer`, `chat.read upto`. |
| `dbfe2d5`, `ab3a13b` | **Packaging:** `scripts/build-app.sh`, API keys compiled in, device read from BPS. The service takes `HOME` and logs to `logs/tengramd.log`; test runs use `--data`. |
| `7a89b22` … `7c8297b` | The 30 MiB headless cap: found, raised to 128 MiB, moved to `../rlimit-patch`. |
| `facdf11`, `efe1a3d`, `08dd382`, `0a2b194` | **The in-app memory patch** (§7 item 0): engine `memMB` in the link body; a one-button dialog installs the addon through `__root` + `tg-install-patcher`; the login page asks Telegram for nothing under 128 MB; "Close Tengram" ends both processes (the navigator's per-app cache); the dialog in the user's words. |
| `566876e` | **The chat list stays across engine restarts:** `linking` (what the engine says while TDLib opens) keeps the known link state instead of swapping to the linking page's "Starting…"; the chat list's title bar shows "Connecting…" and a spinner instead. |

**Seen on the phone (0.1.0.3/0.1.0.4):** the service starts and registers the Hub account; QR login works
(scanned from Telega); the first full sync loaded 467 chats in 12.9 s once it fit in memory; the chat list
drew. Under the 30 MiB cap the engine died with `bad_alloc` at every start while TDLib reloaded the installed
sticker sets; with the patched 128 MiB it ran through. **0.1.0.7:** the in-app patch flow end to end on a clean
boot (§7 item 0). **0.1.0.8:** the chat list stays across engine restarts, with the title bar's spinner: confirmed by
the user.

## 6b. The evening (2026-11-17): the UI plan restarted, 0.1.0.9 to 0.1.0.14

The user tests in rounds: **batch several features into one package**, then one test round (the user's ask).

| Commit | What | State |
|---|---|---|
| `428bd38` | Engine `profile.get`/`profile.set` (name split at the first space, bio ≤ 70), `media.send` (kind by extension; caption on photos and videos only; `thumb` ignored) | phone: works |
| `59f157f`, `5ea1875` | Settings: Background delivery (auto, instant, every 5 min = `prefs.set mode`); Settings split into pages as meegram2's (Account = ProfilePage with Log out, Appearance, Chats, Notifications, Data and storage) | phone: works |
| `238b443` | Saved Messages in the chat list's menu (chat id = our user id); the engine names that row "Saved Messages" | phone: works |
| `0625348` | Engine: `contact.info`, `channel.info`, `group.info` (≤ 200 members + `count`), `contacts.list`, `chat.clear`, `chat.delete`, `channel.unfollow`, the `photo` event; the UI no longer sends `contacts.book` | phone: info pages and New chat work; clear/delete not tried |
| `ab61b78` | Sharp photo/video bubbles: `media.get {preview: true}` (photo size ≥ 400 px short side; video JPEG thumbnail), asked as rows are read, priority 8 | phone: works |
| `dc2c9df` | Group senders as Telegram's: square picture (chat list tile size) beside the newest message of a run, name on the oldest, Telegram's 7 colours from the user's accent, admin tags (engine `senders.get`, `updateAccentColors`) | phone: works; a run's picture moving to a new message untested |
| `6a0bddc`, `85e3d2d` | **First unread at the top.** `scrollToItem` in the bottom-to-top list lands by estimated heights (photos far taller). Now: the rows older than the divider are held back (`MessageModel::m_holdOlder`), the scroll is aimed 3× over 450 ms, the list is nudged 4 px off its top edge (a list exactly at an edge keeps it in view when rows are appended there), then `releaseOlder()` appends them | phone: works (0.1.0.13) |
| `e565934` | Contact page: groups in common show their pictures (from the chat list) | not seen |
| `f0e3832` | A chat opened with only its last message cached loads its history: a list too short to scroll never neared its top (`fillShort`) | not seen |
| `de536ae` | Black screen: a second tap on the chat's back arrow during the slide popped the chat list (the root) too; the arrow now pops only while its page is on top. Same fix in HyperBerry, `bad0440` (not built) | not seen |

**Not seen yet on the phone (test with 0.1.0.14):** a chat found through search loads its older messages; groups in common
show pictures; a double tap on a chat's back arrow stays on the chat list; a group sender's picture moves down to their new
message; Clear chat and Delete chat (on a throwaway chat).

## 6c. Late evening (2026-11-17): media, topics, pins, HyperBerry's ports (0.1.0.15 to 0.1.0.17: tested, all ok)

Found on the phone first: `voice.play`/`voice.start` answered `unknown_cmd`; no video ever reached mm-renderer (the
23 MB download finished after the user had left the chat, with only a spinner to show); every missed swipe to reply was
a touch **cancel** 270–720 px out (the list takes the touch once a long swipe drifts), not a short release.

| What | Where | State |
|---|---|---|
| Swipe to reply: a cancel past the 36 px mark replies too (also HyperBerry `fa4b190`) | `MessageCardActions.cpp` | builds |
| **Voice notes:** libopus 1.6.1 in `build-deps.sh`; `voice.play` (OGG → `data/cache/voice/*.wav`, marks theirs played), `voice.start` ("recording" every 4 s until send/cancel, 30 min cap), `voice.send` (WAV → OGG Opus, 20 kbps, waveform; encoded at send on the engine thread), `voice.cancel` | `engine/voice.cpp`, `opus_ogg.*` | `tests/voice_check` ok on the phone; never sent to a real chat |
| **Download progress** as meegram2's: spinner, then a ring (25 frames, `scripts/gen-ring.py`) with an × ; "1.2 MB / 23 MB"; a tap while downloading cancels (`media.progress` event ≤ 5/s, `media.cancel`, error `cancelled` without toast) | `requests.cpp`, `MediaOpener`, `MediaBubble` | builds |
| **To the newest:** a square opaque button, bottom right, when > 12 entries above the newest or in a history window | `ChatPage.qml` | builds |
| **HyperBerry ports:** Interface Normal/Compact (Appearance page), bar order Search/New chat/New group, emoji picker closes on send, menu letters R A V C E X D F, **Forward** (engine `msg.forward`), a quote's tap jumps to it, quieter strip and match tint, translations | many | builds |
| **Forum topics:** schema v4 (`messages.topic`, `chats.forum`, `topics` table; the migration empties `messages`, a cache TDLib refills), `topics.list`, `topics` event, `topic` on history/read/typing/send/voice; TopicsPage (chat-list rows, square tiles, Compact-aware, Mark all read), a topic opens ChatPage filtered to it | `engine/topics.cpp`, `TopicModel`, `TopicsPage.qml` | builds; no TDLib call exercised |
| **Pins:** `chat.pins` (TDLib's pinned filter, newest message first, no expiry); the menu asks it. The WhatsApp notice logic is gone (it never found anything in Tengram) | `requests.cpp`, `Pins`, `PinnedAction.qml` | builds |

**The user's round (2026-11-17, late):** voice, downloads (ring, cancel), gestures, forum topics, pins, the Hub's
inverted glyphs: all ok. Fixed after it: a video stretched to the screen (the viewer now takes the player's
`videoDimensions`, 0.1.0.16, ok); search in Send to / Forward to (0.1.0.16); Hub items said "Telegram / New message"
after an engine restart (the read-at-start pass ran before the chat names were in memory: now from chats.db), and
hub.json's `glyph` re-adds the account once for a new glyph (0.1.0.16); a channel's composer row has only the menu
(0.1.0.17, not yet seen).

**Later the same night (0.1.0.18 to 0.1.0.23, each installed at the user's go-ahead):** Send as file is a square
toggle ("As file") at the staged bar's right, for PNGs and the user's own JPEGs (`media.send`'s `file`; seen ok);
**Edit** in the staged bar opens the system picture editor card (`sys.pictureeditor.cardeditor`, `bb.action.EDIT`)
and restages what it saves: a copy comes back as reason `SaveDone` with a path, the original saved over as `save`
with `[{"uri": …}]` (both seen on the phone; works); **Settings → Devices** (`engine/sessions.cpp`, `Sessions`,
`DevicesPage.qml`, `QrScanPage.qml`): the sessions list and terminate work on the phone; Telegram refuses ending
sessions from a device signed in under ~24 h (406 FRESH_RESET_AUTHORISATION_FORBIDDEN, now said in words);
**Link desktop device** (camera + BarcodeDetector, `confirmQrCodeAuthentication`) is **not yet tried**.
`README.md` written (features as of 0.1.0.23).

**Tested with 0.1.0.15 (first launch migrates chats.db to v4: chats open empty for a moment and refill):** a voice note
plays, records, sends (the other side sees "recording…" throughout), a received one turns played; a big video and a
document show the ring and the size, a tap cancels, a finished video plays in the viewer; swipe to reply on long swipes;
the newest button; Normal/Compact; Forward; a forum: the topics list, order, marks, a topic's history and first unread,
send/voice/photo into a topic, another topic's message not shown, Mark all read; Pinned message in a chat and a topic.

Also in it: forwarding to a forum opens its topics and forwards into the one tapped; every string translated in the
ten languages (the split settings pages' strings moved to their own contexts, translations kept); the Hub glyphs
inverted, the plane cut out of a disc (the user; `scripts/gen-icon.py`).

**Loose ends:** Group info isn't in the TopicsPage's menu (it is inside a topic); the voice encode blocks the engine
about a second a minute of audio (unmeasured). **lupdate trap (fixed `7c95475`: the strings are marked with QT_TRANSLATE_NOOP now):** the C++ cards translate through
`Card::tr(kContext, …)`, which lupdate can't see: a plain `lupdate -pro` marks their 35 entries (MessageItem,
ChatRow, MediaBubble) obsolete and lrelease drops them. They were restored by hand; mark the strings with
`QT_TRANSLATE_NOOP` before the next lupdate.

## 7. Where to resume, in order

### Now (2026-12-26): Tengram's rows in the phone's Contacts, and the call ringtone; committed, not pushed

**State.** Both are in **1.2.2.272**, installed on the Classic at the user's word; the user, 2026-12-26: "works fine". 1.2.2.271 had the rows alone,
without the wait page. Two commits on `master`, rows first; nothing pushed.

**The release, 1.3.0** (the user, 2026-12-26: "bump to 1.3.0, prepare release"): the version, the README and the notes, `docs/changelog/1.3.0.md`
(local, the user edits them), are ready; they cover the four commits since 1.2.2. On the user's word: push master, then `scripts/release.sh`,
which builds, tags and publishes on GitHub and in the BAR Installer catalog.

**The call ringtone** (HyperBerry's 5283b96, asked by the user): Settings > Notifications > Call ringtone (`RingtonePage.qml`, prefs `ringtone`), and
the Hub item goes in once the tone plays, 1 s at most, without an alert while the app is on screen (`ring.cpp`, drive31; `ui.state` has `card`).
An app can't read the phone's own ringtone (an ACL; HyperBerry's service isn't in its groups either, so its "Phone's ringtone" is the stock
tone): the default here is called "Standard ringtone".

**Checked:** the harness (35 drives; drive30 and drive31 are new), the UI's host tests, Qt 4.8's QML parse, the changed sources through the phone's
compilers.

**Seen on the Classic with 1.2.2.271:** the rows show, and Tengram chat opens the chat; two minutes after a reboot, with the engine not up yet, the
lookup took 18 s and nothing said so. A lookup with the engine running takes 0.1 s, also for a number without its country code. So after
that build: RowWaitPage, 40 s in place of 15, and "contact.lookup: found after … ms" in the engine's log.

**The rows in Contacts.**
**What.** "Tengram voice call", "Tengram video call" and "Tengram chat" under a number in stock Contacts, through the root addon contact-rows
(`../contacts-patch`, its README is the format). HyperBerry's rows are on the Classic and checked there by the user (1.2.0.541).
- Engine, `engine/contact_rows.cpp`: the PPS object at every login (gone at the logout), `contact.lookup`, `contacts.rows`; see protocol.md.
- The list of numbers without rows exists only while "Sync contacts" is on: it comes from the import's own answer, so nothing more goes
  to Telegram. A number saved without its country code always keeps its rows. Numbers saved with `00` now go to Telegram without it.
- UI: the target `com.zsavajji.tengram.contact`, `core/ContactRow.h` (only our own two lines are taken, never a contact file), and main.qml's
  `contactRequested`: a tap is dropped after 40 s or by Back on RowWaitPage, as TDLib keeps a question until there is network and the call would ring by itself.
- The addon is in the package and offered if missing, as HyperBerry's 08abadd: once at the first New chat, then in Data and storage.

**Not taken from HyperBerry:** its entry in Contacts' Share menu for a contact file.

**To test:** a tap on each row, with the app closed and open; a number saved without its country code; somebody not on Telegram, with Sync
contacts on (no rows) and off (a toast); no network. `ui.log` has "contact row:", the engine's log "contact rows:".

### Before (2026-12-24): HyperBerry 1.2.0's call patches, Message info and the camera patch are ported; merged into master, ready for the 1.2.2 release

**State.** Two commits, 1.2.1.259 (next block) and this port, on `ui-performance` and fast-forwarded into `master`; nothing pushed
or tagged. Built as **1.2.2.261** (the user: "build this as 1.2.2") and installed on the Classic at the user's word on 2026-12-24, over 1.2.1.260. That phone has
the camera-log addon already, so the app doesn't offer it there.

**Ported** (HyperBerry's commit):
- The peer's picture on the Passport: its decoder says colour format 0x27 (e4d661b). Tengram dropped those frames too.
- Call sound: silence instead of running dry (`CallPlayout.h`), a hung audio device opened again, both threads at priority 19,
  `TCP_NODELAY` on the media links, on the engine's side as well (973c298, d4289c4).
- Video: Automatic starts at 320x240 and 160 kbit/s, 30 fps above that size and 15 once the phone is busy, a keyframe a second at most.
- The call screen opens at the tap (`StartingCall.h`), built after the spare chat page; the Classic's Call and End keys (25680eb).
- A Hub item for every finished call (7cdbac9). TDLib's totals count missed calls: see protocol.md.
- Message info (5cc2dd3), I in the menu of a message of ours: `msg.info`, on ReactionsPage and Reactors.
- Ours, not HyperBerry's: once the phone was too busy for 30 fps, Automatic goes no higher than 640x480 for the rest of the call
  (`BusyStep`). Without it the first call went on to 1280x720 two seconds later. Built as **1.2.2.262**; not installed.
- `../camlog-patch` (34a1d08): offered once before the first video call, and in Settings > Data and storage > Calls.

**Not ported:** the voice encoder and packet patches (WhatsApp's codec and meowcaller; Tengram has tgcalls), the certificate store.

**Checked:** the harness (33 drives, drive29 is new, drive4's Hub lines recorded), the UI's host tests, Qt 4.8's QML parse, the
ten languages, and every changed source through the phone's compilers. On the Classic (1.2.2.261) the user:
"call tested, seems to work fine"; its log: one outgoing video call of 30 s, playback never dry, no frame refused, the Hub item written.

**The release:** on the user's word, push master, then `scripts/release.sh`; the notes are `docs/changelog/1.2.2.md` (local, the user
edits them) and cover 1.2.1, which was never released.

**Not seen on a phone yet:** 1.2.2.262's camera change; an incoming and a voice call; the peer's picture on the Passport; the Call key in a chat, End while calling, ringing and
talking; hanging up right after the tap; a missed call in the Hub and its menu; Message info in a private chat and a small group;
the camera patch (`[CAMLOG]` in `/var/log/installer.log`). `ui.log` has "call screen: built in", "call audio:" and "call video:".

### Before (2026-12-22, night): 1.2.1.259, on stock TDLib, is on the phone (committed 2026-12-24)

**State.** Branch `ui-performance`, HEAD `42cf8a2` (1.2.1.258). The working tree holds everything below, **uncommitted**
(75 changed files and three new ones: `app/assets/ReactionsPage.qml`, `app/src/people/Reactors.{h,cpp}`).
**1.2.1.259** was built from that tree and installed at the user's go-ahead on the phone on `bb10rootx`, which had
1.2.1.257. The commit waits for the user's word after a day of normal use.

**What is in it:**
- **TDLib:** stock tdlib/td `efc8bd090f` (1.8.72 and fixes, 2026-12-21) in place of TDLight `ccf8956` (1.8.68), whose
  fork had stopped there. `patches/td/0005` rebased (upstream fixed `Poll::unsubscribe`); the other five apply as they
  were. `disable_auto_download` was a TDLight-only option and is gone; `getForumTopics` has three new arguments.
- **Forwards name their author:** the row's `extra.fwdName`, "Forwarded from %1". Rows written before keep "Forwarded"
  until the engine writes them again.
- **Forward without the author:** "Show sender's name" on the Forward to page, on each time it opens; off sends
  `msg.forward` with `copy: true` (`send_copy`).
- **View reactions** (W) in a message's menu, where Telegram lists who reacted (`extra.reactors`): `msg.reactors`,
  `Reactors`, `ReactionsPage.qml`. A chip's tap still toggles ours. An open page does not follow new reactions, and a
  later page that fails leaves the rows it has.

**Checked:** the full harness on the merged tree: 32 drives ran; drive11, 14 and 22 differed only as expected, were
recorded, and pass. On the phone: the login and the data carried over; the user: "2 is ok" (the author's name), "3 is ok" (without
the author), "4 is ok" (View reactions). Screen off, one minute: 0.15 s of CPU (0.3 % of a core), so the poll patch
holds; no errors in the log.

**Next:**
1. The user tries messages, photos and a call ("5, will use tomorrow").
2. If all is well, ask, then commit (no Claude-Session line). `git diff` holds four separate things: TDLib, the author's
   name, the switch, View reactions.
3. Then ask before deleting: the phone's `/root/tengram/data-before-1.2.1.259`, the Mac's `build/old-tdlight-1.8.68`,
   and the merged worktree `.claude/worktrees/agent-a379f6927f2c6618f`.

**Going back to 1.8.68** needs that copy: the new TDLib starts a new key inside `td.binlog` at every open, which the old
one does not read (from the source, not tried). The copy, made with the engine stopped, has `db/`, `chats.db*`, `db.key`,
`hub.json`, the settings and the logs; `files/` and `cache/` were left out (media, still in place). It holds the login:
keep it on the phone. The old build: put `td`, `prefix`, `td-bb10`, `tdhost` and `harness-host` of
`build/old-tdlight-1.8.68` back in `third_party/`, `build/`, `build/`, `build/harness/` and `build/`, with `42cf8a2` checked out.

**Decided:** no further battery work (the user, on daytime batching with the screen off and 15-minute syncs at night: "no,
leave this out"). NEON: the compiler and OpenSSL already use it; AES-IGE decryption is serial, so there is nothing worth
doing.

**Learned:** the phone's shell also lacks `cmp` and `grep -a`: compare by hashing `ssh … cat` on the Mac. The Hub card's
process can be frozen (STOPPED) by the OS and then ignores SIGTERM; it only reads, and the installer ends it.

### Before (2026-12-12): what the user said of 1.1.0.238 and the Hub card are committed; see the State line for the package

**State.** `master` is clean, nothing pushed. The user tests on the Passport and sends findings as they come; the
blocks "The first round on the Passport" and "After 1.1.0.238" below list them and what is committed for each.
**1.2.0.249** (the user: "when done build and install") was built from `de7d9d7` and installed on the Classic on
2026-12-12 (read back from its manifest). 1.2.0.248 ("install", "also bump to 1.2.0") was `2f91cbd`; 1.1.0.247 was
`3da1744`.
**Releases** (the user: "adopt for this app the same release on barinstaller pattern adopted for ../hyperberry"):
`scripts/release.sh` and `scripts/barinstaller-publish.sh`, as HyperBerry's; run them only when the user asks for a
version's tag (`--dry-run` also sends the package to the catalog). Notes in `docs/changelog/<version>.md`, kept out of
git by `.git/info/exclude`. **1.2.0 is released** (the user, 2026-12-12: "commit, tag, push", then "go ahead"):
master and tag 1.2.0 (on `ad4b90f`) pushed; release.sh built 1.2.0.250, made the GitHub release
(github.com/zsavajji/tengram/releases/tag/1.2.0) and published it to the catalog, which lists it as 1.2.0.1 (it had
1.1.0.1), at barinstaller.online/download/Messengers/tengram-1.2.0.bar. The notes are the user's edit of mine. 1.1.0.245 ("install") was `1e5d0f5`. 1.1.0.244 ("install") was `241997a`. 1.1.0.243 ("install on classic, so i can also test the new layout on the smaller display") was
`f46ce4a`, the first package on the Classic with this session's work (it had 1.1.0.234). The Passport has **1.1.0.242** (the user: "install"), built from
`3373c5b`, without the ear fix of `f46ce4a` and without what 1.1.0.244 to 1.2.0.249 have: it has everything else in the blocks
below. 1.1.0.241 ("install") was `7bacbe3`. 1.1.0.240 ("build and install after it's done") was
`7c67913`. 1.1.0.239 ("build and install when
done with the card") was `b1b7db4`, the first with the Hub card. 1.1.0.238 ("install please") was `deff11a` plus the tree of
`07f90e5`. Build and install only on the user's word, each time. **1.1.0.237** was built from `65c33fa` and installed on 2026-12-12 at 12:31 (the
user: "install when done. so we can test all the open features"); the phone on USB was a **Passport** (SQW100-1, OS
10.3.3.3216), which had 1.1.0.233. Read back from `/apps/com.zsavajji.tengram.*/META-INF/MANIFEST.MF`. In it, and not yet
seen by the user on a phone:

| What | Commits | Where it is described |
|---|---|---|
| Bots: keyboards, commands, Start, inline mode, the "@" list | `c0165eb`, `d0e7eff`, `4996e39`, `e6c27d9` | `docs/next/bots-plan.md` |
| Chat folders, all parts (the user's answers: a tab strip; manage, chat row actions, shared folders, tags) | `a4468f8` engine, `b00fdd0` UI | `docs/protocol.md` "Chat folders", this block |
| Forum topic icons (the user: the emoji in the tile's place, no disc; without one a round disc with the letter, square in Square mode) | the same two | `docs/protocol.md`, forum topics, "The icon" |
| Shared media on the info pages (the user's answers: Media, Files, Links, Music, Voice; rows on the info page that open a page with tabs; a forum's page lists the whole group's) | `54dd218` engine, `af611da` UI | `docs/protocol.md` "`shared.list`, `shared.counts`" and `media.get`'s `save`, the block "Shared media" below |

`build/tengram.bar` on disk is that **1.1.0.237**.

**Next step: the user's test round** (the numbered list below, 1 to 17, and the bots' list in `docs/next/bots-plan.md`,
"Tests"). Each finding is a fix and a commit; the fixes wait for one package. "build" means `scripts/build-app.sh` (not
through a pipe; check `$?` and that the new `Package-Version` is above 237). A build is not an install: ask before
installing, unless the user has said to.

**The checks, and when to run which** (the user, 2026-12-12: "do not run each and every check for every rebuild, please
do just the things that actually change the behavior"): `tests/harness/run.sh` (32 drives, run 6 at a time since that
day: about 2 minutes; `run.sh driveN …` for some) for an engine change: the drives that cover what changed, the whole
run when shared engine code changed and once before a package with engine changes; `scripts/build-ui.sh` for UI C++ (a
package build runs it anyway); `tests/ui/run.sh` (20) when a file a host test uses changed; `python3 tests/layers.py`
when includes changed. Nothing of the engine's for a UI-only change, and no second run of what a sub-agent ran on the
same tree.

**The first start after the update** migrates `chats.db` to schema 13. The step deletes `chatlist_complete`, so the
engine loads the whole chat list once more, quietly (no `syncing`, no "Getting your chats" screen). Until that ends,
`chats.peer` and `people.contact` are not filled for every row and a folder that goes by contacts can be wrong.

**How folders work** (the one design decision): the engine keeps only the first page of the chat list loaded, so TDLib
can't say which folders hold a chat. Telegram's folders are mirrored into `folders` and `folder_chats`, and membership
is the SQL view `folder_members(folder, chat, pin)` in `engine/db.cpp`, a port of TDLib's `DialogFilter::need_dialog`
over the `chats` rows. If a folder on the phone shows the wrong chats, compare the view with that function in
`third_party/td` first; drive26 covers each branch against the fake only.

**Where the code is.**
- Engine: `folders.cpp` (the mirror, `folders_touch()`, `chat_list_of`), `folders_requests.cpp` (the `folder.*`
  requests), `folders_shared.cpp` (links, join, news), `topics_icons.cpp` (the emoji's still picture), `chats.cpp`
  (`peer`, `contact`, `people_unsure`: a person noted before our own id is known keeps the table's `contact`).
- UI, `app/src/chatlist/`: `Folders` (context property `folders`: `tabs`, `tagsOn`, `answer`), `FolderTabs`,
  `ChatListFolders` (the list's SQL per folder), `ChatRowTags.cpp`, `FolderCalls`, `FolderEditor`, `FolderLinks`,
  `ChatPicker`; the topic icon is in `TopicModel` and `ChatRowMenu.cpp`.
- QML: `FolderTabs.qml` and `FolderTab.qml` (the strip, in `ChatsPage.qml`), `FoldersPage`, `FolderEditPage`,
  `FolderDelete`, `FolderLinksPage`, `FolderJoinPage`, `PickChatsPage`, `FolderNewsLine`, the rows and the swatch.

**Traps met while writing it** (each one was a bug in review):
- A short-lived QML object must not connect to a signal of a long-lived C++ object. `ChatList` reads `folders.answer`
  through a property binding and `on…Changed`.
- `folders.tabs` changes at every unread count. `FolderTabs.qml` and `FoldersPage.qml` rebuild their rows only when the
  ids or their order change, else they update in place; a rebuild loses the trackpad's focus.
- A JS object in a `property variant` is a copy: set a member and it is lost. Replace the whole object
  (`ChatsPage.newsAsked`).
- Our own `updateUser` arrives before `link_me_id()` is known; without `people_unsure` our `contact` flipped at every
  start and sent a `folders` event.

**To test on the phone** (nothing below has run there; Premium limits, pin limits and the link calls were only checked
against the fake):
1. The update: the app opens to the chat list as before, and tengramd.log shows the list loading once more.
2. The strip appears once a folder exists; it scrolls sideways; the trackpad moves along it and keeps its place when a
   message arrives; counts, and a dimmed count when all unread chats are muted.
3. A tap on a tab lists the folder: the same chats as Telegram on another device, archived ones too, the folder's own
   pins on top.
4. A long press on a tab: Mark as read, Edit folder, Delete folder.
5. A chat's long press > Folders…: the tick list (`SystemListDialog`, multiple selection), ticks kept, add and remove;
   Pin, Unpin and Move inside a folder change that folder's pins only.
6. Settings > Chat folders (and the chat list's menu): Move up and down (now also drag, see the first round's block; All chats does not move), New
   folder, the recommended folders.
7. The edit page: name, kinds, included and excluded chats (`PickChatsPage`), Delete (added with
   `page.addAction`).
8. Shared folders: create a link, copy, change, delete; deleting a shared folder offers its chats to leave
   (`FolderDelete`, a Container kept in `attachedObjects`); a `t.me/addlist/…` link opens the join page; a shared
   folder's tab shows the line when chats were added to it.
9. (Tags and swatches: removed, Premium only.)
10. Share and forward pickers list every chat whatever tab is shown.
11. Topics: an emoji icon as a still picture in the tile's place, tinted in the text's colour where Telegram asks
    (`ImageView` filter colour, reset on a recycled row); a topic without one is a disc with its letter in Round, a
    square in Square.

**Shared media** (2026-12-12, after the folders; nothing of it has run on a phone or against real TDLib).
- How it works: the info page asks `shared.counts`; a tab's page asks `shared.list`, the engine writes the found messages'
  rows into `messages` (as `chat.pins` does; the chat page shows only rows from its verified floor up, so old rows don't
  appear in the chat) and names their ids, and the UI reads those rows.
- It is live (the user, 2026-12-12: "implement this"; **written after 1.1.0.237, so not in it**): a `msgs` event that names
  a message newer than the list's newest makes `SharedMedia` ask the tab's first page again 400 ms later and merge it
  (`SharedRows::withHead`); which tab a message belongs to stays Telegram's to say. A whole page of new ids with more
  behind it reloads the tab. The counts are asked again after an insert, a delete, and by the info page when the shared
  page is popped (`leaving()`); `SharedTabs` updates in place. Not live: a message that enters or leaves a tab by an edit
  (a link added to an old text) shows only when the tab is opened again.
- Engine: `shared.cpp` (the fake's side is `tests/harness/fake_shared.cpp`, the drive is drive28); `save_copy` in `data.cpp` (`media.get` with `save` saves every kind now: Downloads, Pictures >
  Tengram, Videos > Tengram). No test covers the copy: the folders are the phone's.
- UI: `app/src/chat/SharedMedia` (the model, made in a page's `attachedObjects`), `SharedRows` (a message's links, pure,
  tested); `SharedSection.qml` (what the three info pages embed; since 1.1.0.245 the group's page makes the rows in its own list; `compact` on the group's page was one line of tabs, since
  that page doesn't scroll), `SharedTabs.qml` (uses `FolderTab`), `SharedMediaPage.qml`, `SharedRow.qml`; the grid's cell
  is `AlbumTile`.
- Changed for it in shared code: `MediaOpener` emits `failed(saving)` for its own request only and `ChatPage.qml` listens
  to that (it used to toast for any page's failed `media.get`); `VoicePlayer.fail` returns when no request is in flight.
- To test on the phone:
  12. A contact's and a channel's info page: the Shared media rows with their counts, none for an empty tab, nothing at
      all for a chat with no media or a person with no chat. A group's page: the one line of tabs above the members.
  13. The page: the tabs and their counts, switching (does the list flicker?), the grid 3 across (4 on the Passport), the
      pictures sharpening as the previews come, the next page on scrolling to the end, a short first page filling up.
  14. A tap: a photo and a video in the viewers, a GIF, a file with the system, a link (a t.me one inside the app), a
      voice message playing in place with pause and the ear cover, a round video in the viewer, a second tap stopping a
      download.
  15. A long press: Save puts a photo in Pictures > Tengram, a video in Videos > Tengram, a file, a song and a voice note
      (`voice-YYYYMMDD-HHMMSS`) in Downloads, and the toast names the place; "Couldn't save this file" in a secret or
      protected chat; Copy link; Go to message opens the chat at the message, a forum at the message's topic.
  15b. Live (needs the package after 1.1.0.237): with a tab open, send a photo to that chat from another device: it comes
      at the top within a second and the tab's number goes up; delete it there: it goes and the number goes down; a text
      sent to the chat changes nothing in the Media tab; back on the info page the numbers are the new ones.
  16. The trackpad: the tabs, a grid cell, a row, the long-press menu.
  17. The chat page still toasts once for its own failed download and once for a voice note that won't play.

**The first round on the Passport (2026-12-12, 1.1.0.237), what the user said and what was done.** The logs were read
from the phone (`ui.log`, `tengramd.log`, `slog2info`); the screenshots are in `/accounts/1000/shared/camera`.
- Seen working: the update (the list loaded once more: 492 chats in 72 s, during which a `shared.list` and a
  `chat.history` waited 20 s: one-time), the shared media page (the grid 4 across, the tabs, a voice note played: the
  log's `MediaPlayerPrivate::attachInput: Failed … type="playlist"` is the player's first try and is harmless), Go to
  message, inline `@pic`.
- **"do not offer premium features, we don't implement those"** (after "Show folder tags" answered `400 Method not
  available`): the switch, the tags on chat rows, a folder's colour and moving All chats are out of the UI; the engine
  has no `folder.tags` and `folder.save` takes no `color` (`fd1f25c`, `27c8365`). The rule is in the memory folder
  (`no-premium-features.md`): check a Telegram feature for Premium-only parts before building it.
- The folder edit page did not load (`maxLength` is no TextField property): fixed, and the 24 QML files written since
  1.1.0.233 were checked name by name against phone-proven QML or the Cascades reference (`27c8365`). **A wrong property
  name fails the whole page only on the phone**: the lupdate parse check does not see it.
- The tab strips (shared media, folders) are taller with larger words **on the Passport only** (`8967a75`, `27c8365`).
- Shared media: a spinner over the list's end while an older page loads; the grid fetches nothing (a tile shows what
  is on the phone, else Telegram's tiny thumbnail, until a tap) (`8967a75`); the list is live (`4883cac`).
- Chat folders page: one list, spaced as the settings pages, taller rows; **drag to reorder** with Cascades' rearrange
  mode (`ListView.rearrangeHandler`), started by "Reorder folders" in a folder's long-press menu; the same for the
  pinned chats of the chat list ("Reorder pinned chats"); "Done reordering" in the menus and Done on the action bar end
  it (`27c8365`). **Nothing is known of the mode on a phone**: whether grips show, whether a long press still opens the
  menu in it, whether it works on the chat list's C++ rows and two-level model. `ui.log` has a `reorder:` line for every
  step: read it after the first try.
- The composer's "/" key: an icon (a slash in a rounded square, `scripts/gen-slash-icon.py`), smaller, and only in a
  bot's own chat (`27c8365`).
- Inline bots: `@vid`'s results are rows, not tiles (`deff11a`). The "@" list was empty because `bot.recent` was only
  TDLib's local list of bots used from this phone (asked of the phone's engine: `[]`); it now adds the account's top
  inline bots (`getTopChats`), see the commit after `deff11a`.
- To test in the next package: the folder edit page opens (New folder, a tap on a folder); no tags switch, no colour;
  the strips' size; the "/" key in a bot's chat and its absence in a group; Reorder folders and Reorder pinned chats
  (drag, drop, Done; then the order on another device); `@` alone lists the bots; `@vid` rows; the shared media's
  spinner, its scrolling, and 15b above.

**After 1.1.0.238 (2026-12-12), what the user said and what is committed; all of it is in 1.1.0.239.**
- The tab strips at 130 % were "WAY too big": what was wanted is room to tap. Now, on the Passport only: 8 du high, more
  padding in and around the tabs, words and counts a tenth smaller (`e38f449`). The user also asked for the count to be
  "like the unread count on the chat list rows, but 1.5x": not pinned down in exact sizes (no chat list screenshot to
  measure): ask after the next install. Memory: `bigger-means-tap-room.md`.
- Menu icons where the system has none: folder, Move up, Move down, Reorder (`scripts/gen-menu-icons.py`, `e38f449`).
- An inline result's title is regular, not bold (`e38f449`).
- The emoji picker's ReferenceError per cell and a 3.7 s stall: HyperBerry's `6f8c966` ported as it is (`5006296`).
  **For a bug in UI code shared with HyperBerry, look at `../hyperberry`'s log first** (memory:
  `hyperberry-fixes-first.md`).
- Inline GIFs: a first tap plays the GIF in a box above the results (a MediaPlayer into a ForeignWindowControl inside
  the chat page: new, untried), a second sends; blank tiles get Telegram's tiny still; thumbnails no longer touch a file
  on the UI thread and are applied in batches (`6b3d8d6` engine, `8b833af` UI).
- **The Hub card** (the user: "look with an opus subagent also about the Hub sheet part, and port that too here"):
  HyperBerry's `57057e2` and `cb39ba1`, ported as `e8fd108` (engine) and `454bd63` (UI), with `90a622a` after review.
  A tap on a chat's item in the Hub opens the chat as a card inside the Hub, a second process of the UI
  (`startupMode() == InvokeCard`: `main.cpp` loads `HubChat.qml`, not `main.qml`; no calls, no address book, no menu).
  - The bar: a `card.previewer` target `com.zsavajji.tengram.card` takes VIEW/OPEN of the chat MIME; the app target no
    longer does (it takes the new call MIME, which a ringing call's item has, and two private bound actions,
    `com.zsavajji.tengram.CHAT` and `.LINK`, by which the card opens the app on a chat or hands it a Telegram link).
    **No account re-add: `kGlyph` is untouched**, the Hub's items stay.
  - `ChatPane.qml` is the pane both roots are (what pages ask of `nav`); `main.qml` (430 lines) and `HubChat.qml` each add
    their own. In the card: a forum shows its topics (a back arrow in the title, card only), comments and a forward stay
    inside, the viewers too; the title, a mention, an info page, a link and an invite's Join open the app ("Open in
    Tengram"); no call button.
  - Engine: each connection holds at most one of TDLib's opens of a chat (`live.cpp`), from the request on, so the
    card's close never closes the chat under the app, and a second `chat.open` of a held chat sends no `openChat`.
    `ui.state` was already kept per connection.
  - **Nothing of it has run on a phone.** To see first: the tap opens a card (not the app) for an old item and a new one;
    a chat's page shows and sends; Back closes the card; the next tap reuses the pooled card with the new chat; a call
    item opens the app; Open in Tengram, a t.me link and Join reach the app; the app beside the card keeps its own chat
    open; `ui.log` lines of the card start with `card: `.
  - Unknown, from the port's own list: whether `main.qml`'s `attachedObjects` add to `ChatPane`'s (if not, the app's
    chat pages fail at once); the bound CHAT and LINK invokes; the Classic's Back key and a peek on the card's first
    page; the video window in a card; whether fullscreen signals reach a card; `QSettings::sync()` across the two
    processes (`Settings::reload`); the topics title bar's new layout (in the app too); Open in Tengram from a topic or
    a thread opens the chat, not the topic; the card builds its chat page each time (no spare) and also makes the
    archive's and the folders' models; a draft may be saved twice when the card is pooled.
- Nothing has been said yet of the reorder modes (drag) or of the "@" list in 1.1.0.238.
- **Seen in 1.1.0.238/239 (the user and the logs):** the "@" list has the bots ("ok"); the rearrange mode drags and sends
  (`reorder: chats 0,1 to 0,0 accepted`), with the system's grip on every item and over the row's right end; the GIF
  preview plays inside the chat page above the keyboard; the app opens chats as before with `main.qml` as a `ChatPane`.
  The Hub card has not been tried (no `card:` line in `ui.log` yet).
- **In 1.1.0.240, after what the user said of 1.1.0.239** (`061c04a`, `4e0440a`, `4f49b96`, `7c67913`): while reordering
  the chat list holds only the pinned chats, rows leave 9 du and a line for the grip, Done is alone on the bar; the tab
  buttons have a height of their own (6 du in the 8 du strip) and wider sides, Passport only; "Preview - tap again to
  send" over a previewed GIF, which Enter and Send send; the bot's placeholder is padded; a bot's chat has a robot's
  head before its name in the list; a bot's page is "Bot info" with "bot", @username and the bot's own text
  (`contact.info` has `username`, and a bot's `about` from `bot_info`).
- **Seen in 1.1.0.240 (the user):** "Hub card + chat works, the hub card is a bit slow on first load"; the reorder mode
  "is better but the space left is still asymmetrical, also the time touches the separator".
- **In 1.1.0.241** (`f5f04f3`, `986640d`, `7bacbe3`): `FoldersPage.fill()` waits for its first values (a TypeError in the
  log); the grip's strip is 8 du (the system's grip measured 68 px wide, 14 px from the edge, on the Passport) with 2 du
  before its line; a cold Hub card shows a light page (the chat's name, a spinner) and compiles the chat page's parts a
  tick at a time (`warm.js`, shared with the app's spare page) before the chat page goes in: the log of 1.1.0.240 had
  the scene at 0.36 s, the UI blocked 1.1 to 1.4 s building the first ChatPage, the page at 1.8 s, and a pooled card's
  opens at 0.2 to 0.6 s. `ui.log` now says `card: warmed N parts in X ms`.
- **Open, a bug the user saw in HyperBerry, same code here (`VoicePlayer.qml`, `Proximity::earHandle`):** a voice note
  moved to the earpiece at the ear and stayed there when the phone came away. At the ear the player gets an
  audio_manager handle (VOICE, handset); away it is set back to 0. `MediaPlayer::setAudioManagerHandle`'s reference
  speaks of switching to another handle, not of 0, and the VOICE handle is kept for the run: two guesses, no proof.
  The phone's `slog2info` shows audioman's handles and modes (`calculating current audio mode got type(default),
  output(speaker)…`): asked the user to do it once in Tengram, then read those lines before changing anything.
- **Seen in 1.1.0.241 (the user), the ear on the Passport:** "the audio comes from the speaker at all times, never
  switches". The phone's log: the sensor service saw "Prox saw close" and "Face detect: FAR->CLOSE", the Screen Input
  Guard switched the screen off, and the app's own proximity reading never came, so it asked for no handset handle.
  **In 1.1.0.242** (`9792148`): the sensor goes on in the background and near is the reading or the guard's status;
  `ui.log` has `proximity: the sensor reads…`, `proximity: ear handle N`, `voice: at the ear B, audio handle N`.
  Read those and audioman's lines after the user's next test: whether the handset handle moves a playing note is not
  seen yet, and the bug above (stays on the earpiece) is still open behind it.
- **Seen in 1.1.0.242 (the user):** "the audio moves to earpiece, and is then stuck there". audioman's log: the VOICE
  handle made for the ear rules the audio mode while it exists ("audio mode overridden by type(voice),output(handset)"),
  also after the player took its own handle back. **In 1.1.0.243** (`f46ce4a`): `Proximity::dropEar()` frees it when
  the player leaves the ear; made again at the next ear (about 0.5 s in the log). Not seen on a phone yet. The sensor's
  own reading still never came on the Passport (no `the sensor reads` line): near there is the guard's status only.
  HyperBerry has the same bug and not this fix.
- **Seen in 1.1.0.243 on the Classic (the user):** "the engine is crashing repeatedly", "i added a new folder and it
  crashed the engine"; a screenshot of the Folders page, "the row is not full?"; "the pills in the folder row are too
  small here, add more padding". The engine never stopped (one run, no core): the app dropped and remade its link
  every half second, 216 times, and requests in between failed with no_engine (the folder was saved all the same).
  **In 1.1.0.244:** `19d8bad`, the link's loop (a hello answered late by a busy engine made `awaitLink`'s wait run
  out, `lost()` took the socket's timeout error for a lost link, and the retry timer then aborted each new link:
  `lost()` leaves a timeout on a connected socket alone, `tryConnect` aborts without signals, an answered hello stops
  the timer); `7a0d961`, the Folders page's intro line takes the row's width (the trackpad's highlight still lands
  on it); `241997a`, the tab strips have the Passport's room on every phone (strip 8 du, 1 du around the row, pills
  at least 6 du high, 3.2 du at their sides, 1 du between), only the smaller words stay the Passport's. None seen on
  a phone yet.
- **Seen in 1.1.0.244 on the Classic (the user):** the Folders page's recommended row "still not fitting the whole
  row, please take a look at all items which do not fill the row"; the group's info, "why does the group show the
  media like in the last screenshot? it should do the same as the profile screen, otherwise i have no space left for
  group members"; "rows in the profile page for media, text is too small, it should follow the settings one"; "media
  scrolling is superslow and images still continue to be refreshed". **In 1.1.0.245:** `4635d1c`, the three list
  rows of 27 that had nothing taking the row's width (Folders' recommended row, Websites' row, a mention with a
  username and no name); `89fabbf`, `MessageModel::reread()` leaves out rows older than the loaded oldest (the chat
  under the shared media page read each row the page listed and asked a display-size picture for it: 176 `media.get`
  in 40 s, a 9.5 s stall, each answer an event that redrew a tile); `1e5d0f5`, the group's info page is one list
  (`part`: head, desc, label, media, then the members) with a StandardListItem for each media tab, `SharedSection`
  has no compact strip (the group's page keeps one hidden for counts and `open`), and its rows on the contact's and
  the channel's page are `SettingRow`s with `large` (TitleText, BodyText, 2 du). My reading of "the same as the
  profile screen": rows and a page that scrolls as a whole; told to the user. Privacy's and the folder pages'
  SettingRows are as they were; asked whether they should follow. None seen on a phone yet.
- **Seen in 1.1.0.245 on the Classic (the user):** "Shared media grid still stutters on scroll", "does not rebuild"
  (the tiles are no longer redrawn: one `media.get` in the log where there were 176). The log had a 1.45 s UI stall
  when the first fifty rows came. **In 1.1.0.246** (`cd58500`), neither cause measured apart: a tile shows a copy
  with the short side of a cell (`MediaData::tile`, 240 px, 360 on the Passport, made once by PreviewMaker's worker,
  `cache/previews/ph-…-t240.jpg`) where it showed and made the 640 px preview, and a page's rows are read six a turn
  of the event loop (`SharedMedia::readSome`). `ui.log` says `shared: N rows of <tab> read in X ms`: read it if the
  grid still stutters. Not seen on a phone yet.
- **Seen in 1.1.0.246 on the Classic (the user):** the group's info shows only after the media counts; the grid
  "stutters still a bit on new page load, but is faster than before" (the log: 50 rows in 730 to 910 ms, about 90 ms
  a turn of six, and a 6 s stall 7 s after the first page with nothing logged around it); "the Hub card needs 2 back
  actions to go out, on first back you go back to a black screen". **In 1.1.0.247:** `7a8b5ec`, the group page's
  hidden SharedSection gets the chat once the info is here; `e3620bb`, ChatPage's pane back button (the Classic's
  Back key) calls `nav.backFrom(page)`, not `nav.pop()`, which emptied the card's pane (HyperBerry has the same
  gap; a forum's TopicsPage as the card's first page has no pane back button either, not seen); `3da1744`, a page's
  read yields after 12 ms, and `ui.log` has `shared: N rows of <tab> in T turns: rows X ms (query, json, files,
  fill, tile), into the list Y ms` and `shared: N of M tiles redrawn in X ms` (over 30 ms): read those to find where
  a row's 16 ms go and whether the 6 s stall is the tiles' redraw. `SharedMediaItems.cpp` holds the rows' reader.
- **Seen in 1.1.0.247 on the Classic (the user):** "unable to load arguments" opening a forum (Italian
  "Impossibile caricare gli argomenti", Couldn't load the topics): opened 2 s after a start, topics.list answered
  `unlinked` while TDLib was still signing in, and never asked again; "stuttering is mostly gone" (the new lines:
  the list's part 2 to 5 ms, a first page 885 ms of rows, 451 of them the query; tiles redrawn at 40 ms a batch).
  **In 1.2.0.248:** `0f880af`, EngineLink holds a request answered `unlinked` while the link is `linking` and sends it
  again when it is `ready` (`ui.log`: `<cmd> waits for the login`); `8b6e5f7`, a finished tile's picture is swapped
  in (`setTile`) without reading its row again. Not seen on a phone yet. If the grid still stutters on a chat's first
  page, the query is next (one statement for a turn's rows).
- **Seen in 1.2.0.248 on the Classic (the user):** "i still get the 'unable to load arguments' error when entering a
  topic"; "images don't ever sharpen in grid but that is fine" (as asked on 2026-12-12: only a picture that is on the
  phone gets a sharp tile; the rest keep Telegram's inline thumbnail). The log: the held topics.list went again after
  the sign-in and the engine answered `bad_chat` "no such forum", its chat table not filled yet. **In 1.2.0.249:**
  `f840440`, topics.list asks TDLib for the chat (chat_lookup) and checks the table in the answer (goldens of drive14,
  15 and 27 recorded: the lookup is the only new line; full harness 29 PASS + those 3 before recording);
  `de7d9d7`, the translations (the user: "please also check all translations for the new parts before building"):
  Qt 4.8's lupdate over the sources against each .ts found the search page untranslated in all ten languages since
  2026-12-08 (SearchPage, ChatSearch) and CallVideoView's Unknown; all added. Every string new since 1.1.0 is
  translated with the English's placeholders. To check the files again: lupdate app/src app/assets into a scratch
  .ts in the NDK image and compare (context, source) pairs; `Card | SearchPage` is lupdate misreading Card::tr.
- **In 1.1.0.242** (`3373c5b`): the voice bubble's disc and waveform take 1.5 on the Passport (the user: "why is the
  voice message so small on passport?"); HyperBerry's pxZoom was never taken over. The waveform's picture is stretched.
- The user asked why testing is slow. Measured: a harness run is 640 s of drives run one after another (about 350 timed
  waits, two drives on real 60 s timers) and takes 7 minutes; the UI cross-build is 3 to 4 minutes (the NDK image is
  32-bit x86, emulated on this Mac); a package 10. Done at the user's word ("we don't need 32 drives of the same run
  run one after another"): the drives run 6 at a time, 132 s for the whole run. Not done: each agent its own
  `HARNESS_OUT`.

**Left out, told to the user, no answer yet** (ask before doing any): swiping between tabs; an "unsaved changes"
prompt on the edit page; sharing a folder link to another app (it is copy only); a custom emoji in a folder's name
(shown as the plain emoji). Topics' create, rename and close are still not asked for.

**Rules that bear on this work and are newer than §2 and §8:** Round is the default look and Square an option
(Settings > Appearance > Shape): a new control honours both (`Tile.qml`, `settings.round`, `Card::isRound`). Ask the
user before cutting scope. Source files stay under 500 lines. Commit messages carry no `Claude-Session` line. The
fuller notes are in `~/.claude-personal/projects/-Users-andreafaggin-own-projects-bb10-tengram/memory/`.

### Older

**Chat opening, left open (2026-11-20 evening, 1.0.0.93 to 1.0.0.102; the user: "just write it down, I am ok for
now").** Measured on the Classic from the tap to the list shown, with timing lines that are out again (1.0.0.102 has
none): a chat with nothing unread 0.16 s (median of 9), one that opens at its first unread message 0.88 s (median of
11); 1.0.0.94 had about 0.25 s and 1.11 s. What made the difference: a chat page kept ready (`ChatsPage.takeChatPage`),
the first page read by two screenfuls and the rest 0.7 s later (`MessageModel::loadRest`), a sender's round picture made
on a worker (`roundPhotoSoon`), the unread position found by the (chat, ts) index (`findUnread`).

Not done:
1. **The fixed waits in placing an unread chat, about 0.4 s of each such open.** After the rows are read the list is
   hidden while (a) the `reaim` timer aims at the divider, 150 ms after the first jump, since that one is made on guessed
   heights; (b) 150 ms later it looks whether the list held, and aims a third time if not; (c) `releaseUnread` moves the
   list 4 px off its top edge and the `release` timer waits 100 ms before `releaseOlder` puts the older rows in (a list
   exactly at its edge follows rows appended there: the divider went to the bottom of the screen, Classic 0.1.0.12).
   One open's log: first aim 0.28 s after the rows, the nudge at 0.45 s, shown at 0.60 s. Two ways to shorten it:
   - show the list when the aim has held (step b) and release the older rows after: they go in above the screen, so
     only the 4 px nudge would be seen. About 0.1 s, low risk.
   - `reaim` at about 80 ms, not 150: up to 0.14 s. The risk is on record: with too little waiting a chat full of
     photos opened below its divider (0.1.0.9). Only with the user looking at such chats on the phone.
2. **A row of a media chat costs 2 to 10 ms to read**, in file checks and pictures (`MessageModel::read`,
   `MediaData::fill`); a text row 0.5 ms. An unread open reads every row down to the divider (up to 100), so this is
   its other large part. Reading only what the list shows would take filling a row's media when `data()` first asks
   for it: a redesign of `read()`, not started.
3. **The spare chat page is not ready on about a quarter of taps** (5 of 20): it is made 0.7 s after the list is the
   top page again, later than at first because making it during the pop's animation stuttered it. Such a tap pays the
   92 to 209 ms the page takes.
4. Seven Enter-key sites are not on `TapArea.qml` (their owner is a `Tile` or a `Label`): ChannelInfoPage,
   ChatTitleBar, ContactInfoPage (two), GroupInfoPage, ProfilePage, SearchPage.

Untried on a phone from the same evening: the trackpad's click on the 37 controls now on `TapArea`, animated stickers
pausing under another page, the sticker page after Clear cache, the fragmented MP4's hidden timeline and button.

**First:** try Link desktop device (scan Telegram Desktop's QR; then the camera is free for other apps); see the
channel composer (0.1.0.17).

**Step 4 is written (2026-11-18, `26ff906` to `b9a76f1`): it builds, it is not packaged and nothing of it has run.** The
user batches: build one package when the round is ready, then ask to install it. Test in that package:
1. **Hub account icon:** the white glyph in the Hub too, not the old grey one (`hub_account2.png`, glyph 3; the Hub
   caches an account's icon by file name, `097d4ed`). The Hub's items go and the unread ones come back once.
2. **First start migrates chats.db to v5** (drops `reactions` and `poll_votes`): chats open as before.
3. **Reactions:** chips under messages with their counts, wrapping on the Classic (the chip widths are reckoned, not
   measured: `MessageCard::chipWidth`), ours on the primary colour; a tap adds or takes back; React from the menu,
   also in a channel. Older messages get their chips once the engine writes them again (opening the chat).
4. **Polls:** counts and our answers from Telegram, a vote and its withdrawal, a closed poll can't be voted on;
   Create poll (groups only now: Telegram refuses one in a chat with a person), also inside a topic.
5. **Managing:** block/unblock a contact; a group's add, remove, promote, demote (an admin's own group); New group;
   an invite link (t.me/+…): join, an expired one, a group that approves requests ("Request sent"); Export chat
   (`Telegram Chat with <name>.txt` in Downloads, readable by other apps: the engine chmods it 0644, untried).
6. **Group info in a forum's topics list** (its ⋮).
7. **Loose ends:** Clear chat empties the list's preview and keeps the chat's place; Saved Messages named so after an
   engine start; a sent video shows its length (read from the file's mvhd).

8. **Settings → Privacy and security** (`a3bd602`, `414fea4`): the page loads (all rows at once); a rule's DropDown
   changes and goes back when Telegram refuses; two-step verification set/change/e-mail code/off (a session under a day
   old may get "too fresh"); blocked users and unblock; auto-delete; account TTL; connected websites; Sync contacts stays
   off by default and sends the book at once when turned on.
9. **Settings → Data and storage** (`5ee3f09`, the page after it): storage and data used; Clear media, then a photo in a
   chat shows its blurred thumbnail and comes back on a tap; automatic download on Wi-Fi only (the default: a photo
   arrives downloaded), nothing on mobile data, a download stopped when Wi-Fi goes; Save to gallery puts a received
   photo in Pictures → Tengram; the media cap prunes 2 minutes after start (tengramd.log).

10. **Secret chats** (`618cabd` and the UI after it; chats.db migrates to v6 at the first start): Start secret chat from a
    person's page (the other side on the user's Android phone: Telegram Desktop has none); the lock and green; "Waiting
    for … to get online" until it is accepted; send and receive; the self-destruct timer, a message's countdown, the
    message going; a timed photo's countdown starting when it is opened; Delete chat ends it on both sides; the Hub says
    "New message" only; nothing of it in Pictures → Tengram. Requests that came while secret chats were off are lost.

**After 0.1.0.25's round (2026-11-18, written, built, not packaged):**
11. **Hub items' icons:** the inverted plane on the items too (`hub_read2.png`, `hub_unread2.png`, glyph 4: the Hub
    caches them by file name as it did the account's); the account is re-added once at the first start.
12. **Reactions in a group:** the chips start under the bubble, not under the sender's tile (`fillChips` puts the
    tile's width in the area's left padding: a top-to-bottom stack ignores a child's left margin).
13. **Telegram links open in the app** (`link.open`, `group.join`): a public chat we're in opens; one we're not in asks
    Join/Follow, then opens; a user or bot opens their page; a message link opens the chat at the message (a forum:
    only its topics); invites as before; a sticker set or proxy goes to the browser; an unknown username says "This
    link doesn't lead anywhere". Links from outside the app (browser, e-mail) are not caught.
14. **Telegram's look, Cascades kept** (2026-11-18, in 0.1.0.27, not committed; colours on `nav` in `main.qml`): our bubbles
    `#2B5278` dark / `#EFFDDE` bright, theirs `#182533` / white, the time and ticks on ours in `outMeta` (read = two
    ticks, no colour change); the doodle wallpaper behind the chat (`scripts/gen-wall.py`, 512 px tiles: Cascades
    repeats only powers of two); dates and service lines as translucent pills with white text; a group's "Name:" in
    the list in `#24A1DE` (rich text span: untried); tiles in Telegram's seven peer colours; the chat list's and the
    chat's title bars in `headerColor` (a FreeForm container's background: does the bar's chrome show around it?);
    **Seen in 0.1.0.27 (the user):** all fine but the wallpaper, which the user will redo later. **Taken off the chat
    page** (the user, 2026-11-18, after 0.1.0.27): the PNGs deleted; `scripts/gen-wall.py` can draw them again. The Settings probe
    (`TitleBarAppearance.Branded`) drew the bar as always: on 10.3 it doesn't take the primary colour, so the probe is
    gone and a page's bar is coloured only by a FreeForm container's background.
    Check both themes, switching live (the wallpaper's `imageSource` binding), and contrast of grey text, quotes,
    link previews, polls and voice notes on our blue bubble (their own bubbles weren't recoloured).
15. **Download in a file's menu** (2026-11-18, in 0.1.0.27, not committed; `media.get` with `save`, engine `downloads_copy`):
    long-press a document or audio file → Download (key S) → downloaded if needed (the bubble's ring), copied to
    `/accounts/1000/shared/downloads` under its own name (`name (2).ext` beside a different one; the same size is
    reused), toast "Saved to Downloads"; File Manager shows it. Ours too (Saved Messages from another device). Greyed
    in a secret chat; a protected or self-destructing one says "Couldn't save to Downloads". A tap still only opens.
    tengramd.log says `downloads: <path>`.
16. **Sending without the blink** (2026-11-18, builds, not packaged): the user saw a sent message drawn twice and a
    short delay. The engine swaps the sending row (temporary id) for the final one in one `msgs` event; the model
    took that as remove + add, so the card was destroyed and rebuilt. `MessageModel::merge` now hands the sending
    row's entry to the final id (paired in order) and the card is updated in place. Our own new message also flushes
    at once instead of after the 50 ms coalescing (`mark_dirty(true)` on `updateNewMessage` with a sending state).
    Check: one bubble, no blink when the tick turns; several quick sends; a send that fails (airplane mode) stays.
17. **About → Open source libraries** (2026-11-18, builds, not packaged): ten rows (name, version, licence), each
    opening the project's page in the browser; the header in the ten languages. Update the versions when
    `build-deps.sh` or a `fetch-*.sh` pins a new one.
18. **Several files at once** (2026-11-18, builds, not packaged): Attach picks several (PickerMultiple); two or more
    open **Send files** (`SendFilesPage.qml`): a carousel, one file large at a time with the next peeking (snaps per
    file; "2 / 5" in a corner), a square cross drops a file, a tap on a picture opens the system editor and the edited
    file takes its place; two square toggles on one row, Album (on) and As files (off); the caption, from the composer.
    (0.1.0.30 had a 3-column grid: small pictures, and the checkboxes under it didn't fit the Classic.) Grouped: photos and videos in albums of up to 10 (engine `media.album`, `sendMessageAlbum`), documents and
    audio each with their own kind, a lone file as `media.send`; the caption on the first photo or video, else a text
    after. Also several files from another app's Share menu (`filelist/*`, `OpenRequests::sharedFiles`; **the data's
    format is a guess**: tengramd's UI log prints `shared:` with it), into a forum's topic too. Check: 2 photos, 12
    photos (two albums), photos + a PDF, Send as files, a reply and a topic, edit then send, cross down to none.
19. **Albums are Telegram's** (2026-11-18, 0.1.0.34): the chat grouped by HyperBerry's WhatsApp rule (4+ photos within
    a minute, no caption), so a sent album of 3 showed as 3 photos. The engine keeps `extra.album` (media_album_id) and
    `Albums::find` groups 2+ consecutive photos/videos of one album id (`tests/ui/albums_check.cpp`); a caption on any
    member shows under the tiles; 2 tiles side by side, 3 as two over one wide. Old rows group once the engine writes
    them again (opening the chat). Check: a received album of 2 and 3, one with a caption, 4 separate photos stay apart.

20. **Stall detector** (2026-11-19, not built): the user saw the UI freeze ~5 s at 21:55, just after opening a group's
    chat (the engine answered at once; the UI went silent 3.5 s, then left the front). `EngineLink::beat()` ticks every
    500 ms while in front and writes `ui: stalled N ms` to ui.log when a tick is over 1 s late. After a freeze, read the
    lines before it. Remove once the cause is found. Also seen: opening a chat at 20:22:37 took 1971 ms (`chat: first
    page`), likely photo previews made on the UI thread (`MediaData.cpp` `preview()`).

**Saved for later (the user, 2026-11-18): video streaming.** Possible, not built. bbtube plays a local MP4 while it
fills (moov written first, the file at its final size). For Tengram the planned route is a small HTTP server in the
engine on 127.0.0.1 serving a video by byte ranges: a range not downloaded yet is asked of TDLib (downloadFile with
offset/limit) and the request waits for it, so mm-renderer waits instead of ending and seeking works. The video viewer
then opens that URL at once; a "Stream videos" toggle on Data and storage, as Android's. The simpler route, mm-renderer on
TDLib's partial file, risks the player stopping at the file's end when it catches up, and can't seek ahead.

**Left of step 4:** topics' create/rename/close (not asked yet; the custom-emoji icons are written, `a4468f8`); voice encoding as the WAV grows
(only if long notes stall the engine at send). No voter names or who-reacted any more: Telegram gives counts here.

**The older list follows (items 0 to 8 below; 3's walk of §8b is mostly done by the evening's tests).**

**Ask the user before each item that installs, reboots or touches the account.**

0. **The in-app memory patch: verified on the phone** (0.1.0.7, 2026-11-17 13:40, on a clean boot without the addon):
   the one-button dialog (the user's text) installed `../rlimit-patch`'s addon through AutoRoot's `__root` and
   `tg-install-patcher` (`[HMEM] … to 128 MiB`), "Close Tengram" ended both processes, and the reopened engine
   logged `rlimit DATA: soft 134217728`. The **navigator keeps an app's memory limit from its first launch until
   every process of the app has ended**, hence the close step (`MemoryPatch::closeAll`). While the dialog is up
   a logged-in engine still runs at 30 MB and may die once at the first sync; the UI restarts it. Not yet seen:
   the login page's gate (a phone that isn't logged in). The no-root dialog can't be reached: an unsigned app
   runs only on a rooted phone (the user), so it stays as a fallback and is not a test.

1. **The memory patch in the app (done 2026-11-17, never run):** `MemoryPatch` (`app/src/settings/`), the dialog in
   `main.qml`, `app/helper/tg-install-patcher.c`, the bar bundling `headless-mem.zip`, the engine's `memMB` in
   the link body. A phone with no addon and an engine at 30 MB gets one "Install" dialog; Install runs the addon's
   installer as root through AutoRoot's `__root` (output in Documents, `tengram-memory-patch.txt`) and ends
   `tengramd`. The test list is `docs/ui-fork.md` §8b, "Memory patch (in-app)". The user's phone already has the
   addon, so the install path needs it undone first (delete `/var/addons/headless-mem`, reboot): ask.
2. **Reboot test of `headless-mem`:** after a reboot, `[HMEM]` in `/var/log/installer.log` about 4 minutes in;
   then restart the engine (or reopen the app) and check `rlimit DATA: soft 134217728`.
3. **Walk `docs/ui-fork.md` §8b on the phone with the user,** now that the UI runs: the code login path (wrong
   code, password), opening chats (first unread, divider position, a long-unread group's window), paging up and
   down, gaps, sent-message flicker, read state as you scroll, search and pin jumps, the chat list's moves.
   Each finding is a fix, then a new package (0.1.0.5, …).
4. **The chat list's moves:** the log already answered §3.8's question: a full reload costs 125–277 ms for
   200–467 chats. Patch moves too (`itemMoved`, or remove + insert at the ends), not only in-place rows.
5. **`contacts.book`:** the UI sends the phone's address book (429 contacts) at every connect and the engine
   answers `unknown_cmd`. Decided: uploading contacts to Telegram is a setting the user turns on, never a
   default. Make the UI not send it unless that setting is on; the engine command comes later.
6. **The engine's memory peak**, even with 128 MiB: measure a fresh login's first sync (the user must log in
   again), then patch 0006's 8 MB SQLite cache and the sticker-set loads TDLib does at the first sync.
7. **The `--service` list in `NOTES.md`** ("To verify on the phone once the app is packaged"): the Hub account
   (every engine start logged "new to the Hub: true, hub.json is forgotten" — check for duplicate accounts),
   navigator exit, Hub actions, network status, notifications on real traffic.
8. Then the older list: **engine pages around the chat** (`docs/ui-fork.md` §4: `contact.info`, `group.info`
   paged, `photo`, `profile.get`, `contacts.list`, `channel.info`, `chat.clear`, `chat.delete`,
   `channel.unfollow`); **reactions and poll votes** (proposed, **not yet answered**: a row per emoji with a
   count); **sending and managing** (`media.send`, `poll.create`, groups, invites, `contact.block`,
   `profile.set`, `chat.export`); voice notes (done, 0.1.0.15), then **Calls**; measurements owed (a daytime hour on
   battery, the notifier against what really notified, warm SQLCipher query times).

**Known loose ends:** UI to the front while offline connects after 50 ms or 1.8 s (not understood); once an
own-status update was ignored as "our own doing"; old message rows are never pruned; previews are English
only; WhatsApp's rules still in the UI's logic (`grep -rn WhatsApp app/`, `docs/ui-fork.md` §3.9);
`chat.newer` could in theory hit TDLib's `CHECK(!have_a_gap)` if the last message is deleted in the instant
before a window's first request (commit `52c5ca3`).

**TODO: a live location stop asked offline is lost if the engine restarts before it goes out** (2026-11-28, commit
`74bff05`; the user: "just save it in docs as a TODO"). Stop takes the live location out of the engine's list at once
(`engine/location.cpp`, `stopping`) and leaves the edit to TDLib, which holds it until the network is back. Neither
survives a restart: TDLib sends `editMessageLiveLocation` as a plain `EditMessageQuery`, with no binlog log event
(`third_party/td/td/telegram/MessagesManager.cpp`, `edit_message_live_location`), and `stopping` is only in memory.
At the next start TDLib's database still lists it as active: the bar comes back, positions go out again, and one shared
"until I turn it off" never ends for the other side. The fix, about 30 lines in `location.cpp`: keep `stopping` (chat,
message, the tap's time) in a small file in the data folder; at start, when `updateActiveLiveLocationMessages` lists
one of them, keep it out of `lives` and send the stop again; drop the entry when TDLib's list no longer has it.

## 8. Decisions on record

- Always encrypted; one key made on the phone; no toggle; no passcode.
- Notification delivery: UI open → instant; UI closed and another session active → batched (5 minutes, a
  setting); UI closed and no other session → instant. No relay server.
- The engine does all syncing; the UI never talks to Telegram.
- Address-book upload to Telegram: a setting the user turns on, never a default.
- A chat opens at its first unread message, Telegram's way (2026-11-17).
- The 30 MiB headless cap is raised by the `../rlimit-patch` addon (users are rooted); the engine still keeps
  its peak low.
- A chat opens with its first unread message at the **top** of the screen (user, 2026-11-17 evening); a short unread run
  ends at the newest, as Telegram's.
- Group senders' pictures are **square, the chat list's tile size** (user); colours are Telegram's 7 accent colours.
- Reactions: a chip per emoji with its count; stored as JSON in the message row (user).
- Settings are pages grouped as meegram2's (user).
- Icons: the tangram paper plane; grey Hub glyph for read items, yellow for unread (HyperBerry's convention,
  not asked for by the user: ask), white for the account.

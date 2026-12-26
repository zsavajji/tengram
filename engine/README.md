# tengramd

The engine: the only process that talks to Telegram (through TDLib). It keeps `chats.db` current
for the UI and answers the UI over a loopback socket. The contract is `docs/protocol.md`.

| file | what |
|---|---|
| `main.cpp` | arguments, signals, the one `poll()` loop, the 50 ms flush |
| `td.cpp` | the TDLib client: a receive thread that queues, callbacks on the main thread |
| `link.cpp` | login states and `link.*` |
| `chats.cpp`, `body.cpp` | the chat list mirrored into `chats`, previews |
| `messages.cpp`, `requests.cpp` | the `messages` table, `chat.*`, `msg.*`, `media.get` |
| `send.cpp` | `msg.send`, `media.send`, `media.album`, `msg.edit`, `draft.set`: texts, files and captions, `send_content` |
| `history.cpp` | `chat.open`, `chat.history`, `chat.newer`: pages of history reconciled with the rows |
| `media.cpp` | `media.get`, `media.cancel`, the `media.progress` events of downloads and uploads |
| `request_fields.cpp` | the request fields every chat request reads: chat, message ids, quote, topic, thread, files |
| `manage.cpp` | `contact.block`, `group.*`, `poll.create`, `secret.start`, `chat.ttl`, `chat.pinOrder`, `chat.readAll` |
| `shared.cpp` | `shared.*`: a chat's shared media by tab, and the tabs' counts |
| `search.cpp`, `invites.cpp`, `export.cpp` | `search.*`; `invite.*`, `link.open`, `group.join`; `chat.export` |
| `contact_rows.cpp` | our rows on a contact's page in the phone's Contacts (../contacts-patch): the PPS object, the numbers without them, `contact.lookup`, `contacts.rows` |
| `topics.cpp`, `topics_icons.cpp` | the `topics` table (forum topics): `topics.list`, and the rows kept current; the pictures of the topics' custom emoji icons |
| `folders.cpp`, `folders_requests.cpp`, `folders_shared.cpp` | chat folders: the `folders` and `folder_chats` tables kept current from `updateChatFolders`; `folder.*`; the shared folders' requests |
| `voice.cpp`, `opus_ogg.cpp` | `voice.*`: the recording's requests; the WAV / OGG Opus codec (no TDLib in it) |
| `data.cpp` | `storage.*`, `network.*`; automatic download, the gallery copy, the cap on downloaded media |
| `mode.cpp` | delivery mode (instant, batched, auto), `ui.state`, `prefs.set` |
| `notifier.cpp`, `hub*.cpp` | notifications from TDLib's groups to the Hub (or to the log) |
| `location.cpp` | `location.*`, `map.get`: the phone's position (BPS, on a thread of its own) and our live locations kept current |
| `map_preview.cpp` | the map picture of a location message, for `media.get` with `preview` |
| `bb10.cpp` | `--service` only: navigator and network events |
| `db.cpp`, `server.cpp` | encrypted `chats.db`, the socket |

## Build and run on the phone

```sh
scripts/build-deps.sh                      # once: TDLib, OpenSSL, libopus (Docker)
engine/build.sh                            # build/tengramd, build/dbq, build/voice_check (the codec's check)
E=$(scripts/push.sh build/tengramd)        # copies and trusts it, prints its path on the phone
ssh bb10rootx "cd /root/tengram && TG_API_ID=… TG_API_HASH=… $E data >engine.log 2>&1 </dev/null &"
```

`data` holds TDLib's session (log in once with the probe: `probe/login-qr.sh`). Stop it with
`kill <pid>` (SIGTERM): it closes TDLib, logs the update counts and removes `engine.json`.

## Talk to it, look into the database

```sh
tests/engine_client.py chat.open '{"chat":"<id>"}' --listen 10    # through an ssh tunnel; prints replies and events
ssh bb10rootx "cd /root/tengram && ./dbq-<sha>-1 data/chats.db data/db.key 'SELECT count(*) FROM chats'"
```

On the real account, try sends, reads, edits and deletes on Saved Messages only (its chat id is
your own user id, `me` in the `hello` reply), and never run `link.logout`: it ends the session.

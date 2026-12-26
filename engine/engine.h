// tengramd's shared state and cross-part calls. All of it is main-thread only (td.h covers the receive thread).
#pragma once

#include "db.h"
#include "server.h"
#include "td.h"

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// A stderr log line stamped with ms since start. Never log the token, a phone number, a code or a password.
void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

extern Db db;
extern Td tdlib;
extern Server server;
extern std::string data_dir;  // absolute
extern std::string db_key;    // 32 bytes: the key of chats.db and of TDLib's database
bool load_db_key(const std::string &dir, bool &fresh);
extern int api_id;
extern std::string api_hash;
extern bool done;     // the stop is complete: the main loop ends
extern bool service;  // --service: the packaged app's headless service
extern int mem_mb;    // soft RLIMIT_DATA in MiB after the raise; 0 for none or unreadable

bool write_file(const std::string &path, const std::string &data);  // mode 0600
bool set_nonblock(int fd);

// Strict: a number is not a string. Takes the value out of obj, so ask once per field.
td::Result<std::string> string_field(td::JsonObject &obj, const char *name);
// 1 present (in v), 0 missing, -1 another type.
int optional_field(td::JsonObject &obj, const char *name, td::JsonValue::Type type, td::JsonValue &v);

void handle_update(Obj update);
void handle_request(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);

// Schedules flush() 50 ms ahead unless already scheduled; `now` makes it due at once. flush() runs every part's write
// in one transaction, then every part's events.
void mark_dirty(bool now = false);

std::string link_body();  // the JSON object of the `hello` result and the `link` event
void link_auth(const td_api::AuthorizationState &s);
void link_conn(const td_api::ConnectionState &s);
bool link_request(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
bool link_ready();  // logged in; requests that need it answer `unlinked` otherwise
std::int64_t link_me_id();  // our own user id, 0 until known
void link_hub_lost();  // the Hub restarted without our account: `hubLost` in the link body for the next 3 UI runs
void link_syncing(bool on);  // the first full chat list load is running: `syncing` in the link body

void reply_td_error(std::uint64_t conn, const std::string &id, const td_api::error &e);
// Replies ok, or the error.
void answer(std::uint64_t conn, const std::string &id, const Obj &o);
// Downloads synchronously and gives `done` the absolute path; "" when there is no file or the download fails.
void download_path(const td_api::file *file, const std::string &what, std::function<void(const std::string &)> done);

void chats_update(td_api::Object &update);  // the chat updates; anything else is ignored
void chats_start();                         // the account is ready: load the chat list
void chats_write();                         // flush(): the changed rows, inside its transaction
void chats_events();                        // flush(): the `chats` events, after the commit
void chats_reset();                         // a new client after a logout, db.wipe() done: forget everything
void chats_close();                         // before db.close(): finalizes the prepared statements
// lang: the language the chat's incoming messages are shown in ('' off), written at the next flush.
void chats_set_translate(std::int64_t chat, const std::string &lang);
std::string one_line(std::string s);  // newlines and tabs to spaces, at most 150 bytes, cut between characters
struct ChatBrief {
  int kind;  // chats.kind
  bool has_last;
  std::int64_t last_id;
  std::int64_t read_outbox;  // last_read_outbox_message_id_
  std::int64_t peer;         // the other user in a private or secret chat, else 0
  bool forum;                // a supergroup with topics
  int secret;                // 0 not a secret chat, 1 pending, 2 ready, 3 closed
};
bool chat_brief(std::int64_t chat_id, ChatBrief &out);  // false when the chat is not mirrored
bool chat_marked_unread(std::int64_t chat_id);          // false when not mirrored
// The ids of the mirrored chats whose chats.kind is a or b (0 a person's, 1 a group, 3 a channel), in order.
std::vector<std::int64_t> chats_of_kind(int a, int b);
void chats_last_message(const td_api::message &m);      // m is the chat's newest message: refresh its preview
void chats_rewrite(std::int64_t chat, bool emptied);    // emptied: chat.clear took its history
std::string message_preview(const td_api::message &m);  // the chat list's one line, sender prefix included
// 0 when the topic follows the chat's settings or is not muted.
std::int64_t topic_muted_until(const td_api::chatNotificationSettings &n);
// Marks read up to the newest message or `upto` (0, or one past the newest, means the newest). False when not
// mirrored. done gets nullptr at once when nothing is unread, else TDLib's error or nullptr.
bool chats_read(std::int64_t chat, std::function<void(const td_api::error *)> done, std::int64_t upto = 0);
const std::string &user_name(std::int64_t user_id, bool full);  // first name, or full; "" when unknown
// The first active username, "" for none or unknown; and whether the user is a bot. TDLib sends updateUser before any
// object that names the user, so both are right when a message or chat that names it comes.
const std::string &user_username(std::int64_t user_id);
bool user_is_bot(std::int64_t user_id);
// Our own id has come: our own people row gets contact 1.
void chats_me_known(std::int64_t me);
// The kind a folder sorts the chat by (TDLib's DialogFilter::need_dialog): 0 contacts (a contact's, or our own, private or
// secret chat), 1 non-contacts, 2 bots, 3 groups, 4 channels; -1 for a chat the engine has not been told of.
int chat_folder_kind(std::int64_t chat_id);
// {jid, name, kind} of a chat as the replies list chats: name is the title ("Saved Messages" for ours, "" unknown), kind
// chats.kind (0 unknown). pin 0 or 1 adds `pin` as a bool; -1 leaves it out.
std::string chat_ref_json(std::int64_t chat_id, int pin = -1);
const std::string &chat_title(std::int64_t chat_id);            // "" when the chat is not mirrored
// The small profile photo's path; "" when none or not downloaded yet.
const std::string &user_photo(std::int64_t user_id);
// Asks for the photo in the background; the `photo` event goes to every connection. False when there is nothing to
// ask: no photo, already here, or already asked.
bool user_photo_ask(std::int64_t user_id);
// Telegram's accent colour: 0 red, 1 orange, 2 violet, 3 green, 4 cyan, 5 blue, 6 pink. False when the user is unknown.
bool user_color(std::int64_t user_id, int &color);

// The message's text without a sender prefix. is_service is set for service messages and calls (no name either).
std::string message_body(const td_api::message &m, bool &is_service);
bool call_missed(const td_api::message &m);  // an incoming messageCall nobody answered
// "" for none or a non-text draft.
std::string draft_text(const td_api::draftMessage *d);
std::string sender_name(const td_api::message &m);  // the sender's first name or chat title; "" unknown

void messages_update(td_api::Object &update);  // the message updates; anything else is ignored
void messages_write();                         // flush(): the queued rows, inside its transaction
void messages_events();                        // flush(): the `msgs` events, after the commit
void messages_replies();                       // flush(): the replies that wait for the commit
void messages_reset();                         // a new client after a logout: drop what is queued
void messages_close();                         // before db.close(): finalizes the prepared statements
// -1 when there is no row.
int message_kind(std::int64_t chat, std::int64_t id);
// A text's text or a media's caption; nullptr when the kind has none.
const td_api::formattedText *shown_text(const td_api::MessageContent &c);
// A photo's largest size, a video, a voice note...; nullptr when none.
const td_api::file *message_file(const td_api::message &m);
// A view-once photo, video or video note: its row has no picture and no path, and media.get opens it, the one time.
bool opens_once(const td_api::message &m);
// The photo size whose shorter side is at least 400 px (else the largest), or a video, animation or video note
// thumbnail; nullptr when none, and for a view-once message.
const td_api::file *message_preview_file(const td_api::message &m);
// Queues the row for the next flush. local: msg.send's `local`, stored as extra.local so the UI renames exactly.
void messages_queue(const td_api::message &m, const std::string &local = std::string());
// A page, newest first, becomes the chat's rows in [oldest, upper): rows in range missing from the page are deleted.
// Only rows of `topic` (forum topic or comment thread root) are compared; -1 is the whole chat.
void messages_reconcile(std::int64_t chat, std::int64_t topic,
                        const std::vector<td_api::object_ptr<td_api::message>> &page, std::int64_t oldest,
                        std::int64_t upper);
// Written only when the row still holds `source` and the chat's own language, if any, is `lang`; `msgs` only on change.
void messages_translated(std::int64_t chat, std::int64_t id, const std::string &source, const std::string &tr,
                         const std::string &lang);
// Sent after the next flush has committed. Marks dirty.
void queue_reply(std::uint64_t conn, const std::string &id, const std::string &result_json);

bool requests_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// msg.send, media.send, media.album, msg.edit, draft.set (send.cpp).
bool send_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// chat.open, chat.history, chat.newer (history.cpp).
bool history_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// media.get, media.cancel (media.cpp).
void media_clear_opened();  // deletes the self-destructing files media.get handed out (cache/once)
bool media_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// The `media.progress` event, at most every 200 ms; an upload's last one (done = size) is never held back.
void media_progress(const td_api::file &f);
// A message of ours TDLib is sending: its upload is reported by media.progress with `up`.
void upload_watch(const td_api::message &m);
// The message (temporary id) is sent or failed: stop reporting its file.
void upload_forget(std::int64_t chat, std::int64_t message);
// Logged in and "chat" is an int64 string (`unlinked` or `bad_request` otherwise). False after the reply.
bool request_chat(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t &chat);
// A whole decimal int64; false for anything else or an overflow.
bool parse_i64(const std::string &s, std::int64_t &out);
// Absolute and an existing regular file; its size goes in `size`.
bool regular_file(const std::string &path, std::int64_t &size);
void bad_request(std::uint64_t conn, const std::string &id, const std::string &what);
// A message id in the string field `name`. False after the bad_request reply.
bool message_id(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, std::int64_t &out);
// Optional "quote" message id: `reply` is set or stays null. False after the bad_request reply.
bool quote_field(std::uint64_t conn, const std::string &id, td::JsonObject &req,
                 td_api::object_ptr<td_api::InputMessageReplyTo> &reply);
// Optional "topic", from 1 (General is 1); -1 when missing. False after the bad_request reply.
bool topic_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int32_t &topic);
// Optional "thread", a comment thread's root message id; 0 when missing. False after the bad_request reply.
bool thread_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t &thread);
// Both; a request may not carry both (bad_request, false).
bool topic_thread_fields(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int32_t &topic,
                         std::int64_t &thread);
// A number field in lo..hi; `optional`: missing leaves `out` as it is. False after the bad_request reply.
bool number_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, double lo, double hi,
                  bool optional, double &out);
// The same for a whole number.
bool whole_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, std::int64_t lo,
                 std::int64_t hi, bool optional, std::int64_t &out);
// nullptr for no topic (-1); the comment thread when `thread` is given.
td_api::object_ptr<td_api::MessageTopic> topic_object(std::int32_t topic, std::int64_t thread = 0);
// topic -1 and thread 0 mean none. The row is queued (state 0, temporary id); the reply is `{id}`.
void send_content(std::uint64_t conn, const std::string &id, std::int64_t chat, std::int32_t topic, std::int64_t thread,
                  td_api::object_ptr<td_api::InputMessageReplyTo> reply,
                  td_api::object_ptr<td_api::InputMessageContent> content,
                  const std::string &local = std::string());
// TDLib's answer to a send: the message's row is queued and `{id}` (its temporary id) answered after the flush, or the
// td error. local as messages_queue's.
void reply_sent(std::uint64_t conn, const std::string &id, const Obj &o, const std::string &local = std::string());
std::string path_json(const std::string &path);  // {"path": ...}

bool voice_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
bool voice_deadline(std::chrono::steady_clock::time_point &due);  // while recording: when "recording" goes out again
void voice_tick();                                                // that time has come

// At most four TDLib requests at once per msg.translate, and a pause after Telegram refuses for too many.
bool translate_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
void translate_start(int wake_fd);  // keeps the wake fd for the Google request threads
void translate_drain();             // main thread: runs what those threads posted
bool language_code(const std::string &s);  // 2 to 16 bytes of letters and '-'

// Only chats the UI asked about are kept: no fetch for forums it never saw.
bool topics_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
void topics_update(td_api::Object &update);  // updateForumTopicInfo and updateForumTopic; anything else is ignored
void topics_write();                         // flush(): the queued rows, inside its transaction
void topics_events();                        // flush(): the `topics` events, after the commit
void topics_reset();                         // a new client after a logout: drop what is queued
void topics_close();                         // before db.close(): finalizes the prepared statements
// The topic's row is fetched again (topic 0 or less: none).
void topics_note(std::int64_t chat, std::int32_t topic);
void topics_watch(std::int64_t chat);  // keep the chat's topics current
// A mirrored forum's unread count: the sum of its topics' in chats.db; false when the table has none of them (a forum the UI
// never opened: TDLib's chat count stands). The first ask of a run lists the forum's topics again, to start from Telegram's.
bool topics_unread(std::int64_t chat, int &sum);
// done gets the topic's newest message id (0 none) or the error. One fetch per topic at a time; a later ask follows it.
void topics_fetch(std::int64_t chat, std::int32_t topic,
                  std::function<void(const td_api::error *, std::int64_t)> done);
// chats_read for a topic, then a refetch of its row. False when not a mirrored forum.
bool topics_read(std::int64_t chat, std::int32_t topic, std::function<void(const td_api::error *)> done,
                 std::int64_t upto = 0);

// topics_icons.cpp. topic_icon: the picture of a custom emoji when it is known (path "" for an emoji with none); else
// false. topic_icon_want collects an id not asked for yet; topic_icons_ask asks for the collected ones in one call.
bool topic_icon(const std::string &emoji, std::string &path, int &paint);
void topic_icon_want(const std::string &emoji);
void topic_icons_ask();
void topic_icons_reset();
// topics.cpp: the emoji's picture is here: the rows written with that icon get it.
void topics_icon_here(const std::string &emoji, const std::string &path, int paint);
// The sticker's picture (stickers.cpp): its thumbnail if a still image or a TGS, else its own file if a WebP or a TGS.
const td_api::file *sticker_pic(const td_api::sticker &s);

// The chat folders (folders.cpp: the mirror; folders_requests.cpp, folders_shared.cpp: folder.*).
void folders_update(td_api::Object &update);  // updateChatFolders; anything else is ignored
void folders_write();                         // flush(): the rows that differ from the tables, inside its transaction
void folders_events();                        // flush(): the `folders` event, after the commit
void folders_touch();  // what the folders' rule reads changed outside their tables: the event goes with the next flush
void folders_reset();                         // a new client after a logout, db.wipe() done: forget everything
void folders_close();                         // before db.close(): finalizes the prepared statements
int folders_main_position();                  // the place of All chats among the folders, as TDLib last said
void folders_conn_closed(std::uint64_t conn);  // a connection went away: its recommended folders with it
// chatListFolder for a folder's id (1 or more), chatListMain for 0.
td_api::object_ptr<td_api::ChatList> chat_list_of(std::int64_t folder);
// folder.* (folders_requests.cpp, folders_shared.cpp).
bool folders_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
bool folders_shared_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// A "folder" field: a whole number from 1 (a folder's id); `optional` leaves `folder` as it is when missing. False after
// the bad_request reply.
bool folder_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t &folder,
                  bool optional = false);
// An array of chat keys (strings) in the field `name`; missing is [] unless `required`. False after the bad_request reply.
bool chat_keys_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, bool required,
                     std::vector<std::int64_t> &out);
// Answers the td error of a call on a folder: `not_found` when TDLib has no such folder, else `td`.
void folder_failed(std::uint64_t conn, const std::string &id, const td_api::error &e);
// {chats: [{jid, name, kind}, …]} for a Chats answer.
std::string chat_refs_json(const std::vector<std::int64_t> &chats);

bool profile_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);

bool stickers_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);

bool sessions_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);

bool pages_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// Closes a secret chat, clears a private chat's history, leaves a group. conn 0 answers nothing.
void chat_delete(std::uint64_t conn, const std::string &id, std::int64_t chat);
// The chat's user, basic group or supergroup (a channel when `channel`); 0 when the chat is not that.
std::int64_t person_of(const td_api::chat &c);
std::int64_t basic_group_of(const td_api::chat &c);
std::int64_t supergroup_of(const td_api::chat &c, bool channel);
// A positive id is a user's: createPrivateChat (force, no network) gives a chat not opened yet; getChat otherwise.
td_api::object_ptr<td_api::Function> chat_lookup(std::int64_t chat);
// A chat TDLib does not know is answered `bad_chat`.
void with_chat(std::uint64_t conn, const std::string &id, std::int64_t chat,
               std::function<void(const td_api::chat &)> next);

bool manage_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// search.chats, search.messages, search.recentAdd, search.recentClear (search.cpp).
bool search_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// shared.list, shared.counts (shared.cpp).
bool shared_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// invite.info, invite.accept, link.open, group.join (invites.cpp).
bool invites_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// chat.export (export.cpp).
bool export_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// manage.cpp's replies, shared with search.cpp, invites.cpp and export.cpp: a td error answered as `td`.
void manage_td_failed(std::uint64_t conn, const std::string &id, const td_api::error &e);
bool manage_has(const td_api::error &e, const char *part);  // the error's message holds `part`
// An error of ours, worded as the td error is: TDLib's code and message.
void manage_refuse(std::uint64_t conn, const std::string &id, const char *code, const td_api::error &e);

bool account_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);

// contact.lookup, contacts.rows, and our rows on a contact's page in the phone's Contacts (contact_rows.cpp).
bool rows_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// The digits of a number saved with + or 00, without the 00; "" for one saved without its country code.
std::string international_digits(const std::string &saved);
void rows_show();           // tells Contacts which rows are ours; nothing without the addon
void rows_hiding(bool on);  // whether "Sync contacts" is on: only then do we know who is not on Telegram. Off drops the list
// The numbers (digits, international) an import found nobody for: they get no rows, unless TDLib knows the number by now.
void rows_absent(const std::vector<std::string> &numbers);
void rows_reset();  // the logout: no rows, no list

// Blocking; writes `to`.part and renames it when whole; mode 0644.
bool copy_file(const std::string &from, const std::string &to);

struct DataPrefs {
  std::string auto_net = "wifi";  // where automatic download is allowed: none, wifi or all
  bool auto_photos = true;
  int auto_video_mb = 15;  // videos and GIFs up to this size; 0 never
  int auto_file_mb = 3;    // documents and audio files up to this size; 0 never
  bool gallery_private = false, gallery_groups = false, gallery_channels = false;  // save photos and videos to the gallery
  int keep_mb = 2048;  // the cap on TDLib's downloaded media; 0 no limit
};

bool data_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
void data_update(td_api::Object &update);  // updateNewMessage and updateFile; the rest is ignored
void data_reset();                         // a new client after a logout: forget the downloads under way
void data_network_changed();               // stop downloads the network or autoNet does not allow
bool data_deadline(std::chrono::steady_clock::time_point &due);  // while media is capped: the next pruning
void data_tick();                                                // that time has come
// Only an incoming photo or video whose chat kind is switched on, and not copied yet.
void gallery_save(const td_api::message &m, const std::string &path);
// The copy in the phone's shared folders (new or existing): Downloads for a document, audio file or voice note, Pictures
// or Videos under Tengram for a photo or video; "" for a sticker and the like, a secret, protected or self-destructing
// message, or a failed copy.
std::string save_copy(const td_api::message &m, const std::string &path);

void mode_init();                                                    // read prefs.json
bool mode_request(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
bool mode_app_shown();               // the app itself, not the Hub card, is on screen: a call opens its call screen
const std::string &mode_ringtone();  // the chosen ringtone's path, "" for the stock one
void mode_conn_closed(std::uint64_t conn);  // an authenticated connection went away: its fullscreen with it
void mode_conn_changed();                   // the UI may have come to the front or left it
void mode_ready();                          // the link became ready
void mode_evaluate();                       // the link left ready, or anything else that changes what is wanted
void mode_reset();                          // a new client after a logout: the network is on, no sync
void mode_note_update();                    // an update of any kind came
void mode_note_request();  // a client's request came: the network is needed at once
void mode_connection(bool ready);           // TDLib's connection state changed
void mode_update(td_api::Object &update);   // updateUserStatus of our own account
void mode_network(bool available, bool wifi);  // the system's network: none, Wi-Fi or mobile data
void mode_screen(bool on);                  // the device is unlocked, its screen on, or locked, its screen off
bool mode_notify_preview();
bool mode_hub_delete_chat();
const std::string &mode_language();         // as the UI sent it; "" until it did
std::string mode_base_language();           // lower case, up to any '-' or '_': "pt" for "pt-BR"
const std::string &mode_google_key();       // "" for none. Never log it
const DataPrefs &mode_data_prefs();
bool mode_auto_download_ok();               // the system's network is one that autoNet allows
bool mode_screen_on();                      // false while the device is locked: no automatic download starts then
bool mode_ui_shows(std::int64_t chat);      // a UI in front has this chat open
bool mode_deadline(std::chrono::steady_clock::time_point &due);  // the next sync, or the end of the running one
void mode_tick();                           // the deadline has passed

void notifier_init();                                  // opens the Hub, reads hub.json
bool notifier_active();                                // the Hub opened: TDLib is asked for notifications
void notifier_update(td_api::Object &update);          // the notification updates; anything else is ignored
void notifier_reset();                                 // a logout: everything is forgotten
void notifier_action(const std::string &action, std::int64_t chat);  // "read", "unread" or "delete", from a Hub item
void notifier_prior_read(std::int64_t cutoff_ms);      // the Hub's Mark Prior Read: reads the chats up to that time
bool notifier_deadline(std::chrono::steady_clock::time_point &due);  // while chats wait to be read: the next one
void notifier_tick();                                  // that time has come: reads one
void notifier_call_action(const std::string &action, std::int64_t chat, std::int64_t msg);  // the same, on a finished call's item
void notifier_call(std::int64_t chat, bool ringing, bool video, bool alert);  // puts the incoming call item in the Hub, or takes it out

// --service only: navigator and network status events from a thread of its own.
void bb10_start(int wake_fd);  // the thread writes to wake_fd when it has something: main calls bb10_drain()
void bb10_drain();

// One call at a time.
void calls_post(std::function<void()> f);  // from any thread: runs f on the main thread
void calls_start(int wake_fd);              // registers the tgcalls versions; keeps the wake fd for its threads
void calls_drain();                         // main thread: runs what tgcalls' threads posted
void calls_update(td_api::Object &update);  // updateCall, updateNewCallSignalingData; anything else is ignored
bool calls_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
bool calls_live();                          // a call is ringing, being placed or under way: the network must stay on
bool calls_audio_wanted(const std::string &call_id);  // the audio link's hello names the live call
void calls_audio_attach(int fd);                      // after its ok reply: the call owns the fd
bool calls_video_wanted(const std::string &call_id);  // the same for the video link's hello
void calls_video_attach(int fd);                      // after its ok reply: the call owns the fd
void calls_hello();                                   // a connection said hello: it gets the live call's event, if any

void location_start(int wake_fd);              // keeps the wake fd for the position thread
void location_drain();                         // main thread: runs what that thread posted
void location_update(td_api::Object &update);  // updateActiveLiveLocationMessages, updateMessageContent of one of ours, updateMessageLiveLocationViewed
bool location_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
void location_reset();                         // a new client after a logout: nothing is shared, nobody waits
void location_hello();                         // a connection said hello: it gets the `live` event while ours run
bool location_live();                          // a live location of ours runs: the network must stay on
// A location.stop still waiting for Telegram: at is when it was asked.
bool location_stopping(std::int64_t chat, std::int64_t id, std::int64_t &at);
// <data>/cache/maps/<lat>_<lon>.png in micro-degrees; present once media.get with preview fetched it.
std::string map_path(double lat, double lon);
// Fetches the map picture into map_path, rewrites the row (extra.preview), answers {path}.
void location_map(std::uint64_t conn, const std::string &id, const td_api::message &m);

// Main thread only; the tone plays on a thread of its own.
void ring_start(std::int64_t chat, bool video);  // a tone already playing is stopped first
void ring_stop(std::int64_t chat);   // the tone ends, the item goes. Safe if nothing rings
bool ring_deadline(std::chrono::steady_clock::time_point &due);  // false: no item waits for its tone
void ring_tick();

// TDLib counts a chat's opens; each connection holds at most one (the app and the Hub card are two), so one UI's close
// never closes the chat under the other, and a UI that asks twice still gives one.
void live_open(std::uint64_t conn, std::int64_t chat);   // chat.open sends openChat: the chat is open for this connection
bool live_has(std::uint64_t conn, std::int64_t chat);    // this connection holds an open of the chat
bool live_close(std::uint64_t conn, std::int64_t chat);  // chat.close: true when it held one, which TDLib must close
void live_conn_closed(std::uint64_t conn);               // a connection went away: each open it held is closed
void live_reset();                                       // a new client after a logout
void live_update(td_api::Object &update);                // updateChatAction, updateUser, updateUserStatus
bool live_is_open(std::int64_t chat);                    // between a chat.open and its chat.close, on any connection

// A bot request that names a button (bots.cpp's press fields, bots_share.cpp's too).
struct Press {
  std::uint64_t conn = 0;
  std::string id;
  std::int64_t chat = 0, msg = 0, row = 0, col = 0;
  std::string text;
};
// Fetches the press's message again and gives `next` its reply keyboard's button; `changed` when it is not there now.
void with_reply_button(const Press &p, std::function<void(const td_api::message &, const td_api::keyboardButton &)> next);
// bot.share and bot.share.options (bots_share.cpp), after bots.cpp has read the press. users and to: bot.share's fields.
void bot_share(const Press &p, const std::vector<std::int64_t> &users, std::int64_t to);
void bot_share_options(const Press &p);
// A list of people as contacts.list gives it, the JSON array of {jid, name, photo?} by name: handed to `use`, and after it
// the photos of those that lack one are asked for.
void people_list(const std::vector<std::int64_t> &users, const std::function<void(const std::string &)> &use);

// bot.press, bot.login, bot.start, bot.keyboard.done, bot.phone, bot.share, bot.share.options (bots.cpp).
bool bots_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);
// The `bot` and `keyboard` events (bots_events.cpp): updateChatReplyMarkup and the full infos of users, basic groups and
// supergroups; anything else is ignored.
void bots_update(td_api::Object &update);
void bots_open(std::int64_t chat);  // chat.open succeeded: the `bot` and `keyboard` events, for a chat that has them
// The keyboards as the UI has them: web app, buy and game buttons (a reply keyboard's web app and request-managed-bot
// ones) are left out, and a row left empty goes. A press's (row, col) are positions in these.
std::vector<std::vector<const td_api::inlineKeyboardButton *>> inline_rows(const td_api::replyMarkupInlineKeyboard &kb);
std::vector<std::vector<const td_api::keyboardButton *>> reply_rows(const td_api::replyMarkupShowKeyboard &kb);
// bot.inline, bot.inline.send and the `inline.thumb` event (bots_inline.cpp).
bool bots_inline_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req);

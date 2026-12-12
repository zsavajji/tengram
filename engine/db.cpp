#include "engine.h"

#include "td/db/DbKey.h"
#include "td/utils/misc.h"

#include <unistd.h>

#include <cstdio>

namespace {

bool ok(td::Status s, const char *what) {
  if (s.is_error()) {
    say("chats.db: %s: %s", what, s.message().c_str());
    return false;
  }
  return true;
}

// The 32 key bytes from 64 hex characters; "" when the file is missing or malformed.
std::string read_key(const std::string &path) {
  std::FILE *f = std::fopen(path.c_str(), "r");
  if (!f) {
    return "";
  }
  char buf[80];
  std::size_t n = std::fread(buf, 1, sizeof buf, f);
  std::fclose(f);
  while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) {
    --n;
  }
  auto raw = td::hex_decode(td::Slice(buf, n));
  return n == 64 && raw.is_ok() ? raw.move_as_ok() : "";
}

// Added columns come last, where ALTER TABLE puts them in a migrated file, in case the UI reads by position.
// The DROP removes the table SqliteDb::change_key leaves in a database it has just encrypted.
const char *const kSchema = R"(
DROP TABLE IF EXISTS encryption_dummy_table;
CREATE TABLE chats(
  jid TEXT PRIMARY KEY,
  kind INTEGER NOT NULL,
  name TEXT,
  photo TEXT,
  last_ts INTEGER, last_preview TEXT, last_out INTEGER, last_state INTEGER,
  unread INTEGER NOT NULL DEFAULT 0,
  muted_until INTEGER NOT NULL DEFAULT 0,
  pinned INTEGER NOT NULL DEFAULT 0,
  archived INTEGER NOT NULL DEFAULT 0,
  read_inbox INTEGER NOT NULL DEFAULT 0,
  forum INTEGER NOT NULL DEFAULT 0,
  secret INTEGER NOT NULL DEFAULT 0,
  mentions INTEGER NOT NULL DEFAULT 0,
  mentions_off INTEGER NOT NULL DEFAULT 0,
  reactions INTEGER NOT NULL DEFAULT 0,
  translate TEXT NOT NULL DEFAULT '',
  draft TEXT,
  bot INTEGER NOT NULL DEFAULT 0);
CREATE TABLE messages(
  chat TEXT NOT NULL, id TEXT NOT NULL,
  ts INTEGER NOT NULL,
  out INTEGER NOT NULL, state INTEGER NOT NULL,
  sender TEXT, sender_name TEXT,
  kind INTEGER NOT NULL, text TEXT,
  quote_id TEXT, quote_preview TEXT,
  edited INTEGER NOT NULL DEFAULT 0,
  deleted INTEGER NOT NULL DEFAULT 0,
  duration INTEGER, waveform BLOB, media TEXT, media_state INTEGER NOT NULL DEFAULT 0,
  played INTEGER NOT NULL DEFAULT 0,
  thumb BLOB, width INTEGER, height INTEGER, size INTEGER, path TEXT,
  extra TEXT,
  starred INTEGER NOT NULL DEFAULT 0,
  sig INTEGER,
  topic INTEGER NOT NULL DEFAULT 0,
  tr TEXT, tr_lang TEXT,
  PRIMARY KEY(chat, id));
CREATE INDEX messages_by_time ON messages(chat, ts);
CREATE INDEX messages_by_kind ON messages(kind, ts);
CREATE TABLE engine_state(key TEXT PRIMARY KEY, value INTEGER NOT NULL);
)";

const char *const kTopics = R"(
CREATE TABLE topics(
  chat TEXT NOT NULL, topic INTEGER NOT NULL,
  name TEXT,
  color INTEGER,
  general INTEGER, pinned INTEGER, closed INTEGER, hidden INTEGER,
  ord TEXT,
  unread INTEGER, mentions INTEGER, read_inbox INTEGER,
  last_id TEXT, last_ts INTEGER, last_preview TEXT, last_out INTEGER,
  muted_until INTEGER,
  PRIMARY KEY(chat, topic));
CREATE INDEX messages_by_topic ON messages(chat, topic, ts);
)";

// ALTERs, not columns of kTopics: migrate_3_to_4 makes the table from kTopics and later migrations add these.
const char *const kTopicReactions = "ALTER TABLE topics ADD COLUMN reactions INTEGER NOT NULL DEFAULT 0";
const char *const kTopicDraft = "ALTER TABLE topics ADD COLUMN draft TEXT";

// ALTERs, as above: the columns the folders' rules sort by, and a topic's icon.
const char *const kChatPeer = "ALTER TABLE chats ADD COLUMN peer TEXT";
const char *const kPeopleContact = "ALTER TABLE people ADD COLUMN contact INTEGER NOT NULL DEFAULT 0";
const char *const kTopicIcon = R"(
ALTER TABLE topics ADD COLUMN icon_id TEXT;
ALTER TABLE topics ADD COLUMN icon TEXT;
ALTER TABLE topics ADD COLUMN icon_paint INTEGER NOT NULL DEFAULT 0;
)";

// user: decimal id as in messages.sender; color: 0 to 6 as user_color; photo: local path, NULL until downloaded.
// The UI joins it to messages so a group opens with its final colours and pictures.
const char *const kPeople = R"(
CREATE TABLE people(user TEXT PRIMARY KEY, color INTEGER NOT NULL, photo TEXT);
)";

// folder_members is TDLib's DialogFilter::need_dialog over the chats rows: keep the two equivalent.
const char *const kFolders = R"(
CREATE TABLE folders(
  id INTEGER PRIMARY KEY, pos INTEGER NOT NULL, name TEXT NOT NULL,
  color INTEGER NOT NULL DEFAULT -1, shareable INTEGER NOT NULL DEFAULT 0, links INTEGER NOT NULL DEFAULT 0,
  contacts INTEGER NOT NULL DEFAULT 0, non_contacts INTEGER NOT NULL DEFAULT 0, bots INTEGER NOT NULL DEFAULT 0,
  groups INTEGER NOT NULL DEFAULT 0, channels INTEGER NOT NULL DEFAULT 0,
  no_muted INTEGER NOT NULL DEFAULT 0, no_read INTEGER NOT NULL DEFAULT 0, no_archived INTEGER NOT NULL DEFAULT 0);
CREATE TABLE folder_chats(
  folder INTEGER NOT NULL, chat TEXT NOT NULL, how INTEGER NOT NULL, pin INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY(folder, chat));
CREATE VIEW folder_members AS
SELECT f.id AS folder, c.jid AS chat, COALESCE(fc.pin, 0) AS pin
FROM folders f
JOIN chats c
LEFT JOIN folder_chats fc ON fc.folder = f.id AND fc.chat = c.jid
LEFT JOIN folder_chats fp ON fp.folder = f.id AND c.secret != 0 AND fp.chat = c.peer
LEFT JOIN people p ON c.kind = 0 AND p.user = COALESCE(c.peer, c.jid)
WHERE CASE
  WHEN fc.how = 1 THEN 1
  WHEN fc.how = 0 THEN 0
  WHEN fp.how = 1 THEN 1
  WHEN fp.how = 0 THEN 0
  WHEN c.mentions = 0 AND f.no_muted != 0 AND c.muted_until > CAST(strftime('%s', 'now') AS INTEGER) THEN 0
  WHEN c.mentions = 0 AND f.no_read != 0 AND c.unread = 0 THEN 0
  WHEN f.no_archived != 0 AND c.archived != 0 THEN 0
  WHEN c.kind = 3 THEN f.channels
  WHEN c.kind = 1 THEN f.groups
  WHEN c.bot != 0 THEN f.bots
  WHEN p.contact = 1 THEN f.contacts
  ELSE f.non_contacts END != 0;
)";

}  // namespace

// From <dir>/db.key, or made from /dev/random at the first launch (`fresh`).
bool load_db_key(const std::string &dir, bool &fresh) {
  const std::string path = dir + "/db.key";
  fresh = false;
  db_key = read_key(path);
  if (!db_key.empty()) {
    return true;
  }
  db_key.resize(32);
  std::FILE *f = std::fopen("/dev/random", "r");
  const bool got = f && std::fread(&db_key[0], 1, db_key.size(), f) == db_key.size();
  if (f) {
    std::fclose(f);
  }
  if (!got || !write_file(path, td::hex_encode(db_key))) {
    say("cannot make the database key (%s from /dev/random, then %s)", got ? "32 bytes" : "nothing", path.c_str());
    db_key.clear();
    return false;
  }
  fresh = true;
  say("made the database key");
  return true;
}

bool Db::open(const std::string &dir, bool fresh_key) {
  path_ = dir + "/chats.db";
  if (fresh_key && access(path_.c_str(), F_OK) == 0) {
    say("chats.db is older than the key: deleting it");
    ok(td::SqliteDb::destroy(path_), "destroy");
  }
  if (try_open(db_key)) {
    return true;
  }
  say("chats.db: deleting it and starting again");
  ok(td::SqliteDb::destroy(path_), "destroy");
  return try_open(db_key);
}

bool Db::try_open(const std::string &raw_key) {
  // change_key, not open_with_key: only it can create the file.
  auto r = td::SqliteDb::change_key(path_, true, td::DbKey::raw_key(raw_key), td::DbKey::empty());
  if (r.is_error()) {
    say("chats.db: open: %s", r.error().message().c_str());
    return false;
  }
  db_ = r.move_as_ok();
  if (!exec("PRAGMA journal_mode=WAL") || !exec("PRAGMA synchronous=NORMAL") || !exec("PRAGMA cache_size=-1024")) {
    db_.close();
    return false;
  }
  auto v = db_.user_version();
  if (v.is_error() || (v.ok() != 0 && v.ok() != 2 && v.ok() != 3 && v.ok() != 4 && v.ok() != 5 && v.ok() != 6 &&
                         v.ok() != 7 && v.ok() != 8 && v.ok() != 9 && v.ok() != 10 && v.ok() != 11 && v.ok() != 12 && v.ok() != 13)) {
    say("chats.db: user_version %d is not ours", v.is_ok() ? v.ok() : -1);
    db_.close();
    return false;
  }
  if ((v.ok() == 0 && !create_schema()) || (v.ok() == 2 && !migrate_2_to_3()) ||
      ((v.ok() == 2 || v.ok() == 3) && !migrate_3_to_4()) ||
      ((v.ok() == 2 || v.ok() == 3 || v.ok() == 4) && !migrate_4_to_5()) ||
      ((v.ok() == 2 || v.ok() == 3 || v.ok() == 4 || v.ok() == 5) && !migrate_5_to_6()) ||
      ((v.ok() == 2 || v.ok() == 3 || v.ok() == 4 || v.ok() == 5 || v.ok() == 6) && !migrate_6_to_7()) ||
      ((v.ok() >= 2 && v.ok() <= 7) && !migrate_7_to_8()) || ((v.ok() >= 2 && v.ok() <= 8) && !migrate_8_to_9()) ||
      ((v.ok() >= 2 && v.ok() <= 9) && !migrate_9_to_10()) ||
      ((v.ok() >= 2 && v.ok() <= 10) && !migrate_10_to_11()) || ((v.ok() >= 2 && v.ok() <= 11) && !migrate_11_to_12()) ||
      ((v.ok() >= 2 && v.ok() <= 12) && !migrate_12_to_13())) {
    db_.close();
    return false;
  }
  return true;
}

bool Db::create_schema() {
  // user_version inside the transaction: a crash leaves nothing or all of it. The migrations do the same.
  return ok(db_.begin_write_transaction(), "begin") && exec(kSchema) && exec(kTopics) && exec(kTopicReactions) && exec(kTopicDraft) && exec(kPeople) &&
         exec(kChatPeer) && exec(kPeopleContact) && exec(kTopicIcon) && exec(kFolders) &&
         ok(db_.set_user_version(13), "user_version") && ok(db_.commit_transaction(), "commit");
}

// A failed migration closes the file; open() then deletes it and starts again.
bool Db::migrate_2_to_3() {
  return ok(db_.begin_write_transaction(), "begin") &&
         exec("ALTER TABLE chats ADD COLUMN read_inbox INTEGER NOT NULL DEFAULT 0") &&
         ok(db_.set_user_version(3), "user_version") && ok(db_.commit_transaction(), "commit");
}

// The messages go: rows without a topic would never show in a forum's topic pages. chat.open refills them.
bool Db::migrate_3_to_4() {
  return ok(db_.begin_write_transaction(), "begin") &&
         exec("ALTER TABLE chats ADD COLUMN forum INTEGER NOT NULL DEFAULT 0") &&
         exec("ALTER TABLE messages ADD COLUMN topic INTEGER NOT NULL DEFAULT 0") && exec(kTopics) &&
         exec("DELETE FROM messages") &&
         ok(db_.set_user_version(4), "user_version") && ok(db_.commit_transaction(), "commit");
}

// Reactions and poll votes live in messages.extra; old rows get them when next rewritten (the extra changes the sig).
bool Db::migrate_4_to_5() {
  return ok(db_.begin_write_transaction(), "begin") &&
         exec("DROP TABLE IF EXISTS reactions; DROP TABLE IF EXISTS poll_votes") &&
         ok(db_.set_user_version(5), "user_version") && ok(db_.commit_transaction(), "commit");
}

// 0 is right for every row: secret chats were off before version 6, so no chat in the file is one.
bool Db::migrate_5_to_6() {
  return ok(db_.begin_write_transaction(), "begin") &&
         exec("ALTER TABLE chats ADD COLUMN secret INTEGER NOT NULL DEFAULT 0") &&
         ok(db_.set_user_version(6), "user_version") && ok(db_.commit_transaction(), "commit");
}

// Starts empty: a user's row is written when TDLib first reports them; until then the UI uses the hash colour.
bool Db::migrate_6_to_7() {
  return ok(db_.begin_write_transaction(), "begin") && exec(kPeople) && ok(db_.set_user_version(7), "user_version") &&
         ok(db_.commit_transaction(), "commit");
}

// Rows keep 0 until rewritten; the next start rewrites every chat whose count is not 0.
bool Db::migrate_7_to_8() {
  return ok(db_.begin_write_transaction(), "begin") &&
         exec("ALTER TABLE chats ADD COLUMN mentions INTEGER NOT NULL DEFAULT 0") &&
         ok(db_.set_user_version(8), "user_version") && ok(db_.commit_transaction(), "commit");
}

// chats.mentions counts whatever mentions_off says; reactions are the unread reactions to our messages. Chat rows are
// rewritten at the next start, topic rows when the forum's topics are next listed.
bool Db::migrate_8_to_9() {
  return ok(db_.begin_write_transaction(), "begin") &&
         exec("ALTER TABLE chats ADD COLUMN mentions_off INTEGER NOT NULL DEFAULT 0") &&
         exec("ALTER TABLE chats ADD COLUMN reactions INTEGER NOT NULL DEFAULT 0") && exec(kTopicReactions) &&
         ok(db_.set_user_version(9), "user_version") && ok(db_.commit_transaction(), "commit");
}

// tr and tr_lang: NULL until translated. chats.translate: the incoming messages' language, '' off.
bool Db::migrate_9_to_10() {
  return ok(db_.begin_write_transaction(), "begin") && exec("ALTER TABLE messages ADD COLUMN tr TEXT") &&
         exec("ALTER TABLE messages ADD COLUMN tr_lang TEXT") &&
         exec("ALTER TABLE chats ADD COLUMN translate TEXT NOT NULL DEFAULT ''") &&
         ok(db_.set_user_version(10), "user_version") && ok(db_.commit_transaction(), "commit");
}

// Drafts, NULL for none: rewritten at the next start for chats, at the next fetch for topics.
bool Db::migrate_10_to_11() {
  return ok(db_.begin_write_transaction(), "begin") && exec("ALTER TABLE chats ADD COLUMN draft TEXT") && exec(kTopicDraft) &&
         ok(db_.set_user_version(11), "user_version") && ok(db_.commit_transaction(), "commit");
}

// chats.bot, 1 for a bot's private chat: 0 until the row is next written, which the next start does for every bot's chat
// (the row read back differs from the chat's).
bool Db::migrate_11_to_12() {
  return ok(db_.begin_write_transaction(), "begin") && exec("ALTER TABLE chats ADD COLUMN bot INTEGER NOT NULL DEFAULT 0") &&
         ok(db_.set_user_version(12), "user_version") && ok(db_.commit_transaction(), "commit");
}

// peer, contact and the icons are empty until the rows are written again; chatlist_complete goes so that the next start
// loads every chat again and gives each row its peer and each person their contact.
bool Db::migrate_12_to_13() {
  return ok(db_.begin_write_transaction(), "begin") && exec(kChatPeer) && exec(kPeopleContact) && exec(kTopicIcon) &&
         exec(kFolders) && exec("DELETE FROM engine_state WHERE key = 'chatlist_complete'") &&
         ok(db_.set_user_version(13), "user_version") && ok(db_.commit_transaction(), "commit");
}

void Db::close() {
  in_tx_ = false;
  db_.close();
}

bool Db::exec(const char *sql) {
  return ok(db_.exec(td::CSlice(sql)), "exec");
}

td::SqliteStatement Db::prepare(const char *sql) {
  auto r = db_.get_statement(td::CSlice(sql));
  if (r.is_error()) {
    say("chats.db: prepare: %s", r.error().message().c_str());
    return {};
  }
  return r.move_as_ok();
}

void Db::begin() {
  if (!in_tx_ && ok(db_.begin_write_transaction(), "begin")) {
    in_tx_ = true;
  }
}

void Db::commit() {
  if (in_tx_) {
    in_tx_ = false;
    ok(db_.commit_transaction(), "commit");
  }
}

void Db::wipe() {
  begin();
  exec("DELETE FROM chats; DELETE FROM messages; DELETE FROM topics; DELETE FROM people; DELETE FROM folders; DELETE FROM folder_chats; DELETE FROM engine_state");
  commit();
}

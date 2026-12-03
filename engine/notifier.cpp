// The notifier. TDLib decides what deserves a notification (mutes, mentions in muted chats, silent messages,
// messages read on another device, the delay while another device is active). This mirrors its notification
// groups into the Hub, one item per chat, through hub.h. hub.json records what is already in the Hub, because
// the Hub keeps its items when the engine restarts.

#include "engine.h"
#include "hub.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

struct ChatState {
  int total[2] = {0, 0};  // its Messages group and its Mentions group
  bool has_item = false;  // the Hub has an item for the chat
  int unread = 0;         // what that item says, with its title, body and time (hub.json: only whether it is 0)
  std::string title, body;
  std::int64_t ts_ms = 0;
};

std::map<std::int64_t, ChatState> chats;
bool usable = false;  // the Hub opened
bool account = false;
// The Hub keeps an account's icon from when it was added: a new glyph shows only on an account added again. hub.json
// says which glyph its account has; another number re-adds the account once (the inverted glyphs, 2026-11-17).
// Re-adding isn't enough: the Hub caches the picture by file name (the old grey one stayed, the lock screen showed
// the new), so a new glyph also needs a new file name (hub_account2.png, glyph 3; 2026-11-18).
// The items' glyphs too: they kept the old plane (hub_read2.png, hub_unread2.png, glyph 4; 2026-11-18).
// The Hub also keeps the account's target name from its first registration, so glyph 5 re-adds the account for its new
// target name (the service, for Mark Prior Read; 2026-12-01). It also drops our own Delete action, which the Hub
// shows as a second Delete: item actions are fixed when the account is added (2026-12-01).
// The same re-add brings the envelope icons of Mark as read and Mark as unread (markread_action.png; 2026-12-01).
// Those actions' titles are in the phone's language when the account is added, and the Hub keeps them: hub.json also
// says which base language they are in, and another language re-adds the account too.
constexpr int kGlyph = 5;
int glyph = 0;
std::string lang;  // the base language of the account's action titles (mode_base_language() when it was added)
std::set<std::string> other_types;  // group types we have logged and ignore
std::deque<std::int64_t> prior;     // chats a Mark Prior Read still has to read, one Hub call each
std::chrono::steady_clock::time_point next_prior;

std::string path() {
  return data_dir + "/hub.json";
}

// A lost Hub (hub_lost) is written as forgotten: no account, no items, so the next start adds the account again.
void save() {
  static const std::map<std::int64_t, ChatState> none;
  const bool lost = hub_lost();
  std::vector<std::int64_t> with_item, read;
  for (const auto &entry : lost ? none : chats) {  // two lvalues: no copy
    if (entry.second.has_item) {
      with_item.push_back(entry.first);
      if (entry.second.unread == 0) {
        read.push_back(entry.first);
      }
    }
  }
  const std::string json = td::json_encode<std::string>(td::json_object([&](auto &o) {
    o("account", td::JsonBool(account && !lost));
    o("glyph", glyph);
    o("lang", lang);
    o("chats", td::json_array(with_item, [](std::int64_t id) { return std::to_string(id); }));
    o("read", td::json_array(read, [](std::int64_t id) { return std::to_string(id); }));  // their items show read
  }));
  const std::string tmp = path() + ".tmp";
  if (!write_file(tmp, json) || rename(tmp.c_str(), path().c_str()) < 0) {
    say("cannot write %s", path().c_str());
  }
}

void load() {
  std::ifstream in(path());
  std::stringstream text;
  text << in.rdbuf();
  std::string json = text.str();
  auto parsed = td::json_decode(td::MutableSlice(json));
  if (parsed.is_error() || parsed.ok_ref().type() != td::JsonValue::Type::Object) {
    return;
  }
  auto &obj = parsed.ok_ref().get_object();
  td::JsonValue has_account, list;
  account = optional_field(obj, "account", td::JsonValue::Type::Boolean, has_account) == 1 &&
            has_account.get_boolean();
  td::JsonValue has_glyph;
  glyph = optional_field(obj, "glyph", td::JsonValue::Type::Number, has_glyph) == 1
              ? std::atoi(has_glyph.get_number().str().c_str())
              : 0;
  td::JsonValue has_lang;
  lang = optional_field(obj, "lang", td::JsonValue::Type::String, has_lang) == 1 ? has_lang.get_string().str() : "";
  // An item not in "read" (any item, in a hub.json older than "read") may show unread: 1 until the start says.
  if (optional_field(obj, "chats", td::JsonValue::Type::Array, list) == 1) {
    for (const td::JsonValue &item : list.get_array()) {
      if (item.type() == td::JsonValue::Type::String) {
        ChatState &s = chats[std::strtoll(item.get_string().str().c_str(), nullptr, 10)];
        s.has_item = true;
        s.unread = 1;
      }
    }
  }
  if (optional_field(obj, "read", td::JsonValue::Type::Array, list) == 1) {
    for (const td::JsonValue &item : list.get_array()) {
      if (item.type() == td::JsonValue::Type::String) {
        auto it = chats.find(std::strtoll(item.get_string().str().c_str(), nullptr, 10));
        if (it != chats.end()) {
          it->second.unread = 0;
        }
      }
    }
  }
  say("hub: account %s, %zu items from the last run", account ? "known" : "not added", chats.size());
}

// 0 for a Messages group, 1 for Mentions, -1 for the others (a call's), logged once each. A new secret chat's group is
// the chat's Messages group under another type (MessagesManager.cpp: message_notification_group_), so it counts as 0:
// its one notification says "New secret chat" (body_of), and the first message of the chat replaces it.
int group_index(const td_api::NotificationGroupType *type) {
  if (type && (type->get_id() == td_api::notificationGroupTypeMessages::ID ||
               type->get_id() == td_api::notificationGroupTypeSecretChat::ID)) {
    return 0;
  }
  if (type && type->get_id() == td_api::notificationGroupTypeMentions::ID) {
    return 1;
  }
  if (other_types.insert(type ? type_name(*type) : "none").second) {
    say("hub: notification groups of type %s are ignored", type ? type_name(*type).c_str() : "none");
  }
  return -1;
}

// The newest of some notifications, nullptr for none.
const td_api::notification *newest(const std::vector<td_api::object_ptr<td_api::notification>> &list) {
  const td_api::notification *best = nullptr;
  for (const auto &n : list) {
    if (n && (!best || n->date_ >= best->date_)) {
      best = n.get();
    }
  }
  return best;
}

// A column of the chat's row in chats.db, "" when there is none. The mirror in memory is empty for the first seconds
// of a run (and holds only the chats TDLib has sent since), while the last run's items are rewritten at once: every
// one said "Telegram / New message" after an engine restart (the user, 2026-11-17).
std::string stored(std::int64_t chat, const char *sql) {
  const std::string jid = std::to_string(chat);  // bound by reference: it must outlive the step
  auto s = db.prepare(sql);
  if (s.empty() || s.bind_string(1, jid).is_error() || s.step().is_error() || !s.has_row() ||
      s.view_datatype(0) == td::SqliteStatement::Datatype::Null) {
    return "";
  }
  return s.view_string(0).str();
}

// A secret chat's content is never in a notification, as in Telegram's apps.
bool secret_chat(std::int64_t chat) {
  ChatBrief brief = {};
  if (chat_brief(chat, brief)) {
    return brief.secret != 0;
  }
  const std::string value = stored(chat, "SELECT CAST(secret AS TEXT) FROM chats WHERE jid = ?1");  // read as text
  return !value.empty() && value != "0";
}

// What the item says: the chat list's preview of the message, or a fixed line when the preview is not wanted or the
// chat is a secret one. A new secret chat's notification says so.
std::string body_of(const td_api::notification *n) {
  const std::int32_t type = n && n->type_ ? n->type_->get_id() : 0;
  if (type == td_api::notificationTypeNewSecretChat::ID) {
    return "New secret chat";
  }
  if (type == td_api::notificationTypeNewMessage::ID && mode_notify_preview()) {
    const auto &t = static_cast<const td_api::notificationTypeNewMessage &>(*n->type_);
    if (t.show_preview_ && t.message_ && !secret_chat(t.message_->chat_id_)) {
      return message_preview(*t.message_);
    }
  }
  return "New message";
}

std::string title_of(std::int64_t chat) {
  std::string title = chat_title(chat);
  if (title.empty()) {
    title = stored(chat, "SELECT name FROM chats WHERE jid = ?1");
  }
  return title.empty() ? "Telegram" : title;
}

// What an item said before this run, which hub.json doesn't keep: the chat's last preview.
std::string last_body(std::int64_t chat, const ChatState &s) {
  std::string body = s.body.empty() ? stored(chat, "SELECT last_preview FROM chats WHERE jid = ?1") : s.body;
  return body.empty() || !mode_notify_preview() || secret_chat(chat) ? "New message" : body;
}

// Adds or updates the chat's item. The account goes in before the first item ever; hub.json is written when
// that, the set of chats with an item, or whether an item shows read changes.
void put_item(std::int64_t chat, ChatState &s, const std::string &title, const std::string &body, int unread,
              std::int64_t ts_ms, bool alert) {
  bool changed = false;
  if (!account) {
    hub_account(true);
    account = changed = true;
    glyph = kGlyph;
    lang = mode_base_language();
  }
  const bool is_new = !s.has_item;
  changed = changed || (s.unread == 0) != (unread == 0);
  hub_item(HubItem{chat, title, body, unread, ts_ms, alert}, is_new);
  s.has_item = true;
  s.unread = unread;
  s.title = title;
  s.body = body;
  s.ts_ms = ts_ms;
  if (is_new || changed) {
    save();
  }
}

// What an item says: the notifications TDLib counts, else 1 for a chat marked as unread, else 0. TDLib sends no
// notification update for Mark as unread, so the flag is what turns the item unread (the user, 2026-12-01).
int shown_count(std::int64_t chat, const ChatState &s) {
  const int sum = s.total[0] + s.total[1];
  return sum > 0 ? sum : chat_marked_unread(chat) ? 1 : 0;
}

// A chat's marked-as-unread flag changed (or the chat came in with it): its item follows, if it has one.
void flag_update(std::int64_t chat) {
  auto it = chats.find(chat);
  if (it == chats.end() || !it->second.has_item) {
    return;
  }
  ChatState &s = it->second;
  const int shown = shown_count(chat, s);
  if ((shown == 0) != (s.unread == 0)) {
    put_item(chat, s, s.title.empty() ? title_of(chat) : s.title, last_body(chat, s), shown,
             s.ts_ms ? s.ts_ms : std::int64_t{std::time(nullptr)} * 1000, false);
  }
}

void group_update(const td_api::updateNotificationGroup &u) {
  const int type = group_index(u.type_.get());
  if (type < 0) {
    return;
  }
  ChatState &s = chats[u.chat_id_];
  s.total[type] = u.total_count_;
  const int sum = s.total[0] + s.total[1];
  if (const td_api::notification *n = newest(u.added_notifications_)) {
    bool audible = false;
    for (const auto &added : u.added_notifications_) {
      audible = audible || (added && !added->is_silent_);
    }
    const bool alert = u.notification_sound_id_ != 0 && audible && !mode_ui_shows(u.chat_id_);
    put_item(u.chat_id_, s, title_of(u.chat_id_), body_of(n), std::max(1, sum), std::int64_t{n->date_} * 1000, alert);
  } else if (s.has_item && shown_count(u.chat_id_, s) != s.unread) {
    // Read (sum 0) or partly read somewhere else: the item says so, with what it showed before. A chat still marked
    // as unread stays unread.
    put_item(u.chat_id_, s, s.title, s.body, shown_count(u.chat_id_, s), s.ts_ms, false);
  }
}

// At the start: what TDLib still holds as notifications. They alerted before the restart, so none alerts now.
void active_update(const td_api::updateActiveNotifications &u) {
  std::map<std::int64_t, const td_api::notification *> shown;  // chats with a group of notifications
  std::set<std::int64_t> with_group;
  for (const auto &g : u.groups_) {
    const int type = g ? group_index(g->type_.get()) : -1;
    if (type < 0) {
      continue;
    }
    chats[g->chat_id_].total[type] = g->total_count_;
    with_group.insert(g->chat_id_);
    const td_api::notification *n = newest(g->notifications_);
    if (!shown.count(g->chat_id_) || (n && (!shown[g->chat_id_] || n->date_ >= shown[g->chat_id_]->date_))) {
      shown[g->chat_id_] = n;
    }
  }
  const std::int64_t now_ms = std::int64_t{std::time(nullptr)} * 1000;
  for (const auto &entry : shown) {
    ChatState &s = chats[entry.first];
    const int sum = s.total[0] + s.total[1];
    if (sum > 0) {
      put_item(entry.first, s, title_of(entry.first), body_of(entry.second), sum,
               entry.second ? std::int64_t{entry.second->date_} * 1000 : now_ms, false);
    }
  }
  // Items the last run left unread in the Hub, for chats with nothing to show any more, are read now; hub.json then
  // says they are, so the next start leaves them (each is a Hub call of about 100 ms on this thread, 2026-11-20).
  for (auto &entry : chats) {
    if (entry.second.has_item && entry.second.unread != 0 && !with_group.count(entry.first) &&
        !chat_marked_unread(entry.first)) {
      ChatState &s = entry.second;
      put_item(entry.first, s, title_of(entry.first), last_body(entry.first, s), 0,
               s.ts_ms ? s.ts_ms : now_ms, false);
    }
  }
}

}  // namespace

void notifier_init() {
  if (!hub_open()) {
    say("hub: not available, no notifications");
    return;
  }
  usable = true;
  load();
  if (hub_new()) {  // the Hub holds nothing of ours, whatever hub.json says
    say("hub: new to the Hub, hub.json is forgotten");
    account = false;
    chats.clear();
    save();
  } else if (account && (glyph != kGlyph || lang != mode_base_language())) {
    // its items go with it; the unread ones come back below
    if (glyph != kGlyph) {
      say("hub: the account has glyph %d, re-added with %d", glyph, kGlyph);
    } else {
      say("hub: the account's titles are in \"%s\", re-added in \"%s\"", lang.c_str(), mode_base_language().c_str());
    }
    hub_account(false);
    account = false;
    chats.clear();
    save();
  }
}

// Called from inside a Hub call (hub_qnx.cpp), so it changes nothing of the state here: the items it would forget may
// be the ones being written.
void notifier_hub_lost() {
  save();
  link_hub_lost();
}

bool notifier_active() {
  return usable;
}

void notifier_update(td_api::Object &update) {
  if (!usable) {
    return;
  }
  if (update.get_id() == td_api::updateNotificationGroup::ID) {
    group_update(static_cast<td_api::updateNotificationGroup &>(update));
  } else if (update.get_id() == td_api::updateActiveNotifications::ID) {
    active_update(static_cast<td_api::updateActiveNotifications &>(update));
  } else if (update.get_id() == td_api::updateChatIsMarkedAsUnread::ID) {
    flag_update(static_cast<td_api::updateChatIsMarkedAsUnread &>(update).chat_id_);
  } else if (update.get_id() == td_api::updateNewChat::ID) {
    const auto &c = static_cast<td_api::updateNewChat &>(update).chat_;
    if (c) {
      flag_update(c->id_);
    }
  }
}

void notifier_reset() {
  if (!usable) {
    return;
  }
  if (account) {
    hub_account(false);
  }
  account = false;
  chats.clear();
  prior.clear();
  save();
}

// The Hub's Mark Prior Read on a date divider: every chat whose item is unread and no newer than the cut-off. The Hub
// hangs on a burst of a few dozen calls, so notifier_tick reads them one per 250 ms.
void notifier_prior_read(std::int64_t cutoff_ms) {
  if (!usable) {
    return;
  }
  const bool idle = prior.empty();
  for (const auto &entry : chats) {
    const ChatState &s = entry.second;
    if (s.has_item && s.unread != 0 && s.ts_ms <= cutoff_ms &&
        std::find(prior.begin(), prior.end(), entry.first) == prior.end()) {
      prior.push_back(entry.first);
    }
  }
  say("hub: mark prior read up to %lld: %zu chats", static_cast<long long>(cutoff_ms), prior.size());
  if (idle) {
    next_prior = std::chrono::steady_clock::now();
  }
}

bool notifier_deadline(std::chrono::steady_clock::time_point &due) {
  if (prior.empty()) {
    return false;
  }
  due = next_prior;
  return true;
}

void notifier_tick() {
  if (prior.empty()) {
    return;
  }
  const std::int64_t chat = prior.front();
  prior.pop_front();
  next_prior = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
  auto it = chats.find(chat);
  if (it == chats.end() || !it->second.has_item || it->second.unread == 0) {
    return;
  }
  ChatState &s = it->second;
  put_item(chat, s, s.title.empty() ? title_of(chat) : s.title, last_body(chat, s), 0,
           s.ts_ms ? s.ts_ms : std::int64_t{std::time(nullptr)} * 1000, false);
  chats_read(chat, [](const td_api::error *e) {
    if (e) {
      say("hub: prior read: %d %s", e->code_, e->message_.c_str());
    }
  });
  if (chat_marked_unread(chat)) {  // as Mark as read: else the flag's next update turns the item unread again
    tdlib.send(td_api::make_object<td_api::toggleChatIsMarkedAsUnread>(chat, false));
  }
}

// A ringing call's item, apart from the chat's own. It lasts as long as the ringing and isn't kept in hub.json, so an
// engine that dies while a call rings leaves it in the Hub, and the add for the next call from that chat may fail
// (the log line says so). A video call's item says so, as its ringing screen does.
void notifier_call(std::int64_t chat, bool ringing, bool video) {
  if (!usable) {
    return;
  }
  if (!ringing) {
    hub_remove(chat, true);
    return;
  }
  if (!account) {
    hub_account(true);
    account = true;
    glyph = kGlyph;
    lang = mode_base_language();
    save();
  }
  hub_item(HubItem{chat, title_of(chat), video ? "Incoming video call" : "Incoming voice call", 1,
                   std::int64_t{std::time(nullptr)} * 1000, true, true},
           true);
}

void notifier_action(const std::string &action, std::int64_t chat) {
  if (!usable) {
    return;
  }
  say("hub: action %s on chat %lld", action.c_str(), static_cast<long long>(chat));
  if (action == "read") {
    chats_read(chat, [](const td_api::error *e) {
      if (e) {
        say("hub: read: %d %s", e->code_, e->message_.c_str());
      }
    });
    if (chat_marked_unread(chat)) {  // viewMessages doesn't clear the flag, and is skipped for a chat with no message
      tdlib.send(td_api::make_object<td_api::toggleChatIsMarkedAsUnread>(chat, false));
    }
  } else if (action == "unread") {
    tdlib.send(td_api::make_object<td_api::toggleChatIsMarkedAsUnread>(chat, true));
  } else if (action == "delete") {
    hub_remove(chat);
    auto it = chats.find(chat);
    if (it != chats.end() && it->second.has_item) {
      it->second.has_item = false;
      save();
    }
    if (mode_hub_delete_chat()) {  // connection ids start at 1: the answer to 0 goes nowhere
      say("hub: delete chat %lld too", static_cast<long long>(chat));
      chat_delete(0, "", chat);
    }
  }
}

// The notifier: TDLib decides what deserves a notification; this mirrors its notification groups into the Hub, one item
// per chat and one per call, through hub.h. hub.json records what is already in the Hub, which keeps its items when the engine restarts.

#include "engine.h"
#include "hub.h"
#include "notification.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <deque>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace {

struct ChatState {
  int total[2] = {0, 0};  // its Messages group (unread missed calls included) and its Mentions group
  bool has_item = false;  // the Hub has an item for the chat
  std::int64_t message_id = 0;  // the message behind its preview, even after it was read
  int unread = 0;         // what that item says, with its title, body and time (hub.json: only whether it is 0)
  std::string title, body;
  std::int64_t ts_ms = 0;
};

std::map<std::int64_t, ChatState> chats;

// A call that is over, an item of its own in the Hub. hub.json keeps them, for an update needs all of an item; the title is not
// among it, as names are in no plain file.
struct CallItem {
  std::int64_t chat = 0, msg = 0, date = 0;
  int secs = 0;
  bool video = false, out = false, missed = false;
  bool unread = false;    // what the item says
  bool shown = true;      // the Hub has it
  bool counted = false;   // TDLib's total for the chat still has it: a missed call not read yet
  bool notified = false;  // its notification came
};
std::vector<CallItem> calls;  // oldest first
std::map<std::int64_t, std::int64_t> read_upto;  // each chat's last_read_inbox_message_id
constexpr std::size_t kCallsKept = 30;  // past it the oldest leaves the Hub

bool usable = false;  // the Hub opened
bool account = false;
// The Hub keeps an account's icon, target name, item actions and their titles (the phone's language) from when the
// account was added, and caches pictures by file name, so a change of any of them needs a new file name and a re-add.
// hub.json records the account's glyph number (kGlyph, raised with each such change) and the base language of its
// action titles; another value re-adds the account once.
constexpr int kGlyph = 5;
int glyph = 0;
std::string lang;  // the base language of the account's action titles (mode_base_language() when it was added)
std::set<std::string> other_types;  // group types we have logged and ignore
// What a Mark Prior Read still has to read, one Hub call each: chats, or with a message id finished calls.
std::deque<std::pair<std::int64_t, std::int64_t>> prior;
std::chrono::steady_clock::time_point next_prior;

std::string path() {
  return data_dir + "/hub.json";
}

// A lost Hub is written as forgotten (no account, no items), so the next start adds the account again.
void save() {
  static const std::map<std::int64_t, ChatState> none;
  const bool lost = hub_lost();
  std::vector<std::int64_t> with_item, read;
  std::vector<std::pair<std::int64_t, std::int64_t>> messages;
  for (const auto &entry : lost ? none : chats) {  // two lvalues: no copy
    if (entry.second.has_item) {
      with_item.push_back(entry.first);
      if (entry.second.message_id) {
        messages.emplace_back(entry.first, entry.second.message_id);
      }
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
    if (!messages.empty()) {
      o("messages", td::json_object([&](auto &ids) {
        for (auto [chat, id] : messages) {
          ids(std::to_string(chat), std::to_string(id));
        }
      }));
    }
    if (!calls.empty() && !lost) {
      o("calls", td::json_array(calls, [](const CallItem &c) {
          return td::json_object([c](auto &one) {  // by value: the object is written out after this returns
            one("chat", std::to_string(c.chat));
            one("msg", std::to_string(c.msg));
            one("date", c.date);
            one("secs", c.secs);
            one("video", td::JsonBool(c.video));
            one("out", td::JsonBool(c.out));
            one("missed", td::JsonBool(c.missed));
            one("unread", td::JsonBool(c.unread));
            one("shown", td::JsonBool(c.shown));
            one("counted", td::JsonBool(c.counted));
          });
        }));
    }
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
  // An item not in "read" may show unread: 1 until the start says.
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
  if (optional_field(obj, "messages", td::JsonValue::Type::Object, list) == 1) {
    list.get_object().foreach([](td::Slice key, const td::JsonValue &value) {
      auto it = chats.find(std::strtoll(key.str().c_str(), nullptr, 10));
      if (it != chats.end() && value.type() == td::JsonValue::Type::String) {
        it->second.message_id = std::strtoll(value.get_string().str().c_str(), nullptr, 10);
      }
    });
  }
  if (optional_field(obj, "calls", td::JsonValue::Type::Array, list) == 1) {
    for (td::JsonValue &item : list.get_array()) {
      if (item.type() != td::JsonValue::Type::Object) {
        continue;
      }
      auto &one = item.get_object();
      td::JsonValue v;
      const auto number = [&](const char *key, td::JsonValue::Type type) -> std::int64_t {
        if (optional_field(one, key, type, v) != 1) {
          return 0;
        }
        return std::strtoll((type == td::JsonValue::Type::String ? v.get_string() : v.get_number()).str().c_str(), nullptr, 10);
      };
      const auto flag = [&](const char *key) {
        return optional_field(one, key, td::JsonValue::Type::Boolean, v) == 1 && v.get_boolean();
      };
      CallItem c;
      c.chat = number("chat", td::JsonValue::Type::String);
      c.msg = number("msg", td::JsonValue::Type::String);
      c.date = number("date", td::JsonValue::Type::Number);
      c.secs = static_cast<int>(number("secs", td::JsonValue::Type::Number));
      c.video = flag("video");
      c.out = flag("out");
      c.missed = flag("missed");
      c.unread = flag("unread");
      c.shown = flag("shown");
      c.counted = flag("counted");
      c.notified = true;
      if (c.chat && c.msg) {
        calls.push_back(c);
      }
    }
  }
  say("hub: account %s, %zu items from the last run", account ? "known" : "not added", chats.size());
}

// 0 for a Messages group, 1 for Mentions, -1 for the others (a call's), logged once each. A new secret chat's group is
// the chat's Messages group under another type, so it counts as 0.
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

// A column of the chat's row in chats.db, "" when there is none. The mirror in memory is empty for the first seconds
// of a run, while the last run's items are rewritten at once.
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

void ensure_account() {
  if (account) {
    return;
  }
  hub_account(true);
  account = true;
  glyph = kGlyph;
  lang = mode_base_language();
}

// Only a new notification replaces the message behind an item. Read and unread changes keep its id.
void put_item(std::int64_t chat, ChatState &s, const std::string &title, const std::string &body, int unread,
              std::int64_t ts_ms, bool alert, const td_api::notification *notification = nullptr) {
  const auto id = notification ? notification::message_id(notification) : s.message_id;
  bool changed = id != s.message_id || !account;
  ensure_account();
  const bool is_new = !s.has_item;
  changed = changed || (s.unread == 0) != (unread == 0);
  hub_item(HubItem{chat, title, body, unread, ts_ms, alert}, is_new);
  s.has_item = true;
  s.message_id = id;
  s.unread = unread;
  s.title = title;
  s.body = body;
  s.ts_ms = ts_ms;
  if (is_new || changed) {
    save();
  }
}

// Take only the Hub item away. A Telegram deletion must never trigger the Hub's Delete chat preference.
void remove_item(std::int64_t chat) {
  hub_remove(chat);
  auto it = chats.find(chat);
  if (it != chats.end() && it->second.has_item) {
    ChatState &s = it->second;
    s.has_item = false;
    s.message_id = 0;
    s.body.clear();
    save();
  }
}

// The notifications of messages TDLib holds for the chat: the missed calls' are not the chat's item's.
int messages_total(std::int64_t chat, const ChatState &s) {
  const auto counted = std::count_if(calls.begin(), calls.end(), [chat](const CallItem &c) { return c.chat == chat && c.counted; });
  return std::max(0, s.total[0] - static_cast<int>(counted)) + s.total[1];
}

// What an item says: the notifications TDLib counts, else 1 for a chat marked as unread, else 0. TDLib sends no
// notification update for Mark as unread, so the flag is what turns the item unread.
int shown_count(std::int64_t chat, const ChatState &s) {
  const int sum = messages_total(chat, s);
  return sum > 0 ? sum : chat_marked_unread(chat) ? 1 : 0;
}

// The message of a call's notification, else nullptr.
const td_api::message *call_of(const td_api::notification *n) {
  if (!n || !n->type_ || n->type_->get_id() != td_api::notificationTypeNewMessage::ID) {
    return nullptr;
  }
  const auto *m = static_cast<const td_api::notificationTypeNewMessage &>(*n->type_).message_.get();
  return m && m->content_ && m->content_->get_id() == td_api::messageCall::ID ? m : nullptr;
}

std::string call_body(const CallItem &c) {
  const std::string kind = c.video ? " video call" : " voice call";
  if (c.missed) {
    return "Missed" + kind;
  }
  std::string text = (c.out ? "Outgoing" : "Incoming") + kind;
  if (c.secs > 0) {  // 0: it never connected
    char buf[32];
    if (c.secs >= 3600) {
      std::snprintf(buf, sizeof buf, ", %d:%02d:%02d", c.secs / 3600, c.secs / 60 % 60, c.secs % 60);
    } else {
      std::snprintf(buf, sizeof buf, ", %d:%02d", c.secs / 60, c.secs % 60);
    }
    text += buf;
  }
  return text;
}

std::vector<CallItem>::iterator find_call(std::int64_t chat, std::int64_t msg) {
  return std::find_if(calls.begin(), calls.end(), [&](const CallItem &c) { return c.chat == chat && c.msg == msg; });
}

void write_call(const CallItem &c, bool alert, bool is_new) {
  ensure_account();
  hub_item(HubItem{c.chat, title_of(c.chat), call_body(c), c.unread ? 1 : 0, c.date * 1000, alert, true, c.msg}, is_new);
}

// Takes a call's item out of the Hub; TDLib may count its notification still.
void hide_call(CallItem &c) {
  if (c.shown) {
    hub_remove(c.chat, true, c.msg);
    c.shown = false;
  }
}

// The oldest past kCallsKept leave the Hub; what is neither there nor counted is forgotten.
void trim_calls() {
  std::size_t shown = std::count_if(calls.begin(), calls.end(), [](const CallItem &c) { return c.shown; });
  for (auto it = calls.begin(); it != calls.end() && shown > kCallsKept; ++it) {
    if (it->shown) {
      hide_call(*it);
      --shown;
    }
  }
  calls.erase(std::remove_if(calls.begin(), calls.end(), [](const CallItem &c) { return !c.shown && !c.counted; }),
              calls.end());
}

// A call's message came (read, unless its notification follows), or its notification did (unread).
void put_call(const td_api::message &m, bool notified, bool alert) {
  auto it = find_call(m.chat_id_, m.id_);
  if (it != calls.end()) {
    // TDLib gives a notification again when a newer one goes: the first alone turns the item unread.
    if (notified && !it->notified) {
      it->notified = it->counted = it->unread = true;
      if (it->shown) {
        write_call(*it, alert, false);
      }
      save();
    }
    return;
  }
  const auto &call = static_cast<const td_api::messageCall &>(*m.content_);
  CallItem c;
  c.chat = m.chat_id_;
  c.msg = m.id_;
  c.date = m.date_;
  c.secs = call.duration_;
  c.video = call.is_video_;
  c.out = m.is_outgoing_;
  c.missed = call_missed(m);
  c.unread = c.notified = notified;
  const auto upto = read_upto.find(c.chat);
  c.counted = notified || (c.missed && (upto == read_upto.end() || c.msg > upto->second));
  write_call(c, alert, true);
  calls.push_back(c);
  trim_calls();
  save();
}

void drop_call(std::int64_t chat, std::int64_t msg, bool deleted) {
  auto it = find_call(chat, msg);
  if (it != calls.end()) {
    hide_call(*it);
    it->counted = it->counted && !deleted;  // deleted from the chat, not from the Hub alone
    trim_calls();
    save();
  }
}

void mark_call(CallItem &c, bool unread) {
  if (c.unread != unread) {
    c.unread = unread;
    if (c.shown) {
      write_call(c, false, false);
    }
  }
}

// The chat was read up to a message, here or anywhere: its missed calls with it. TDLib says this before the group's new
// total, so the calls leave the old one meanwhile.
void calls_read(std::int64_t chat, std::int64_t upto) {
  std::int64_t &known = read_upto[chat];
  known = std::max(known, upto);
  bool changed = false;
  for (CallItem &c : calls) {
    if (c.chat == chat && c.msg <= upto && (c.counted || c.unread)) {
      auto it = chats.find(chat);
      if (c.counted && it != chats.end()) {
        it->second.total[0] = std::max(0, it->second.total[0] - 1);
      }
      c.counted = false;
      mark_call(c, false);
      changed = true;
    }
  }
  if (changed) {
    trim_calls();
    save();
  }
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
  const bool sound = u.notification_sound_id_ != 0 && !mode_ui_shows(u.chat_id_);
  const td_api::notification *n = nullptr;  // the newest message's
  bool audible = false;
  for (const auto &added : u.added_notifications_) {
    if (const td_api::message *call = call_of(added.get())) {
      put_call(*call, true, sound && !added->is_silent_);
    } else if (added) {
      audible = audible || !added->is_silent_;
      n = !n || added->date_ >= n->date_ ? added.get() : n;
    }
  }
  const int sum = messages_total(u.chat_id_, s);
  if (n) {
    const bool alert = sound && audible;
    put_item(u.chat_id_, s, title_of(u.chat_id_), body_of(n), std::max(1, sum), std::int64_t{n->date_} * 1000, alert, n);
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
    ChatState &s = chats[g->chat_id_];
    s.total[type] = g->total_count_;
    const td_api::notification *n = nullptr;
    for (const auto &held : g->notifications_) {
      if (held && !call_of(held.get())) {  // a call's own item says what the last run left it at
        n = !n || held->date_ >= n->date_ ? held.get() : n;
      }
    }
    if (g->total_count_ > 0 && messages_total(g->chat_id_, s) == 0) {
      continue;  // calls alone
    }
    with_group.insert(g->chat_id_);
    if (!shown.count(g->chat_id_) || (n && (!shown[g->chat_id_] || n->date_ >= shown[g->chat_id_]->date_))) {
      shown[g->chat_id_] = n;
    }
  }
  const std::int64_t now_ms = std::int64_t{std::time(nullptr)} * 1000;
  for (const auto &entry : shown) {
    ChatState &s = chats[entry.first];
    const int sum = messages_total(entry.first, s);
    if (!entry.second && s.has_item && s.unread != 0) {
      continue;  // a call is the newest: the item says what it said
    }
    if (sum > 0) {
      put_item(entry.first, s, title_of(entry.first), body_of(entry.second), sum,
               entry.second ? std::int64_t{entry.second->date_} * 1000 : now_ms, false, entry.second);
    }
  }
  // Items the last run left unread in the Hub, for chats with nothing to show any more, are read now (each is a slow
  // Hub call on this thread); hub.json then says they are, so the next start leaves them.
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
    calls.clear();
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
    calls.clear();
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
  } else if (update.get_id() == td_api::updateDeleteMessages::ID) {
    const auto &u = static_cast<const td_api::updateDeleteMessages &>(update);
    const auto it = chats.find(u.chat_id_);
    if (u.is_permanent_ && !calls.empty()) {
      for (std::int64_t id : u.message_ids_) {
        drop_call(u.chat_id_, id, true);
      }
    }
    if (u.is_permanent_ && it != chats.end() && it->second.has_item && it->second.message_id &&
        std::find(u.message_ids_.begin(), u.message_ids_.end(), it->second.message_id) != u.message_ids_.end()) {
      remove_item(u.chat_id_);
    }
  } else if (update.get_id() == td_api::updateChatIsMarkedAsUnread::ID) {
    flag_update(static_cast<td_api::updateChatIsMarkedAsUnread &>(update).chat_id_);
  } else if (update.get_id() == td_api::updateNewChat::ID) {
    const auto &c = static_cast<td_api::updateNewChat &>(update).chat_;
    if (c) {
      flag_update(c->id_);
      calls_read(c->id_, c->last_read_inbox_message_id_);
    }
  } else if (update.get_id() == td_api::updateChatReadInbox::ID) {
    const auto &u = static_cast<const td_api::updateChatReadInbox &>(update);
    calls_read(u.chat_id_, u.last_read_inbox_message_id_);
  } else if (update.get_id() == td_api::updateNewMessage::ID) {
    const auto &m = static_cast<const td_api::updateNewMessage &>(update).message_;
    if (m && m->content_ && m->content_->get_id() == td_api::messageCall::ID) {
      put_call(*m, false, false);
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
  calls.clear();
  read_upto.clear();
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
        std::find(prior.begin(), prior.end(), std::make_pair(entry.first, std::int64_t{0})) == prior.end()) {
      prior.emplace_back(entry.first, 0);
    }
  }
  for (const CallItem &c : calls) {
    if (c.shown && c.unread && c.date * 1000 <= cutoff_ms &&
        std::find(prior.begin(), prior.end(), std::make_pair(c.chat, c.msg)) == prior.end()) {
      prior.emplace_back(c.chat, c.msg);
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
  const auto [chat, call] = prior.front();
  prior.pop_front();
  next_prior = std::chrono::steady_clock::now() + std::chrono::milliseconds(250);
  if (call) {
    auto found = find_call(chat, call);
    if (found != calls.end()) {
      mark_call(*found, false);
      save();
    }
    return;
  }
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

// A ringing call's item, apart from the chat's own. It isn't kept in hub.json, so an engine that dies while a call
// rings leaves it in the Hub, and the add for the next call from that chat may fail (the log line says so).
void notifier_call(std::int64_t chat, bool ringing, bool video, bool alert) {
  if (!usable) {
    return;
  }
  if (!ringing) {
    hub_remove(chat, true);
    return;
  }
  if (!account) {
    ensure_account();
    save();
  }
  hub_item(HubItem{chat, title_of(chat), video ? "Incoming video call" : "Incoming voice call", 1,
                   std::int64_t{std::time(nullptr)} * 1000, alert, true},
           true);
}

void notifier_call_action(const std::string &action, std::int64_t chat, std::int64_t msg) {
  if (!usable) {
    return;
  }
  say("hub: action %s on a call of chat %lld", action.c_str(), static_cast<long long>(chat));
  if (action == "delete") {
    drop_call(chat, msg, false);
    return;
  }
  auto it = find_call(chat, msg);
  if (it != calls.end()) {
    mark_call(*it, action == "unread");
    save();
  }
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
    remove_item(chat);
    if (mode_hub_delete_chat()) {  // connection ids start at 1: the answer to 0 goes nowhere
      say("hub: delete chat %lld too", static_cast<long long>(chat));
      chat_delete(0, "", chat);
    }
  }
}

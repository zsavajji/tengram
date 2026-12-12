// The mirror of Telegram's chat folders in `folders`, `folder_chats` and engine_state's folders_main and folders_tags.
// updateChatFolders names the folders; each one's definition (its switches and chats) is asked of TDLib with getChatFolder.
// What a flush writes is only what differs from what the tables hold. The rule that says who is in a folder is the view
// folder_members (db.cpp), not code here.

#include "engine.h"

#include <algorithm>
#include <map>

namespace {

using td_api::make_object;

constexpr int kSwitches = 8;  // contacts, non_contacts, bots, groups, channels, no_muted, no_read, no_archived

struct Folder {
  int pos = 0, color = -1, shareable = 0, links = 0;
  std::string name;
  int sw[kSwitches] = {};
  std::map<std::int64_t, std::pair<int, int>> chats;  // chat -> (how: 1 included, 0 excluded; pin)
  bool defined = false;                                // the definition has come (what we want, not what is held)
};

bool same_head(const Folder &a, const Folder &b) {
  return a.pos == b.pos && a.color == b.color && a.shareable == b.shareable && a.links == b.links && a.name == b.name &&
         std::equal(a.sw, a.sw + kSwitches, b.sw);
}

std::map<std::int32_t, Folder> want;  // as TDLib last described them
std::map<std::int32_t, Folder> held;  // what the tables hold, once loaded
bool loaded = false;                  // held has what the tables held when the run started
bool have = false;                    // an updateChatFolders has come
bool pending = false;                 // something to write at the next flush
bool wrote = false;                   // written since the last event
int main_pos = 0, tags = 0;           // the place of All chats, are_tags_enabled
int held_main = -1, held_tags = -1;   // -1: not in the table
std::uint64_t generation = 0;         // of the last updateChatFolders: an older answer is dropped

enum Stmt { kHead, kDrop, kDropChats, kChat, kStmts };

const char *const kSql[kStmts] = {
    ("INSERT OR REPLACE INTO folders(id, pos, name, color, shareable, links, contacts, non_contacts, bots, groups, channels, "
     "no_muted, no_read, no_archived) VALUES(?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11, ?12, ?13, ?14)"),
    "DELETE FROM folders WHERE id = ?1",
    "DELETE FROM folder_chats WHERE folder = ?1",
    "INSERT INTO folder_chats(folder, chat, how, pin) VALUES(?1, ?2, ?3, ?4)",
};

td::SqliteStatement stmts[kStmts];

bool prepare() {
  bool all = true;
  for (int i = 0; i < kStmts; ++i) {
    if (stmts[i].empty()) {
      stmts[i] = db.prepare(kSql[i]);
    }
    all = all && !stmts[i].empty();
  }
  return all;
}

bool check(const td::Status &s, const char *what) {
  if (s.is_error()) {
    say("chats.db: folders: %s: %s", what, s.message().c_str());
  }
  return s.is_ok();
}

void load() {
  if (loaded) {
    return;
  }
  loaded = true;
  auto heads = db.prepare(
      "SELECT id, pos, name, color, shareable, links, contacts, non_contacts, bots, groups, channels, no_muted, no_read, "
      "no_archived FROM folders");
  auto status = heads.empty() ? td::Status::Error("no statement") : heads.step();
  while (status.is_ok() && heads.has_row()) {
    Folder &f = held[heads.view_int32(0)];
    f.pos = heads.view_int32(1);
    f.name = heads.view_string(2).str();
    f.color = heads.view_int32(3);
    f.shareable = heads.view_int32(4);
    f.links = heads.view_int32(5);
    for (int i = 0; i < kSwitches; ++i) {
      f.sw[i] = heads.view_int32(6 + i);
    }
    status = heads.step();
  }
  check(status, "reading folders");
  auto rows = db.prepare("SELECT folder, chat, how, pin FROM folder_chats");
  status = rows.empty() ? td::Status::Error("no statement") : rows.step();
  while (status.is_ok() && rows.has_row()) {
    std::int64_t chat = 0;
    auto it = held.find(rows.view_int32(0));
    if (it != held.end() && parse_i64(rows.view_string(1).str(), chat)) {
      it->second.chats[chat] = {rows.view_int32(2), rows.view_int32(3)};
    }
    status = rows.step();
  }
  check(status, "reading folder_chats");
  auto state = db.prepare("SELECT key, value FROM engine_state WHERE key IN ('folders_main', 'folders_tags')");
  status = state.empty() ? td::Status::Error("no statement") : state.step();
  while (status.is_ok() && state.has_row()) {
    (state.view_string(0).str() == "folders_main" ? held_main : held_tags) = state.view_int32(1);
    status = state.step();
  }
  check(status, "reading engine_state");
}

bool step_id(Stmt which, std::int32_t id) {
  auto &s = stmts[which];
  s.reset();
  auto status = s.bind_int32(1, id);
  if (status.is_ok()) {
    status = s.step();
  }
  s.reset();
  return check(status, "delete");
}

bool write_head(std::int32_t id, const Folder &f) {
  auto &s = stmts[kHead];
  s.reset();
  auto status = s.bind_int32(1, id);
  if (status.is_ok()) {
    status = s.bind_int32(2, f.pos);
  }
  if (status.is_ok()) {
    status = s.bind_string(3, f.name);
  }
  const int values[] = {f.color, f.shareable, f.links};
  for (int i = 0; i < 3 && status.is_ok(); ++i) {
    status = s.bind_int32(4 + i, values[i]);
  }
  for (int i = 0; i < kSwitches && status.is_ok(); ++i) {
    status = s.bind_int32(7 + i, f.sw[i]);
  }
  if (status.is_ok()) {
    status = s.step();
  }
  s.reset();
  return check(status, "folder");
}

bool write_chats(std::int32_t id, const Folder &f) {
  if (!step_id(kDropChats, id)) {
    return false;
  }
  auto &s = stmts[kChat];
  for (const auto &[chat, how] : f.chats) {
    const std::string jid = std::to_string(chat);  // bound by reference: it must outlive the step
    s.reset();
    auto status = s.bind_int32(1, id);
    if (status.is_ok()) {
      status = s.bind_string(2, jid);
    }
    if (status.is_ok()) {
      status = s.bind_int32(3, how.first);
    }
    if (status.is_ok()) {
      status = s.bind_int32(4, how.second);
    }
    if (status.is_ok()) {
      status = s.step();
    }
    s.reset();
    if (!check(status, "folder chat")) {
      return false;
    }
  }
  return true;
}

void set_state(const char *key, int value, int &held_value) {
  if (held_value != value && db.exec(("INSERT OR REPLACE INTO engine_state VALUES('" + std::string(key) + "', " +
                                      std::to_string(value) + ")").c_str())) {
    held_value = value;
    wrote = true;
  }
}

// TDLib's chatFolder into the folder's definition: a pinned chat's pin is its rank from the bottom, as folder_chats.pin says.
void define(Folder &f, const td_api::chatFolder &d) {
  const bool on[kSwitches] = {d.include_contacts_, d.include_non_contacts_, d.include_bots_, d.include_groups_,
                              d.include_channels_, d.exclude_muted_,        d.exclude_read_, d.exclude_archived_};
  std::copy(on, on + kSwitches, f.sw);
  f.chats.clear();
  const auto count = static_cast<int>(d.pinned_chat_ids_.size());
  for (int i = 0; i < count; ++i) {
    f.chats.emplace(d.pinned_chat_ids_[static_cast<std::size_t>(i)], std::make_pair(1, count - i));
  }
  for (std::int64_t chat : d.included_chat_ids_) {
    f.chats.emplace(chat, std::make_pair(1, 0));
  }
  for (std::int64_t chat : d.excluded_chat_ids_) {
    f.chats.emplace(chat, std::make_pair(0, 0));
  }
  f.defined = true;
}

}  // namespace

td_api::object_ptr<td_api::ChatList> chat_list_of(std::int64_t folder) {
  if (folder > 0) {
    return make_object<td_api::chatListFolder>(static_cast<std::int32_t>(folder));
  }
  return make_object<td_api::chatListMain>();
}

int folders_main_position() {
  return main_pos;
}

void folders_update(td_api::Object &update) {
  if (update.get_id() != td_api::updateChatFolders::ID) {
    return;
  }
  auto &u = static_cast<td_api::updateChatFolders &>(update);
  const std::uint64_t gen = ++generation;
  std::map<std::int32_t, Folder> next;
  for (const auto &info : u.chat_folders_) {
    if (!info) {
      continue;
    }
    const auto old = want.find(info->id_);
    Folder &f = next[info->id_];
    if (old != want.end()) {
      f = old->second;  // its definition stays until the new one comes
    }
    f.pos = static_cast<int>(next.size()) - 1;
    f.name = info->name_ && info->name_->text_ ? info->name_->text_->text_ : "";
    f.color = info->color_id_;
    f.shareable = info->is_shareable_;
    f.links = info->has_my_invite_links_;
  }
  want = std::move(next);
  main_pos = u.main_chat_list_position_;
  tags = u.are_tags_enabled_;
  have = pending = true;
  mark_dirty();
  for (const auto &entry : want) {
    const std::int32_t id = entry.first;
    tdlib.send(make_object<td_api::getChatFolder>(id), [id, gen](Obj o) {
      if (gen != generation) {
        return;
      }
      if (auto e = as_error(o)) {
        say("getChatFolder %d: %d %s", id, e->code_, e->message_.c_str());
        return;
      }
      const auto it = want.find(id);
      if (it != want.end()) {
        define(it->second, static_cast<const td_api::chatFolder &>(*o));
        pending = true;
        mark_dirty();
      }
    });
  }
}

void folders_write() {
  if (!pending || !have) {
    return;
  }
  pending = false;
  if (!prepare()) {
    return;
  }
  load();
  for (auto it = held.begin(); it != held.end();) {
    if (want.count(it->first)) {
      ++it;
    } else if (step_id(kDrop, it->first) && step_id(kDropChats, it->first)) {
      it = held.erase(it);
      wrote = true;
    } else {
      ++it;
    }
  }
  for (const auto &[id, f] : want) {
    if (!f.defined) {  // no empty folder for a moment
      continue;
    }
    auto it = held.find(id);
    if (it == held.end() || !same_head(it->second, f)) {
      if (!write_head(id, f)) {
        continue;
      }
      wrote = true;
      Folder &h = held[id];
      auto chats = std::move(h.chats);  // what folder_chats holds: none for a folder that is new
      h = f;
      h.chats = std::move(chats);
      it = held.find(id);
    }
    if (it->second.chats != f.chats && write_chats(id, f)) {
      it->second.chats = f.chats;
      wrote = true;
    }
  }
  set_state("folders_main", main_pos, held_main);
  set_state("folders_tags", tags, held_tags);
}

void folders_touch() {
  wrote = true;
  mark_dirty();
}

void folders_events() {
  if (wrote) {
    wrote = false;
    server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) { o("ev", "folders"); })));
  }
}

void folders_reset() {
  wrote = wrote || !held.empty() || held_main >= 0 || held_tags >= 0;  // db.wipe() has emptied the tables
  want.clear();
  held.clear();
  loaded = have = pending = false;
  main_pos = tags = 0;
  held_main = held_tags = -1;
  ++generation;
  mark_dirty();  // for the event
}

void folders_close() {
  for (auto &s : stmts) {
    s = td::SqliteStatement();
  }
}

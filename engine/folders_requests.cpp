// folder.get, folder.save, folder.delete, folder.leave.options, folder.order, folder.tags, folder.recommended,
// folder.recommended.add, folder.chat and folder.chat.options: the folders' own requests. The shared folders' are in
// folders_shared.cpp. The rows follow with the `folders` event (folders.cpp), not with the replies.

#include "engine.h"

#include <algorithm>
#include <map>

namespace {

using td_api::make_object;

constexpr std::int64_t kMaxId = INT32_MAX;

// chatFolder's text, plain.
td_api::object_ptr<td_api::chatFolderName> plain_name(const std::string &name) {
  return make_object<td_api::chatFolderName>(
      make_object<td_api::formattedText>(name, std::vector<td_api::object_ptr<td_api::textEntity>>()), false);
}

// Reads the five kinds and three exclusions: absent is false. False after the bad_request reply.
bool switches(std::uint64_t conn, const std::string &id, td::JsonObject &req, bool (&on)[8]) {
  static const char *const names[8] = {"contacts", "nonContacts", "bots",   "groups",
                                       "channels", "noMuted",     "noRead", "noArchived"};
  for (int i = 0; i < 8; ++i) {
    td::JsonValue v;
    const int given = optional_field(req, names[i], td::JsonValue::Type::Boolean, v);
    if (given < 0) {
      bad_request(conn, id, std::string(names[i]) + " is true or false");
      return false;
    }
    on[i] = given == 1 && v.get_boolean();
  }
  return true;
}

bool has(const std::vector<std::int64_t> &list, std::int64_t chat) {
  return std::find(list.begin(), list.end(), chat) != list.end();
}

void reply_folder(std::uint64_t conn, const std::string &id, const td_api::chatFolderInfo &info) {
  server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) { r("folder", info.id_); })));
}

void folder_get(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  if (!folder_field(conn, id, req, folder)) {
    return;
  }
  tdlib.send(make_object<td_api::getChatFolder>(static_cast<std::int32_t>(folder)), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return folder_failed(conn, id, *e);
    }
    const auto &f = static_cast<const td_api::chatFolder &>(*o);
    std::vector<std::string> included, excluded;
    for (std::int64_t chat : f.pinned_chat_ids_) {
      included.push_back(chat_ref_json(chat, 1));
    }
    for (std::int64_t chat : f.included_chat_ids_) {
      included.push_back(chat_ref_json(chat, 0));
    }
    for (std::int64_t chat : f.excluded_chat_ids_) {
      excluded.push_back(chat_ref_json(chat));
    }
    const auto raw = [](const std::string &s) { return td::JsonRaw(s); };
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("name", f.name_ && f.name_->text_ ? f.name_->text_->text_ : std::string());
                      r("color", f.color_id_);
                      r("shareable", td::JsonBool(f.is_shareable_));
                      r("contacts", td::JsonBool(f.include_contacts_));
                      r("nonContacts", td::JsonBool(f.include_non_contacts_));
                      r("bots", td::JsonBool(f.include_bots_));
                      r("groups", td::JsonBool(f.include_groups_));
                      r("channels", td::JsonBool(f.include_channels_));
                      r("noMuted", td::JsonBool(f.exclude_muted_));
                      r("noRead", td::JsonBool(f.exclude_read_));
                      r("noArchived", td::JsonBool(f.exclude_archived_));
                      r("included", td::json_array(included, raw));
                      r("excluded", td::json_array(excluded, raw));
                    })));
  });
}

// A folder with the request's definition. `old` is the folder as TDLib has it (null for a new one).
td_api::object_ptr<td_api::chatFolder> definition(td_api::chatFolder *old, const std::string &name, std::int64_t color,
                                                  const std::vector<std::int64_t> &included,
                                                  std::vector<std::int64_t> excluded, const bool (&on)[8]) {
  td_api::object_ptr<td_api::chatFolderName> title;
  td_api::object_ptr<td_api::chatFolderIcon> icon;
  std::vector<std::int64_t> pinned, rest;
  bool shareable = false;
  if (old) {
    if (old->name_ && old->name_->text_ && old->name_->text_->text_ == name) {
      title = std::move(old->name_);  // its entities and animation stay
    }
    icon = std::move(old->icon_);
    shareable = old->is_shareable_;
    for (std::int64_t chat : old->pinned_chat_ids_) {
      if (has(included, chat)) {
        pinned.push_back(chat);
      }
    }
    if (color < -1) {
      color = old->color_id_;
    }
  }
  if (color < -1) {
    color = -1;
  }
  for (std::int64_t chat : included) {
    if (!has(pinned, chat)) {
      rest.push_back(chat);
    }
  }
  return make_object<td_api::chatFolder>(title ? std::move(title) : plain_name(name), std::move(icon),
                                         static_cast<std::int32_t>(color), shareable, std::move(pinned), std::move(rest),
                                         std::move(excluded), on[5], on[6], on[7], on[0], on[1], on[2], on[3], on[4]);
}

void folder_save(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto name = string_field(req, "name");
  std::int64_t folder = 0, color = -2;  // -2: not given
  bool on[8];
  std::vector<std::int64_t> included, excluded;
  if (name.is_error() || name.ok().empty()) {
    return bad_request(conn, id, "need the field name, a string that is not empty");
  }
  if (!folder_field(conn, id, req, folder, true) || !switches(conn, id, req, on) ||
      !chat_keys_field(conn, id, req, "included", false, included) ||
      !chat_keys_field(conn, id, req, "excluded", false, excluded) ||
      !whole_field(conn, id, req, "color", -1, 6, true, color)) {
    return;
  }
  auto done = [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return folder_failed(conn, id, *e);
    }
    reply_folder(conn, id, static_cast<const td_api::chatFolderInfo &>(*o));
  };
  if (!folder) {
    return tdlib.send(make_object<td_api::createChatFolder>(definition(nullptr, name.ok(), color, included, excluded, on)),
                      done);
  }
  const auto target = static_cast<std::int32_t>(folder);
  tdlib.send(make_object<td_api::getChatFolder>(target),
             [=, text = name.move_as_ok()](Obj o) mutable {
               if (auto e = as_error(o)) {
                 return folder_failed(conn, id, *e);
               }
               tdlib.send(make_object<td_api::editChatFolder>(
                              target, definition(static_cast<td_api::chatFolder *>(o.get()), text, color, included,
                                                 excluded, on)),
                          done);
             });
}

void folder_delete(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  std::vector<std::int64_t> leave;
  if (!folder_field(conn, id, req, folder) || !chat_keys_field(conn, id, req, "leave", false, leave)) {
    return;
  }
  tdlib.send(make_object<td_api::deleteChatFolder>(static_cast<std::int32_t>(folder), std::move(leave)),
             [conn, id](Obj o) { answer(conn, id, o); });
}

void folder_leave_options(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  if (!folder_field(conn, id, req, folder)) {
    return;
  }
  tdlib.send(make_object<td_api::getChatFolderChatsToLeave>(static_cast<std::int32_t>(folder)), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    server.reply_ok(conn, id, chat_refs_json(static_cast<const td_api::chats &>(*o).chat_ids_));
  });
}

void folder_order(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  td::JsonValue list;
  if (optional_field(req, "ids", td::JsonValue::Type::Array, list) != 1) {
    return bad_request(conn, id, "need the field ids, an array of folder ids");
  }
  std::vector<std::int32_t> ids;
  for (const td::JsonValue &item : list.get_array()) {
    std::int64_t n = 0;
    if (item.type() != td::JsonValue::Type::Number || !parse_i64(item.get_number().str(), n) || n < 1 || n > kMaxId) {
      return bad_request(conn, id, "ids are folder ids, whole numbers from 1");
    }
    ids.push_back(static_cast<std::int32_t>(n));
  }
  std::int64_t main = folders_main_position();
  if (!whole_field(conn, id, req, "main", 0, 100, true, main)) {
    return;
  }
  tdlib.send(make_object<td_api::reorderChatFolders>(std::move(ids), static_cast<std::int32_t>(main)),
             [conn, id](Obj o) { answer(conn, id, o); });
}

void folder_tags(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  td::JsonValue on;
  if (optional_field(req, "on", td::JsonValue::Type::Boolean, on) != 1) {
    return bad_request(conn, id, "need the field on, true or false");
  }
  tdlib.send(make_object<td_api::toggleChatFolderTags>(on.get_boolean()), [conn, id](Obj o) { answer(conn, id, o); });
}

// What folder.recommended answered each connection, for folder.recommended.add; a folder is moved out when added.
std::map<std::uint64_t, std::vector<td_api::object_ptr<td_api::recommendedChatFolder>>> recommended;

void folder_recommended(std::uint64_t conn, const std::string &id) {
  tdlib.send(make_object<td_api::getRecommendedChatFolders>(), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    auto &list = recommended[conn];
    list = std::move(static_cast<td_api::recommendedChatFolders &>(*o).chat_folders_);
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("folders", td::json_array([&](auto &out) {
                        for (std::size_t i = 0; i < list.size(); ++i) {
                          const auto &f = list[i];
                          if (!f) {
                            continue;
                          }
                          out(td::json_object([&](auto &one) {
                            one("n", static_cast<std::int32_t>(i));
                            one("name", f->folder_ && f->folder_->name_ && f->folder_->name_->text_
                                            ? f->folder_->name_->text_->text_
                                            : std::string());
                            one("desc", f->description_);
                          }));
                        }
                      }));
                    })));
  });
}

void folder_recommended_add(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t n = 0;
  if (!whole_field(conn, id, req, "n", 0, 1000, false, n)) {
    return;
  }
  const auto it = recommended.find(conn);
  if (it == recommended.end() || static_cast<std::size_t>(n) >= it->second.size() || !it->second[static_cast<std::size_t>(n)]) {
    return bad_request(conn, id, "n is a number from the last folder.recommended answer, not added yet");
  }
  auto folder = std::move(it->second[static_cast<std::size_t>(n)]->folder_);
  it->second[static_cast<std::size_t>(n)].reset();
  tdlib.send(make_object<td_api::createChatFolder>(std::move(folder)), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    reply_folder(conn, id, static_cast<const td_api::chatFolderInfo &>(*o));
  });
}

void folder_chat(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0, chat = 0;
  td::JsonValue in;
  if (!request_chat(conn, id, req, chat) || !folder_field(conn, id, req, folder)) {
    return;
  }
  if (optional_field(req, "in", td::JsonValue::Type::Boolean, in) != 1) {
    return bad_request(conn, id, "need the field in, true or false");
  }
  const auto target = static_cast<std::int32_t>(folder);
  if (in.get_boolean()) {
    return tdlib.send(make_object<td_api::addChatToList>(chat, chat_list_of(folder)), [conn, id](Obj o) {
      if (auto e = as_error(o)) {
        return folder_failed(conn, id, *e);
      }
      server.reply_ok(conn, id);
    });
  }
  tdlib.send(make_object<td_api::getChatFolder>(target), [conn, id, chat, target](Obj o) {
    if (auto e = as_error(o)) {
      return folder_failed(conn, id, *e);
    }
    auto f_ptr = td_api::move_object_as<td_api::chatFolder>(std::move(o));
    auto &f = *f_ptr;
    const auto drop = [chat](std::vector<std::int64_t> &list) { list.erase(std::remove(list.begin(), list.end(), chat), list.end()); };
    drop(f.pinned_chat_ids_);
    drop(f.included_chat_ids_);
    // Held by its kind: the folder must say it does not want this chat.
    const bool on[5] = {f.include_contacts_, f.include_non_contacts_, f.include_bots_, f.include_groups_, f.include_channels_};
    const int kind = chat_folder_kind(chat);
    if (kind >= 0 && on[kind] && !has(f.excluded_chat_ids_, chat)) {
      f.excluded_chat_ids_.push_back(chat);
    }
    tdlib.send(make_object<td_api::editChatFolder>(target, std::move(f_ptr)), [conn, id](Obj o2) {
      if (auto e = as_error(o2)) {
        return folder_failed(conn, id, *e);
      }
      server.reply_ok(conn, id);
    });
  });
}

void folder_chat_options(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return;
  }
  tdlib.send(make_object<td_api::getChatListsToAddChat>(chat), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    std::vector<std::int32_t> folders;
    for (const auto &list : static_cast<const td_api::chatLists &>(*o).chat_lists_) {
      if (list && list->get_id() == td_api::chatListFolder::ID) {
        folders.push_back(static_cast<const td_api::chatListFolder &>(*list).chat_folder_id_);
      }
    }
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("add", td::json_array(folders, [](std::int32_t f) { return f; }));
                    })));
  });
}

}  // namespace

bool folder_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t &folder, bool optional) {
  return whole_field(conn, id, req, "folder", 1, kMaxId, optional, folder);
}

bool chat_keys_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, bool required,
                     std::vector<std::int64_t> &out) {
  out.clear();
  td::JsonValue list;
  const int given = optional_field(req, name, td::JsonValue::Type::Array, list);
  if (given < 0 || (given == 0 && required)) {
    bad_request(conn, id, std::string("need the field ") + name + ", an array of chat keys");
    return false;
  }
  if (given == 1) {
    for (const td::JsonValue &item : list.get_array()) {
      std::int64_t chat = 0;
      if (item.type() != td::JsonValue::Type::String || !parse_i64(item.get_string().str(), chat)) {
        bad_request(conn, id, std::string(name) + " are strings with chat keys");
        return false;
      }
      out.push_back(chat);
    }
  }
  return true;
}

void folder_failed(std::uint64_t conn, const std::string &id, const td_api::error &e) {
  if (e.code_ == 404 || manage_has(e, "Chat folder not found")) {
    manage_refuse(conn, id, "not_found", e);
  } else {
    manage_td_failed(conn, id, e);
  }
}

std::string chat_refs_json(const std::vector<std::int64_t> &chats) {
  std::vector<std::string> refs;
  for (std::int64_t chat : chats) {
    refs.push_back(chat_ref_json(chat));
  }
  return td::json_encode<std::string>(td::json_object([&](auto &r) {
    r("chats", td::json_array(refs, [](const std::string &s) { return td::JsonRaw(s); }));
  }));
}

void folders_conn_closed(std::uint64_t conn) {
  recommended.erase(conn);
}

bool folders_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const struct {
    const char *name;
    void (*run)(std::uint64_t, const std::string &, td::JsonObject &);
  } ours[] = {{"folder.get", folder_get},
              {"folder.save", folder_save},
              {"folder.delete", folder_delete},
              {"folder.leave.options", folder_leave_options},
              {"folder.order", folder_order},
              {"folder.tags", folder_tags},
              {"folder.recommended", [](std::uint64_t conn, const std::string &id, td::JsonObject &) { folder_recommended(conn, id); }},
              {"folder.recommended.add", folder_recommended_add},
              {"folder.chat", folder_chat},
              {"folder.chat.options", folder_chat_options}};
  for (const auto &entry : ours) {
    if (cmd == entry.name) {
      if (!link_ready()) {
        server.reply_error(conn, id, "unlinked", "not logged in");
      } else {
        entry.run(conn, id, req);
      }
      return true;
    }
  }
  return false;
}

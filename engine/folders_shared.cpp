// The shared folders' requests: folder.links, folder.link.options, folder.link.save, folder.link.delete, folder.join,
// folder.news and folder.news.done. link.open's addlist answer is in invites.cpp.

#include "engine.h"

namespace {

using td_api::make_object;

// A chatFolderInviteLink as folder.links and folder.link.save answer it.
std::string link_json(const td_api::chatFolderInviteLink &l) {
  std::vector<std::string> refs;
  for (std::int64_t chat : l.chat_ids_) {
    refs.push_back(chat_ref_json(chat));
  }
  return td::json_encode<std::string>(td::json_object([&](auto &r) {
    r("link", l.invite_link_);
    r("name", l.name_);
    r("chats", td::json_array(refs, [](const std::string &s) { return td::JsonRaw(s); }));
  }));
}

void folder_links(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  if (!folder_field(conn, id, req, folder)) {
    return;
  }
  tdlib.send(make_object<td_api::getChatFolderInviteLinks>(static_cast<std::int32_t>(folder)), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    std::vector<std::string> links;
    for (const auto &l : static_cast<const td_api::chatFolderInviteLinks &>(*o).invite_links_) {
      if (l) {
        links.push_back(link_json(*l));
      }
    }
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("links", td::json_array(links, [](const std::string &s) { return td::JsonRaw(s); }));
                    })));
  });
}

void folder_link_options(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  if (!folder_field(conn, id, req, folder)) {
    return;
  }
  tdlib.send(make_object<td_api::getChatsForChatFolderInviteLink>(static_cast<std::int32_t>(folder)), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    server.reply_ok(conn, id, chat_refs_json(static_cast<const td_api::chats &>(*o).chat_ids_));
  });
}

void folder_link_save(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  std::vector<std::int64_t> chats;
  if (!folder_field(conn, id, req, folder) || !chat_keys_field(conn, id, req, "chats", true, chats)) {
    return;
  }
  if (chats.empty()) {
    return bad_request(conn, id, "chats holds at least one chat");
  }
  td::JsonValue link, name;
  if (optional_field(req, "link", td::JsonValue::Type::String, link) < 0 ||
      optional_field(req, "name", td::JsonValue::Type::String, name) < 0) {
    return bad_request(conn, id, "link and name are strings");
  }
  const std::string text = name.type() == td::JsonValue::Type::String ? name.get_string().str() : std::string();
  const auto target = static_cast<std::int32_t>(folder);
  auto done = [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    server.reply_ok(conn, id, link_json(static_cast<const td_api::chatFolderInviteLink &>(*o)));
  };
  if (link.type() == td::JsonValue::Type::String) {
    tdlib.send(make_object<td_api::editChatFolderInviteLink>(target, link.get_string().str(), text, std::move(chats)),
               done);
  } else {
    tdlib.send(make_object<td_api::createChatFolderInviteLink>(target, text, std::move(chats)), done);
  }
}

void folder_link_delete(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  if (!folder_field(conn, id, req, folder)) {
    return;
  }
  auto link = string_field(req, "link");
  if (link.is_error() || link.ok().empty()) {
    return bad_request(conn, id, "need the field link, one of the folder's links");
  }
  tdlib.send(make_object<td_api::deleteChatFolderInviteLink>(static_cast<std::int32_t>(folder), link.move_as_ok()),
             [conn, id](Obj o) { answer(conn, id, o); });
}

void folder_join(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto link = string_field(req, "link");
  std::vector<std::int64_t> chats;
  if (link.is_error() || link.ok().empty()) {
    return bad_request(conn, id, "need the field link, the addlist link link.open gave");
  }
  if (!chat_keys_field(conn, id, req, "chats", true, chats)) {
    return;
  }
  tdlib.send(make_object<td_api::addChatFolderByInviteLink>(link.move_as_ok(), std::move(chats)),
             [conn, id](Obj o) { answer(conn, id, o); });
}

void folder_news(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  if (!folder_field(conn, id, req, folder)) {
    return;
  }
  tdlib.send(make_object<td_api::getChatFolderNewChats>(static_cast<std::int32_t>(folder)), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    server.reply_ok(conn, id, chat_refs_json(static_cast<const td_api::chats &>(*o).chat_ids_));
  });
}

void folder_news_done(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  std::int64_t folder = 0;
  std::vector<std::int64_t> chats;
  if (!folder_field(conn, id, req, folder) || !chat_keys_field(conn, id, req, "chats", true, chats)) {
    return;
  }
  tdlib.send(make_object<td_api::processChatFolderNewChats>(static_cast<std::int32_t>(folder), std::move(chats)),
             [conn, id](Obj o) { answer(conn, id, o); });
}

}  // namespace

bool folders_shared_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const struct {
    const char *name;
    void (*run)(std::uint64_t, const std::string &, td::JsonObject &);
  } ours[] = {{"folder.links", folder_links},       {"folder.link.options", folder_link_options},
              {"folder.link.save", folder_link_save}, {"folder.link.delete", folder_link_delete},
              {"folder.join", folder_join},         {"folder.news", folder_news},
              {"folder.news.done", folder_news_done}};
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

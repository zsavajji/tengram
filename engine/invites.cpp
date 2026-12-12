// invite.info, invite.accept, link.open and group.join: invite links, Telegram links, and joining a chat.

#include "engine.h"

#include <algorithm>

namespace {

using td_api::make_object;

// A link Telegram does not have (any more): the server's INVITE_HASH_* or TDLib's own "Wrong invite link",
// which it says before asking when it can't read a hash out of the text.
bool invite_invalid(const td_api::error &e) {
  return manage_has(e, "INVITE_HASH_") || manage_has(e, "Wrong invite link");
}

void invite_failed(std::uint64_t conn, const std::string &id, const td_api::error &e, bool accepting) {
  if (invite_invalid(e)) {
    manage_refuse(conn, id, "invite_invalid", e);
  } else if (accepting && (manage_has(e, "USER_BANNED_IN_CHANNEL") || manage_has(e, "CHANNEL_PRIVATE"))) {
    manage_refuse(conn, id, "invite_not_allowed", e);
  } else {
    manage_td_failed(conn, id, e);
  }
}

void invite_check(std::uint64_t conn, const std::string &id, const std::string &link) {
  tdlib.send(make_object<td_api::checkChatInviteLink>(link), [conn, id, link](Obj o) {
    if (auto e = as_error(o)) {
      return invite_failed(conn, id, *e, false);
    }
    const auto &info = static_cast<const td_api::chatInviteLinkInfo &>(*o);
    // chat_id is set for a chat we can read already. accessible_for is set when that is only a look (an invite that
    // shows a channel for a while without joining it): not a member then.
    const bool member = info.chat_id_ != 0 && info.accessible_for_ == 0;
    // After the flush, as a chat the UI may open from chats.db.
    queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                  r("member", td::JsonBool(member));
                  r("jid", info.chat_id_ ? std::to_string(info.chat_id_) : std::string());
                  if (!member) {
                    r("kind", info.type_ && info.type_->get_id() == td_api::inviteLinkChatTypeChannel::ID ? "channel"
                                                                                                           : "group");
                    r("code", link);
                    r("name", info.title_);
                    r("count", info.member_count_);
                  }
                })));
  });
}

void invite_info(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto url = string_field(req, "url");
  if (url.is_error() || url.ok().empty()) {
    return bad_request(conn, id, "need the field url, a t.me invite link");
  }
  invite_check(conn, id, url.ok());
}

// The answer to a join (joinChatByInviteLink, joinChat): the chat's key once the flush has written it, or why not.
void join_result(std::uint64_t conn, const std::string &id, const td_api::Object &o) {
  if (o.get_id() == td_api::chatJoinResultSuccess::ID) {
    return queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                         r("jid", std::to_string(static_cast<const td_api::chatJoinResultSuccess &>(o).chat_id_));
                       })));
  }
  if (o.get_id() == td_api::chatJoinResultRequestSent::ID) {
    return server.reply_error(conn, id, "request_sent", "an admin has to let the request in");
  }
  // Declined, or a guard bot's approval, which Tengram can't give.
  server.reply_error(conn, id, "invite_not_allowed", "the link doesn't let this account in");
}

void invite_accept(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto code = string_field(req, "code");  // kind, jid and name come back too (invite.info's); TDLib needs the link
  if (code.is_error() || code.ok().empty()) {
    return bad_request(conn, id, "need the field code, the link invite.info gave");
  }
  tdlib.send(make_object<td_api::joinChatByInviteLink>(code.move_as_ok()), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return invite_failed(conn, id, *e, true);
    }
    join_result(conn, id, *o);
  });
}

// The reply for a link that is not for the app: the UI opens it in the browser.
void link_browser(std::uint64_t conn, const std::string &id) {
  server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) { r("open", "browser"); })));
}

// A search or a link info that found nothing: a username nobody has, or a text that is no link (TDLib's own 400).
void link_failed(std::uint64_t conn, const std::string &id, const td_api::error &e) {
  if (e.code_ == 400 || manage_has(e, "USERNAME_NOT_OCCUPIED") || manage_has(e, "USERNAME_INVALID")) {
    manage_refuse(conn, id, "link_invalid", e);
  } else {
    manage_td_failed(conn, id, e);
  }
}

// What a link to a chat opens, `msg` being the message it names (0: none): a person's page, a chat we are in (to open
// from chats.db, so after the flush), or a public group or channel we are not in, to offer to join.
void link_chat(std::uint64_t conn, const std::string &id, const td_api::chat &c, std::int64_t msg) {
  const std::string jid = std::to_string(c.id_);
  if (c.type_ && c.type_->get_id() == td_api::chatTypePrivate::ID) {
    return server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                             r("person", jid);
                             r("name", c.title_);
                           })));
  }
  // A row exists for each chat in the main or the archive list, which TDLib says in chat_lists_ (a chat with no message has
  // no position yet).
  if (!c.chat_lists_.empty()) {
    return queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                         r("member", td::JsonBool(true));
                         r("jid", jid);
                         r("msg", msg ? std::to_string(msg) : std::string());
                       })));
  }
  const std::int64_t channel = supergroup_of(c, true);
  const std::int64_t super = channel ? channel : supergroup_of(c, false);
  auto offer = [conn, id, jid, name = c.title_, kind = channel ? "channel" : "group"](std::int32_t count) {
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("member", td::JsonBool(false));
                      r("join", jid);
                      r("kind", kind);
                      r("name", name);
                      r("count", count);
                    })));
  };
  if (!super) {
    return offer(0);
  }
  // Answered from what TDLib holds, no call to Telegram; 0 when it does not know the count.
  tdlib.send(make_object<td_api::getSupergroup>(super), [offer](Obj o) {
    offer(as_error(o) ? 0 : static_cast<const td_api::supergroup &>(*o).member_count_);
  });
}

void link_open(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto url = string_field(req, "url");
  if (url.is_error() || url.ok().empty()) {
    return bad_request(conn, id, "need the field url, a Telegram link");
  }
  tdlib.send(make_object<td_api::getInternalLinkType>(url.ok()), [conn, id](Obj o) {
    if (!o || as_error(o)) {  // not a Telegram link (a 404), or one TDLib can't read
      return link_browser(conn, id);
    }
    switch (o->get_id()) {
      case td_api::internalLinkTypeChatInvite::ID:
        return invite_check(conn, id, static_cast<const td_api::internalLinkTypeChatInvite &>(*o).invite_link_);
      case td_api::internalLinkTypePublicChat::ID:
        return tdlib.send(make_object<td_api::searchPublicChat>(
                              static_cast<const td_api::internalLinkTypePublicChat &>(*o).chat_username_),
                          [conn, id](Obj found) {
                            if (auto e = as_error(found)) {
                              return link_failed(conn, id, *e);
                            }
                            link_chat(conn, id, static_cast<const td_api::chat &>(*found), 0);
                          });
      case td_api::internalLinkTypeMessage::ID:
        return tdlib.send(make_object<td_api::getMessageLinkInfo>(
                              static_cast<const td_api::internalLinkTypeMessage &>(*o).url_),
                          [conn, id](Obj found) {
                            if (auto e = as_error(found)) {
                              return link_failed(conn, id, *e);
                            }
                            const auto &info = static_cast<const td_api::messageLinkInfo &>(*found);
                            if (!info.chat_id_) {  // a chat TDLib can't reach (a private link, and we are not in it)
                              return link_browser(conn, id);
                            }
                            with_chat(conn, id, info.chat_id_,
                                      [conn, id, msg = info.message_ ? info.message_->id_ : std::int64_t{0}](
                                          const td_api::chat &c) { link_chat(conn, id, c, msg); });
                          });
      case td_api::internalLinkTypeBotStart::ID: {  // t.me/bot?start=x: the bot's chat, Start armed with x
        const auto &start = static_cast<const td_api::internalLinkTypeBotStart &>(*o);
        return tdlib.send(make_object<td_api::searchPublicChat>(start.bot_username_),
                          [conn, id, param = start.start_parameter_, now = start.autostart_](Obj found) {
                            if (auto e = as_error(found)) {
                              return link_failed(conn, id, *e);
                            }
                            const auto &c = static_cast<const td_api::chat &>(*found);
                            if (!user_is_bot(person_of(c))) {  // not a bot's: what a link to the chat opens
                              return link_chat(conn, id, c, 0);
                            }
                            server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                                              r("bot", std::to_string(c.id_));
                                              r("name", c.title_);
                                              r("start", param);
                                              r("auto", td::JsonBool(now));
                                            })));
                          });
      }
      case td_api::internalLinkTypeChatFolderInvite::ID: {
        const std::string link = static_cast<const td_api::internalLinkTypeChatFolderInvite &>(*o).invite_link_;
        return tdlib.send(make_object<td_api::checkChatFolderInviteLink>(link), [conn, id, link](Obj found) {
          if (auto e = as_error(found)) {
            return link_failed(conn, id, *e);
          }
          const auto &info = static_cast<const td_api::chatFolderInviteLinkInfo &>(*found);
          const auto &f = info.chat_folder_info_;
          const auto refs = [](const std::vector<std::int64_t> &chats) {
            std::vector<std::string> out;
            for (std::int64_t chat : chats) {
              out.push_back(chat_ref_json(chat));
            }
            return out;
          };
          const auto missing = refs(info.missing_chat_ids_), added = refs(info.added_chat_ids_);
          const auto raw = [](const std::string &s) { return td::JsonRaw(s); };
          server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                            r("addlist", td::json_object([&](auto &a) {
                                a("link", link);
                                a("folder", f ? f->id_ : 0);
                                a("name", f && f->name_ && f->name_->text_ ? f->name_->text_->text_ : std::string());
                                a("missing", td::json_array(missing, raw));
                                a("added", td::json_array(added, raw));
                              }));
                          })));
        });
      }
      default:  // a sticker set, a proxy, a bot's start in a group: nothing the app opens
        return link_browser(conn, id);
    }
  });
}

void group_join(std::uint64_t conn, const std::string &id, std::int64_t chat) {
  tdlib.send(make_object<td_api::joinChat>(chat), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      if (manage_has(*e, "INVITE_REQUEST_SENT")) {
        return manage_refuse(conn, id, "request_sent", *e);
      }
      if (manage_has(*e, "CHANNEL_PRIVATE") || manage_has(*e, "USER_BANNED_IN_CHANNEL") || manage_has(*e, "CHANNELS_TOO_MUCH")) {
        return manage_refuse(conn, id, "invite_not_allowed", *e);
      }
      return manage_td_failed(conn, id, *e);
    }
    join_result(conn, id, *o);
  });
}

}  // namespace

bool invites_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"invite.info", "invite.accept", "link.open", "group.join"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  if (cmd == "invite.info" || cmd == "invite.accept" || cmd == "link.open") {  // no chat
    if (!link_ready()) {
      server.reply_error(conn, id, "unlinked", "not logged in");
    } else if (cmd == "invite.info") {
      invite_info(conn, id, req);
    } else if (cmd == "link.open") {
      link_open(conn, id, req);
    } else {
      invite_accept(conn, id, req);
    }
    return true;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  if (cmd == "group.join") {
    group_join(conn, id, chat);
  }
  return true;
}

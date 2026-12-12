// contact.block, group.participants, group.create, poll.create, secret.start, chat.ttl, chat.pinOrder and chat.readAll:
// people, groups, secret chats, the chat timer and the pinned chats' order.

#include "engine.h"

#include <algorithm>

namespace {

using td_api::make_object;

constexpr std::size_t kGroupName = 128;  // Telegram's longest group name, in characters (TDLib cuts a longer one without a word)
// poll_answer_count_max: 12 until Telegram's config says otherwise, and then TDLib refuses.
constexpr std::size_t kPollOptions = 12;

}  // namespace

void manage_td_failed(std::uint64_t conn, const std::string &id, const td_api::error &e) {
  say("td error: %d %s", e.code_, e.message_.c_str());
  reply_td_error(conn, id, e);
}

namespace {

void bad_chat(std::uint64_t conn, const std::string &id, const char *what) {
  server.reply_error(conn, id, "bad_chat", what);
}

}  // namespace

bool manage_has(const td_api::error &e, const char *part) {
  return e.message_.find(part) != std::string::npos;
}

// An error of ours, worded as the td error is: TDLib's code and message.
void manage_refuse(std::uint64_t conn, const std::string &id, const char *code, const td_api::error &e) {
  say("td error: %d %s", e.code_, e.message_.c_str());
  server.reply_error(conn, id, code, std::to_string(e.code_) + " " + e.message_);
}

namespace {

void contact_block(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  td::JsonValue block;
  if (optional_field(req, "block", td::JsonValue::Type::Boolean, block) != 1) {
    return bad_request(conn, id, "need the field block, true or false");
  }
  with_chat(conn, id, chat, [conn, id, on = block.get_boolean()](const td_api::chat &c) {
    const std::int64_t user = person_of(c);
    if (!user) {
      return bad_chat(conn, id, "not a chat with a person");
    }
    td_api::object_ptr<td_api::BlockList> list;  // null takes the user off the list
    if (on) {
      list = make_object<td_api::blockListMain>();
    }
    tdlib.send(make_object<td_api::setMessageSenderBlockList>(make_object<td_api::messageSenderUser>(user),
                                                              std::move(list)),
               [conn, id](Obj o) { answer(conn, id, o); });
  });
}

// The refusals the UI words (refused: 403 their privacy settings, 409 they are in already); the rest is `td`.
void participants_failed(std::uint64_t conn, const std::string &id, const td_api::error &e) {
  if (manage_has(e, "USER_PRIVACY_RESTRICTED")) {
    say("td error: %d %s", e.code_, e.message_.c_str());
    server.reply_error(conn, id, "refused", "403");
  } else if (manage_has(e, "USER_ALREADY_PARTICIPANT")) {
    say("td error: %d %s", e.code_, e.message_.c_str());
    server.reply_error(conn, id, "refused", "409");
  } else {
    manage_td_failed(conn, id, e);
  }
}

// What Telegram's apps give a new administrator: the rights of a moderator, none to add administrators or stay hidden.
// (can_manage_chat is implied by any other; TDLib sets it.)
td_api::object_ptr<td_api::chatAdministratorRights> default_rights() {
  auto rights = make_object<td_api::chatAdministratorRights>();
  rights->can_change_info_ = rights->can_delete_messages_ = rights->can_invite_users_ = true;
  rights->can_restrict_members_ = rights->can_pin_messages_ = rights->can_manage_video_chats_ = true;
  rights->can_manage_topics_ = true;
  return rights;
}

void group_participants(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto jid = string_field(req, "jid");
  auto action = string_field(req, "action");
  std::int64_t user = 0;
  if (jid.is_error() || !parse_i64(jid.ok(), user) || user <= 0) {
    return bad_request(conn, id, "need the field jid, a string with a user id");
  }
  if (action.is_error() || (action.ok() != "add" && action.ok() != "remove" && action.ok() != "promote" &&
                            action.ok() != "demote")) {
    return bad_request(conn, id, "need the field action: add, remove, promote or demote");
  }
  with_chat(conn, id, chat, [conn, id, chat, user, what = action.ok()](const td_api::chat &c) {
    if (!basic_group_of(c) && !supergroup_of(c, false)) {
      return bad_chat(conn, id, "not a group");
    }
    if (what == "add") {
      // Telegram answers an add it refused for privacy as a list of who failed, not as an error.
      return tdlib.send(make_object<td_api::addChatMember>(chat, user, 100), [conn, id](Obj o) {
        if (auto e = as_error(o)) {
          return participants_failed(conn, id, *e);
        }
        if (!static_cast<const td_api::failedToAddMembers &>(*o).failed_to_add_members_.empty()) {
          return server.reply_error(conn, id, "refused", "403");
        }
        server.reply_ok(conn, id);
      });
    }
    auto done = [conn, id](Obj o) {
      if (auto e = as_error(o)) {
        return participants_failed(conn, id, *e);
      }
      server.reply_ok(conn, id);
    };
    auto member = make_object<td_api::messageSenderUser>(user);
    if (what == "remove") {
      // 0: for good, as Telegram's apps remove from a supergroup; a basic group just drops the member.
      tdlib.send(make_object<td_api::banChatMember>(chat, std::move(member), 0, false), done);
    } else if (what == "promote") {
      tdlib.send(make_object<td_api::setChatMemberStatus>(
                     chat, std::move(member), make_object<td_api::chatMemberStatusAdministrator>(true, default_rights())),
                 done);
    } else {
      tdlib.send(make_object<td_api::setChatMemberStatus>(chat, std::move(member),
                                                          make_object<td_api::chatMemberStatusMember>(0)),
                 done);
    }
  });
}

// The characters of a UTF-8 string: the bytes that do not continue one.
std::size_t characters(const std::string &s) {
  return static_cast<std::size_t>(std::count_if(s.begin(), s.end(), [](char c) { return (c & 0xC0) != 0x80; }));
}

void group_create(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto name = string_field(req, "name");
  td::JsonValue list;
  if (name.is_error() || optional_field(req, "participants", td::JsonValue::Type::Array, list) != 1) {
    return bad_request(conn, id, "need the fields name, a string, and participants, an array of user ids");
  }
  std::vector<std::int64_t> users;
  for (const td::JsonValue &item : list.get_array()) {
    std::int64_t user = 0;
    if (item.type() != td::JsonValue::Type::String || !parse_i64(item.get_string().str(), user) || user <= 0) {
      return bad_request(conn, id, "participants are strings with user ids");
    }
    users.push_back(user);
  }
  // TDLib trims the name and cuts it at 128 characters without an error, so the length is checked here.
  std::string title = name.move_as_ok();
  const std::size_t first = title.find_first_not_of(" \t\r\n");
  title = first == std::string::npos ? "" : title.substr(first, title.find_last_not_of(" \t\r\n") - first + 1);
  if (title.empty()) {
    return bad_request(conn, id, "name must not be empty");
  }
  if (characters(title) > kGroupName) {
    return server.reply_error(conn, id, "name_too_long", "a group name holds at most 128 characters");
  }
  tdlib.send(make_object<td_api::createNewBasicGroupChat>(std::move(users), title, 0), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    const auto &made = static_cast<const td_api::createdBasicGroupChat &>(*o);
    const std::size_t refused = made.failed_to_add_members_ ? made.failed_to_add_members_->failed_to_add_members_.size() : 0;
    // After the flush: the UI opens the chat from chats.db, and updateNewChat came before this answer.
    queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                  r("jid", std::to_string(made.chat_id_));
                  r("refused", static_cast<std::int32_t>(refused));
                })));
  });
}

// The main list's (or a folder's) pinned chats in their new order, top first. TDLib answers with an updateChatPosition for each chat
// that moved (chats.pinned is the position's order), so the rows change with that, not with this reply.
void chat_pin_order(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  td::JsonValue list;
  if (optional_field(req, "ids", td::JsonValue::Type::Array, list) != 1) {
    return bad_request(conn, id, "need the field ids, an array of chat ids");
  }
  std::vector<std::int64_t> chats;
  for (const td::JsonValue &item : list.get_array()) {
    std::int64_t chat = 0;
    if (item.type() != td::JsonValue::Type::String || !parse_i64(item.get_string().str(), chat)) {
      return bad_request(conn, id, "ids are strings with chat ids");
    }
    chats.push_back(chat);
  }
  if (chats.empty()) {  // setPinnedChats with none would unpin them all
    return bad_request(conn, id, "ids holds at least one chat");
  }
  std::int64_t folder = 0;  // a folder's list instead of the main one
  if (!folder_field(conn, id, req, folder, true)) {
    return;
  }
  tdlib.send(make_object<td_api::setPinnedChats>(chat_list_of(folder), std::move(chats)),
             [conn, id](Obj o) {
               if (auto e = as_error(o)) {
                 return manage_td_failed(conn, id, *e);
               }
               server.reply_ok(conn, id);
             });
}

void poll_create(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto question = string_field(req, "question");
  td::JsonValue list, several;
  if (question.is_error() || question.ok().empty() ||
      optional_field(req, "options", td::JsonValue::Type::Array, list) != 1 ||
      optional_field(req, "multiple", td::JsonValue::Type::Boolean, several) < 0) {
    return bad_request(conn, id,
                       "need the fields question, a string that is not empty, options, an array of strings, and "
                       "multiple, true or false");
  }
  std::vector<std::string> options;
  for (td::JsonValue &item : list.get_array()) {
    if (item.type() != td::JsonValue::Type::String || item.get_string().str().empty()) {
      return bad_request(conn, id, "options are strings that are not empty");
    }
    options.push_back(item.get_string().str());
  }
  if (options.size() < 2 || options.size() > kPollOptions) {
    return bad_request(conn, id, "options holds 2 to 12 strings");
  }
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  td_api::object_ptr<td_api::InputMessageReplyTo> reply;
  std::int64_t quiz = -1;  // a quiz's correct option; -1 a regular poll
  if (!topic_thread_fields(conn, id, req, topic, thread) || !quote_field(conn, id, req, reply) ||
      !whole_field(conn, id, req, "quiz", 0, kPollOptions - 1, true, quiz)) {
    return;
  }
  const bool multiple = several.type() == td::JsonValue::Type::Boolean && several.get_boolean();
  if (quiz >= static_cast<std::int64_t>(options.size()) || (quiz >= 0 && multiple)) {
    return bad_request(conn, id, "quiz is the number of an option (from 0), and a quiz is not multiple");
  }
  // with_chat keeps its callback in a std::function, which can't hold the reply object: the id goes in.
  const std::int64_t quote = reply ? static_cast<const td_api::inputMessageReplyToMessage &>(*reply).message_id_ : 0;
  with_chat(conn, id, chat, [conn, id, chat, topic, thread, multiple, quiz, quote, ask = question.ok(), options](const td_api::chat &c) {
    auto text = [](const std::string &s) {
      return make_object<td_api::formattedText>(s, std::vector<td_api::object_ptr<td_api::textEntity>>());
    };
    std::vector<td_api::object_ptr<td_api::inputPollOption>> choices;
    for (const std::string &option : options) {
      choices.push_back(make_object<td_api::inputPollOption>(text(option), nullptr));
    }
    // A quiz has one correct option, no explanation, and takes no second answer, as Telegram's apps make it.
    td_api::object_ptr<td_api::InputPollType> type;
    if (quiz >= 0) {
      type = make_object<td_api::inputPollTypeQuiz>(std::vector<std::int32_t>{static_cast<std::int32_t>(quiz)}, text(""), nullptr);
    } else {
      type = make_object<td_api::inputPollTypeRegular>(false);
    }
    // Anonymous as Telegram's apps make it in a group, and a channel takes no other. In a chat with a person it is not:
    // nothing is hidden between two people. TDLib takes a poll there only in a chat with a bot or Saved Messages, and
    // answers "Polls can't be sent to the private chat" (a td error) in any other.
    auto content = make_object<td_api::inputMessagePoll>(
        text(ask), std::move(choices), nullptr, nullptr, !person_of(c), multiple, quiz < 0, false,
        std::vector<std::string>(), false, false, std::move(type), 0, 0, false);
    td_api::object_ptr<td_api::InputMessageReplyTo> reply_to;
    if (quote != 0) {
      reply_to = make_object<td_api::inputMessageReplyToMessage>(quote, nullptr, 0, "");
    }
    send_content(conn, id, chat, topic, thread, std::move(reply_to), std::move(content));
  });
}

// A secret chat's timer: TDLib takes any time from 0 and sends it to the other side; Telegram's apps offer up to a week.
constexpr std::int64_t kSecretTtlMax = 604800;
// Any other chat's auto-delete time: a whole number of days up to a year; the server refuses the days it has no setting for.
constexpr std::int64_t kAutoDeleteMax = 365 * 86400;

void start_secret(std::uint64_t conn, const std::string &id, std::int64_t user) {
  tdlib.send(make_object<td_api::createNewSecretChat>(user), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      // A user TDLib has no access to, or none it can ask: not one to start a chat with.
      if (manage_has(*e, "User not found") || manage_has(*e, "Have no access to the user") || manage_has(*e, "Can't create secret chat")) {
        return manage_refuse(conn, id, "bad_request", *e);
      }
      return manage_td_failed(conn, id, *e);
    }
    // After the flush: the UI opens the chat from chats.db, and updateNewChat came before this answer. The chat is
    // pending (chats.secret 1) until the other side comes online and TDLib's updateSecretChat says ready.
    queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                  r("jid", std::to_string(static_cast<const td_api::chat &>(*o).id_));
                })));
  });
}

// `user`, a user id, or `chat`, a chat with a person (whose peer is used); `user` wins when both are there.
void secret_start(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  td::JsonValue by_user, by_chat;
  const int has_user = optional_field(req, "user", td::JsonValue::Type::String, by_user);
  const int has_chat = optional_field(req, "chat", td::JsonValue::Type::String, by_chat);
  std::int64_t n = 0;
  if (has_user < 0 || has_chat < 0 || has_user + has_chat == 0 ||
      !parse_i64(has_user == 1 ? by_user.get_string().str() : by_chat.get_string().str(), n) ||
      (has_user == 1 && n <= 0)) {
    return bad_request(conn, id, "need the field user, a string with a user id, or chat, a chat with a person");
  }
  if (has_user == 1) {
    return start_secret(conn, id, n);
  }
  with_chat(conn, id, n, [conn, id](const td_api::chat &c) {
    const std::int64_t user = person_of(c);
    if (!user) {
      return bad_chat(conn, id, "not a chat with a person");
    }
    start_secret(conn, id, user);
  });
}

void chat_ttl(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  td::JsonValue v;
  std::int64_t secs = 0;
  if (optional_field(req, "secs", td::JsonValue::Type::Number, v) != 1 || !parse_i64(v.get_number().str(), secs) ||
      secs < 0) {
    return bad_request(conn, id, "need the field secs, a whole number of seconds, 0 for off");
  }
  with_chat(conn, id, chat, [conn, id, chat, secs](const td_api::chat &c) {
    const bool secret = c.type_ && c.type_->get_id() == td_api::chatTypeSecret::ID;
    if (secs > (secret ? kSecretTtlMax : kAutoDeleteMax) || (!secret && secs % 86400 != 0)) {
      return bad_request(conn, id, secret ? "secs is 0 to 604800 in a secret chat"
                                          : "secs is 0 or a whole number of days, up to 365");
    }
    tdlib.send(make_object<td_api::setChatMessageAutoDeleteTime>(chat, static_cast<std::int32_t>(secs)),
               [conn, id](Obj o) { answer(conn, id, o); });
  });
}

}  // namespace

bool manage_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"contact.block", "group.participants", "group.create", "poll.create",
                                     "secret.start",  "chat.ttl",           "chat.pinOrder", "chat.readAll"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  if (cmd == "group.create" || cmd == "secret.start" || cmd == "chat.pinOrder" || cmd == "chat.readAll") {  // no chat
    if (!link_ready()) {
      server.reply_error(conn, id, "unlinked", "not logged in");
    } else if (cmd == "group.create") {
      group_create(conn, id, req);
    } else if (cmd == "secret.start") {
      secret_start(conn, id, req);
    } else if (cmd == "chat.pinOrder") {
      chat_pin_order(conn, id, req);
    } else if (cmd == "chat.readAll") {  // every chat, main list then Archived, forums' topics and marked-unread ones too
      std::int64_t folder = 0;
      if (!folder_field(conn, id, req, folder, true)) {
        return true;
      }
      if (folder) {
        tdlib.send(make_object<td_api::readChatList>(chat_list_of(folder)), [conn, id](Obj o) { answer(conn, id, o); });
        return true;
      }
      tdlib.send(make_object<td_api::readChatList>(make_object<td_api::chatListMain>()), [conn, id](Obj o) {
        if (as_error(o)) {
          return answer(conn, id, o);
        }
        tdlib.send(make_object<td_api::readChatList>(make_object<td_api::chatListArchive>()),
                   [conn, id](Obj o2) { answer(conn, id, o2); });
      });
    }
    return true;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  if (cmd == "contact.block") {
    contact_block(conn, id, req, chat);
  } else if (cmd == "group.participants") {
    group_participants(conn, id, req, chat);
  } else if (cmd == "poll.create") {
    poll_create(conn, id, req, chat);
  } else if (cmd == "chat.ttl") {
    chat_ttl(conn, id, req, chat);
  }
  return true;
}

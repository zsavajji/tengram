// bot.press, bot.login, bot.start, bot.keyboard.done, bot.phone and bot.share, and the keyboards' filters (the `bot`
// and `keyboard` events are bots_events.cpp's). A press names its button by (row, col) in the keyboard as inline_rows or
// reply_rows filter it, and by its text: the message is fetched again (TDLib answers from its cache), and a button that
// is no longer there with that text is `changed`.
// Never logged: a password, our phone number, a button's callback data.

#include "engine.h"

#include <algorithm>
#include <iterator>

namespace {

using td_api::make_object;

// The rows without the buttons `hidden` names, and without a row that leaves empty. Pointers into `rows`.
template <class Button, class Hidden>
std::vector<std::vector<const Button *>> kept_rows(const std::vector<std::vector<td_api::object_ptr<Button>>> &rows,
                                                   Hidden hidden) {
  std::vector<std::vector<const Button *>> out;
  for (const auto &row : rows) {
    std::vector<const Button *> kept;
    for (const auto &b : row) {
      if (b && b->type_ && !hidden(b->type_->get_id())) {
        kept.push_back(b.get());
      }
    }
    if (!kept.empty()) {
      out.push_back(std::move(kept));
    }
  }
  return out;
}

}  // namespace

std::vector<std::vector<const td_api::inlineKeyboardButton *>> inline_rows(const td_api::replyMarkupInlineKeyboard &kb) {
  return kept_rows(kb.rows_, [](std::int32_t type) {
    return type == td_api::inlineKeyboardButtonTypeWebApp::ID || type == td_api::inlineKeyboardButtonTypeBuy::ID ||
           type == td_api::inlineKeyboardButtonTypeCallbackGame::ID;
  });
}

std::vector<std::vector<const td_api::keyboardButton *>> reply_rows(const td_api::replyMarkupShowKeyboard &kb) {
  return kept_rows(kb.rows_, [](std::int32_t type) {
    return type == td_api::keyboardButtonTypeWebApp::ID || type == td_api::keyboardButtonTypeRequestManagedBot::ID;
  });
}

namespace {

// A press: the message, the button's place in the filtered keyboard and its text as the UI showed it.
struct Press {
  std::uint64_t conn = 0;
  std::string id;
  std::int64_t chat = 0, msg = 0, row = 0, col = 0;
  std::string text;
};

// id, row, col and text into p (its chat is read already). False after the bad_request reply.
bool press_fields(td::JsonObject &req, Press &p) {
  if (!message_id(p.conn, p.id, req, "id", p.msg) || !whole_field(p.conn, p.id, req, "row", 0, 1000, false, p.row) ||
      !whole_field(p.conn, p.id, req, "col", 0, 1000, false, p.col)) {
    return false;
  }
  auto text = string_field(req, "text");
  if (text.is_error()) {
    bad_request(p.conn, p.id, "need the field text, the button's text");
    return false;
  }
  p.text = text.move_as_ok();
  return true;
}

// Fetches the message and gives `next` the pressed button of its keyboard of type Markup (rows_of filters it), or
// answers `changed` when the keyboard has none there with that text any more.
template <class Markup, class Button, class Next>
void with_button(const Press &p, std::vector<std::vector<const Button *>> (*rows_of)(const Markup &), Next next) {
  tdlib.send(make_object<td_api::getMessage>(p.chat, p.msg), [p, rows_of, next](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(p.conn, p.id, *e);
    }
    const auto &m = static_cast<const td_api::message &>(*o);
    const Button *b = nullptr;
    if (m.reply_markup_ && m.reply_markup_->get_id() == Markup::ID) {
      const auto rows = rows_of(static_cast<const Markup &>(*m.reply_markup_));
      const auto row = static_cast<std::size_t>(p.row), col = static_cast<std::size_t>(p.col);
      if (row < rows.size() && col < rows[row].size() && rows[row][col]->text_ == p.text) {
        b = rows[row][col];
      }
    }
    if (!b) {
      return server.reply_error(p.conn, p.id, "changed", "the keyboard has changed: no such button there now");
    }
    next(m, *b);
  });
}

void reply_json(const Press &p, const std::string &json) {
  server.reply_ok(p.conn, p.id, json);
}

// A callback button's answer: {text, alert}, and the URL to open at once when the bot gave one.
void callback_answered(const Press &p, const Obj &o) {
  if (auto e = as_error(o)) {
    return manage_td_failed(p.conn, p.id, *e);
  }
  const auto &a = static_cast<const td_api::callbackQueryAnswer &>(*o);
  reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
               r("text", a.text_);
               r("alert", td::JsonBool(a.show_alert_));
               if (!a.url_.empty()) {
                 r("url", a.url_);
                 r("now", td::JsonTrue());
               }
             })));
}

// Where a switch-inline button's query goes: this chat, a chat its link names, or one the user picks of these types.
struct Target {
  bool here = false;
  std::int64_t chat = 0;
  std::string name, kind;  // a named chat's title and kind (person, bot, group or channel), as search.chats gives them
  bool users = true, bots = true, groups = true, channels = true;
};

void switch_reply(const Press &p, const std::string &bot, const std::string &query, const Target &t) {
  reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
               r("inline", td::json_object([&](auto &i) {
                   i("bot", bot);
                   i("query", query);
                 }));
               if (t.here) {
                 r("here", td::JsonTrue());
               } else if (t.chat != 0) {
                 r("chat", std::to_string(t.chat));
                 r("name", t.name);
                 r("kind", t.kind);
               } else {
                 r("pick", td::json_object([&](auto &k) {
                     k("users", td::JsonBool(t.users));
                     k("bots", td::JsonBool(t.bots));
                     k("groups", td::JsonBool(t.groups));
                     k("channels", td::JsonBool(t.channels));
                   }));
               }
             })));
}

// The inline bot is the one the message came through, else its sender. A link that names a public chat is resolved;
// any other target the user picks, any chat allowed.
void switch_inline(const Press &p, const td_api::message &m, const td_api::inlineKeyboardButtonTypeSwitchInline &s) {
  std::int64_t bot = m.via_bot_user_id_;
  if (bot == 0 && m.sender_id_ && m.sender_id_->get_id() == td_api::messageSenderUser::ID) {
    bot = static_cast<const td_api::messageSenderUser &>(*m.sender_id_).user_id_;
  }
  const std::string &username = user_username(bot);
  Target t;
  const td_api::TargetChat *target = s.target_chat_.get();
  switch (target ? target->get_id() : 0) {
    case td_api::targetChatCurrent::ID:
      t.here = true;
      break;
    case td_api::targetChatChosen::ID:
      if (const auto &types = static_cast<const td_api::targetChatChosen &>(*target).types_) {
        t.users = types->allow_user_chats_;
        t.bots = types->allow_bot_chats_;
        t.groups = types->allow_group_chats_;
        t.channels = types->allow_channel_chats_;
      }
      break;
    case td_api::targetChatInternalLink::ID: {
      const auto &link = static_cast<const td_api::targetChatInternalLink &>(*target).link_;
      if (link && link->get_id() == td_api::internalLinkTypePublicChat::ID) {
        const std::string &name = static_cast<const td_api::internalLinkTypePublicChat &>(*link).chat_username_;
        return tdlib.send(make_object<td_api::searchPublicChat>(name), [p, username, query = s.query_](Obj o) {
          Target found;  // a chat nobody has: the user picks
          if (!as_error(o)) {
            const auto &c = static_cast<const td_api::chat &>(*o);
            found.chat = c.id_;
            found.name = c.title_;
            const std::int64_t user = c.type_ && c.type_->get_id() == td_api::chatTypePrivate::ID ? person_of(c) : 0;
            found.kind = user ? (user_is_bot(user) ? "bot" : "person") : supergroup_of(c, true) ? "channel" : "group";
          }
          switch_reply(p, username, query, found);
        });
      }
      break;
    }
    default:
      break;
  }
  switch_reply(p, username, s.query_, t);
}

void login_answered(const Press &p, const Obj &o) {
  if (auto e = as_error(o)) {
    return manage_td_failed(p.conn, p.id, *e);
  }
  if (o->get_id() == td_api::loginUrlInfoOpen::ID) {
    const auto &open = static_cast<const td_api::loginUrlInfoOpen &>(*o);
    return reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
                        r("url", open.url_);
                        r("now", td::JsonBool(open.skip_confirmation_));
                      })));
  }
  const auto &ask = static_cast<const td_api::loginUrlInfoRequestConfirmation &>(*o);
  reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
               r("login", td::json_object([&](auto &l) {
                   l("domain", ask.domain_);
                   l("bot", user_name(ask.bot_user_id_, true));
                   l("write", td::JsonBool(ask.request_write_access_));
                 }));
             })));
}

void bot_press(const Press &p, const std::string &password) {
  with_button(p, inline_rows, [p, password](const td_api::message &m, const td_api::inlineKeyboardButton &b) {
    const td_api::InlineKeyboardButtonType &type = *b.type_;
    switch (type.get_id()) {
      case td_api::inlineKeyboardButtonTypeCallback::ID: {
        auto payload =
            make_object<td_api::callbackQueryPayloadData>(static_cast<const td_api::inlineKeyboardButtonTypeCallback &>(type).data_);
        return tdlib.send(make_object<td_api::getCallbackQueryAnswer>(p.chat, p.msg, std::move(payload)),
                          [p](Obj o) { callback_answered(p, o); });
      }
      case td_api::inlineKeyboardButtonTypeCallbackWithPassword::ID: {
        if (password.empty()) {
          return bad_request(p.conn, p.id, "need the field password, the account's password, for this button");
        }
        auto payload = make_object<td_api::callbackQueryPayloadDataWithPassword>(
            password, static_cast<const td_api::inlineKeyboardButtonTypeCallbackWithPassword &>(type).data_);
        return tdlib.send(make_object<td_api::getCallbackQueryAnswer>(p.chat, p.msg, std::move(payload)),
                          [p](Obj o) { callback_answered(p, o); });
      }
      case td_api::inlineKeyboardButtonTypeUrl::ID:
        return reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
                            r("url", static_cast<const td_api::inlineKeyboardButtonTypeUrl &>(type).url_);
                          })));
      case td_api::inlineKeyboardButtonTypeLoginUrl::ID:
        return tdlib.send(make_object<td_api::getLoginUrlInfo>(
                              p.chat, p.msg, static_cast<const td_api::inlineKeyboardButtonTypeLoginUrl &>(type).id_),
                          [p](Obj o) { login_answered(p, o); });
      case td_api::inlineKeyboardButtonTypeUser::ID:
        return tdlib.send(chat_lookup(static_cast<const td_api::inlineKeyboardButtonTypeUser &>(type).user_id_), [p](Obj o) {
          if (auto e = as_error(o)) {
            return manage_td_failed(p.conn, p.id, *e);
          }
          reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
                       r("person", std::to_string(static_cast<const td_api::chat &>(*o).id_));
                     })));
        });
      case td_api::inlineKeyboardButtonTypeCopyText::ID:
        return reply_json(p, td::json_encode<std::string>(td::json_object([&](auto &r) {
                            r("copy", static_cast<const td_api::inlineKeyboardButtonTypeCopyText &>(type).text_);
                          })));
      case td_api::inlineKeyboardButtonTypeSwitchInline::ID:
        return switch_inline(p, m, static_cast<const td_api::inlineKeyboardButtonTypeSwitchInline &>(type));
      default:  // inlineKeyboardButtonTypeDisabled
        return bad_request(p.conn, p.id, "the button is disabled");
    }
  });
}

// The login button's URL with our authorization, after the UI asked the user (`write`: the bot may message us).
void bot_login(const Press &p, bool write) {
  with_button(p, inline_rows, [p, write](const td_api::message &, const td_api::inlineKeyboardButton &b) {
    if (b.type_->get_id() != td_api::inlineKeyboardButtonTypeLoginUrl::ID) {
      return bad_request(p.conn, p.id, "not a login button");
    }
    const std::int64_t button = static_cast<const td_api::inlineKeyboardButtonTypeLoginUrl &>(*b.type_).id_;
    tdlib.send(make_object<td_api::getLoginUrl>(p.chat, p.msg, button, write), [p](Obj o) {
      if (auto e = as_error(o)) {
        return manage_td_failed(p.conn, p.id, *e);
      }
      reply_json(p, td::json_encode<std::string>(
                        td::json_object([&](auto &r) { r("url", static_cast<const td_api::httpUrl &>(*o).url_); })));
    });
  });
}

// Our own contact, as Telegram's apps send it for a share-phone button. Outside a private chat (a positive id is a
// user's) it answers the keyboard's message, so the bot of a group knows whose it is.
void bot_phone(const Press &p) {
  with_button(p, reply_rows, [p](const td_api::message &, const td_api::keyboardButton &b) {
    if (b.type_->get_id() != td_api::keyboardButtonTypeRequestPhoneNumber::ID) {
      return bad_request(p.conn, p.id, "not a share-phone button");
    }
    tdlib.send(make_object<td_api::getMe>(), [p](Obj o) {
      if (auto e = as_error(o)) {
        return manage_td_failed(p.conn, p.id, *e);
      }
      const auto &me = static_cast<const td_api::user &>(*o);
      auto contact = make_object<td_api::contact>(me.phone_number_, me.first_name_, me.last_name_, "", me.id_);
      td_api::object_ptr<td_api::InputMessageReplyTo> reply;
      if (p.chat <= 0) {
        reply = make_object<td_api::inputMessageReplyToMessage>(p.msg, nullptr, 0, "");
      }
      send_content(p.conn, p.id, p.chat, -1, 0, std::move(reply), make_object<td_api::inputMessageContact>(std::move(contact)));
    });
  });
}

// `users` for a pick-users button, `to` (0: not given) for a pick-chat one. TDLib checks the button's limits.
void bot_share(const Press &p, const std::vector<std::int64_t> &users, std::int64_t to) {
  with_button(p, reply_rows, [p, users, to](const td_api::message &, const td_api::keyboardButton &b) {
    auto done = [p](Obj o) { answer(p.conn, p.id, o); };
    auto source = [&p] { return make_object<td_api::keyboardButtonSourceMessage>(p.chat, p.msg); };
    switch (b.type_->get_id()) {
      case td_api::keyboardButtonTypeRequestUsers::ID:
        if (users.empty()) {
          return bad_request(p.conn, p.id, "need the field users, the user ids to share");
        }
        return tdlib.send(make_object<td_api::shareUsersWithBot>(
                              source(), static_cast<const td_api::keyboardButtonTypeRequestUsers &>(*b.type_).id_,
                              std::vector<std::int64_t>(users), false),
                          done);
      case td_api::keyboardButtonTypeRequestChat::ID:
        if (to == 0) {
          return bad_request(p.conn, p.id, "need the field to, the chat to share");
        }
        return tdlib.send(make_object<td_api::shareChatWithBot>(
                              source(), static_cast<const td_api::keyboardButtonTypeRequestChat &>(*b.type_).id_, to, false),
                          done);
      default:
        return bad_request(p.conn, p.id, "not a share button");
    }
  });
}

// bot.share's users (a list of user ids as strings, at least one) and to (a chat id), both optional here.
bool share_fields(const Press &p, td::JsonObject &req, std::vector<std::int64_t> &users, std::int64_t &to) {
  td::JsonValue list, chat;
  const int has_users = optional_field(req, "users", td::JsonValue::Type::Array, list);
  const int has_to = optional_field(req, "to", td::JsonValue::Type::String, chat);
  bool ok = has_users >= 0 && has_to >= 0 && (has_to == 0 || (parse_i64(chat.get_string().str(), to) && to != 0));
  if (ok && has_users == 1) {
    for (const td::JsonValue &item : list.get_array()) {
      std::int64_t user = 0;
      ok = ok && item.type() == td::JsonValue::Type::String && parse_i64(item.get_string().str(), user) && user > 0;
      users.push_back(user);
    }
    ok = ok && !users.empty();
  }
  if (!ok) {
    bad_request(p.conn, p.id, "users is a list of user ids (strings), to a chat id (a string)");
  }
  return ok;
}

void bot_start(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  td::JsonValue v;
  const int has_param = optional_field(req, "param", td::JsonValue::Type::String, v);
  if (has_param < 0) {
    return bad_request(conn, id, "param is a string");
  }
  with_chat(conn, id, chat, [conn, id, chat, param = has_param == 1 ? v.get_string().str() : std::string()](const td_api::chat &c) {
    const std::int64_t bot = c.type_ && c.type_->get_id() == td_api::chatTypePrivate::ID ? person_of(c) : 0;
    if (bot == 0 || !user_is_bot(bot)) {
      return server.reply_error(conn, id, "bad_chat", "not a bot's chat");
    }
    tdlib.send(make_object<td_api::sendBotStartMessage>(bot, chat, param), [conn, id](Obj o) { reply_sent(conn, id, o); });
  });
}

}  // namespace

bool bots_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"bot.press", "bot.login", "bot.start", "bot.keyboard.done", "bot.phone", "bot.share"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  if (cmd == "bot.start") {
    bot_start(conn, id, req, chat);
    return true;
  }
  if (cmd == "bot.keyboard.done") {
    std::int64_t msg = 0;
    if (message_id(conn, id, req, "id", msg)) {
      tdlib.send(make_object<td_api::deleteChatReplyMarkup>(chat, msg), [conn, id](Obj o) { answer(conn, id, o); });
    }
    return true;
  }
  Press p;
  p.conn = conn;
  p.id = id;
  p.chat = chat;
  if (!press_fields(req, p)) {
    return true;
  }
  if (cmd == "bot.press") {
    td::JsonValue v;
    const int has_password = optional_field(req, "password", td::JsonValue::Type::String, v);
    if (has_password < 0) {
      bad_request(conn, id, "password is a string");
    } else {
      bot_press(p, has_password == 1 ? v.get_string().str() : std::string());
    }
  } else if (cmd == "bot.login") {
    td::JsonValue v;
    if (optional_field(req, "write", td::JsonValue::Type::Boolean, v) != 1) {
      bad_request(conn, id, "need the field write, true or false");
    } else {
      bot_login(p, v.get_boolean());
    }
  } else if (cmd == "bot.phone") {
    bot_phone(p);
  } else {
    std::vector<std::int64_t> users;
    std::int64_t to = 0;
    if (share_fields(p, req, users, to)) {
      bot_share(p, users, to);
    }
  }
  return true;
}

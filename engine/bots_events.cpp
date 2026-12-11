// The `bot` and `keyboard` events: a chat's bots (description, commands, whether to offer Start) and its reply keyboard,
// for the chats the UI has open (live_is_open): once after chat.open, then at each change TDLib tells. `keyboard` goes
// at every open, `id: ""` for none, so a keyboard taken away while the chat was closed goes; `bot` for every group.

#include "engine.h"

#include <algorithm>
#include <set>

namespace {

using td_api::make_object;

// The chats bots_open found to be groups (a basic group, a supergroup that is no channel): their full infos' updates
// are `bot` events while they are open. ponytail: never pruned, one id per group opened since the engine started.
std::set<std::int64_t> groups;

// The `keyboard` event of a chat from its reply-markup message; none (nullptr, or a message without a keyboard) is
// `id: ""`.
void send_keyboard(std::int64_t chat, const td_api::message *m) {
  const td_api::ReplyMarkup *markup = m ? m->reply_markup_.get() : nullptr;
  const std::int32_t kind = markup ? markup->get_id() : 0;
  server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) {
    o("ev", "keyboard");
    o("chat", std::to_string(chat));
    if (kind == td_api::replyMarkupShowKeyboard::ID) {
      const auto &k = static_cast<const td_api::replyMarkupShowKeyboard &>(*markup);
      const auto rows = reply_rows(k);
      o("id", std::to_string(m->id_));
      o("rows", td::json_array([&](auto &all) {
          for (const auto &row : rows) {
            all(td::json_array([&](auto &cells) {
              for (const td_api::keyboardButton *b : row) {
                cells(td::json_array([&](auto &one) {
                  one(b->text_);
                  const td_api::KeyboardButtonType &t = *b->type_;
                  switch (t.get_id()) {
                    case td_api::keyboardButtonTypeRequestPhoneNumber::ID:
                      one("ph");
                      break;
                    case td_api::keyboardButtonTypeRequestLocation::ID:
                      one("loc");
                      break;
                    case td_api::keyboardButtonTypeRequestPoll::ID: {
                      const auto &poll = static_cast<const td_api::keyboardButtonTypeRequestPoll &>(t);
                      one("poll");
                      if (poll.force_quiz_ || poll.force_regular_) {
                        one(poll.force_quiz_ ? "quiz" : "regular");
                      }
                      break;
                    }
                    case td_api::keyboardButtonTypeRequestUsers::ID:
                      one("users");
                      one(std::max(1, static_cast<const td_api::keyboardButtonTypeRequestUsers &>(t).max_quantity_));
                      break;
                    case td_api::keyboardButtonTypeRequestChat::ID:
                      one("chat");
                      one(static_cast<const td_api::keyboardButtonTypeRequestChat &>(t).chat_is_channel_ ? "channel" : "group");
                      break;
                    default:  // keyboardButtonTypeText
                      one("t");
                      break;
                  }
                }));
              }
            }));
          }
        }));
      o("resize", td::JsonBool(k.resize_keyboard_));
      o("once", td::JsonBool(k.one_time_));
      o("personal", td::JsonBool(k.is_personal_));
      o("placeholder", k.input_field_placeholder_);
    } else if (kind == td_api::replyMarkupForceReply::ID) {
      o("id", std::to_string(m->id_));
      o("force", td::JsonTrue());
      o("placeholder", static_cast<const td_api::replyMarkupForceReply &>(*markup).input_field_placeholder_);
    } else {
      o("id", "");
    }
  })));
}

const std::vector<td_api::object_ptr<td_api::botCommand>> kNoCommands;

// The `bot` event of a bot's private chat. empty: the chat has no message (the UI offers Start).
void send_bot(std::int64_t chat, const td_api::userFullInfo &info, bool empty) {
  const td_api::botInfo *bot = info.bot_info_.get();
  server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) {
    o("ev", "bot");
    o("chat", std::to_string(chat));
    o("bot", td::JsonTrue());
    o("desc", bot ? bot->description_ : std::string());
    o("commands", td::json_array([&](auto &all) {
        for (const auto &c : bot ? bot->commands_ : kNoCommands) {
          if (c) {
            all(td::json_object([&](auto &one) {
              one("c", c->command_);
              one("d", c->description_);
            }));
          }
        }
      }));
    o("empty", td::JsonBool(empty));
    o("blocked", td::JsonBool(info.block_list_ != nullptr));
  })));
}

// The `bot` event of a group: every command of its bots, [] for none (its bots' commands may just have gone).
void send_commands(std::int64_t chat, const std::vector<td_api::object_ptr<td_api::botCommands>> &bots) {
  server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) {
    o("ev", "bot");
    o("chat", std::to_string(chat));
    o("commands", td::json_array([&](auto &all) {
        for (const auto &b : bots) {
          for (const auto &c : b ? b->commands_ : kNoCommands) {
            if (c) {
              all(td::json_object([&](auto &one) {
                one("c", c->command_);
                one("d", c->description_);
                one("bot", user_username(b->bot_user_id_));
              }));
            }
          }
        }
      }));
  })));
}

}  // namespace

void bots_open(std::int64_t chat) {
  // Only a bot sends keyboards and has commands: a person's chat (a positive id is the user's), a secret chat or a
  // channel in the list needs no request, and has no keyboard.
  ChatBrief brief = {};
  if (chat > 0 ? !user_is_bot(chat) : chat_brief(chat, brief) && brief.kind != 1) {
    return send_keyboard(chat, nullptr);
  }
  tdlib.send(chat_lookup(chat), [chat](Obj o) {
    if (!live_is_open(chat)) {
      return;
    }
    if (as_error(o)) {
      return send_keyboard(chat, nullptr);
    }
    const auto &c = static_cast<const td_api::chat &>(*o);
    if (c.reply_markup_message_id_ == 0) {
      send_keyboard(chat, nullptr);
    } else {
      tdlib.send(make_object<td_api::getMessage>(chat, c.reply_markup_message_id_), [chat](Obj m) {
        if (live_is_open(chat)) {
          send_keyboard(chat, as_error(m) ? nullptr : static_cast<const td_api::message *>(m.get()));
        }
      });
    }
    if (basic_group_of(c) || supergroup_of(c, false)) {
      groups.insert(chat);
    }
    if (c.type_ && c.type_->get_id() == td_api::chatTypePrivate::ID) {
      tdlib.send(make_object<td_api::getUserFullInfo>(person_of(c)), [chat, empty = !c.last_message_](Obj f) {
        if (!as_error(f) && live_is_open(chat)) {
          send_bot(chat, static_cast<const td_api::userFullInfo &>(*f), empty);
        }
      });
    } else if (const std::int64_t basic = basic_group_of(c)) {
      tdlib.send(make_object<td_api::getBasicGroupFullInfo>(basic), [chat](Obj f) {
        if (!as_error(f) && live_is_open(chat)) {
          send_commands(chat, static_cast<const td_api::basicGroupFullInfo &>(*f).bot_commands_);
        }
      });
    } else if (const std::int64_t super = supergroup_of(c, false)) {
      tdlib.send(make_object<td_api::getSupergroupFullInfo>(super), [chat](Obj f) {
        if (!as_error(f) && live_is_open(chat)) {
          send_commands(chat, static_cast<const td_api::supergroupFullInfo &>(*f).bot_commands_);
        }
      });
    }
  });
}

// A full info names its user or group, not the chat: TDLib's chat id of a user is the user's id, of a basic group its
// id negated, of a supergroup -1000000000000 minus its id.
void bots_update(td_api::Object &update) {
  switch (update.get_id()) {
    case td_api::updateChatReplyMarkup::ID: {
      const auto &u = static_cast<const td_api::updateChatReplyMarkup &>(update);
      if (live_is_open(u.chat_id_)) {
        send_keyboard(u.chat_id_, u.reply_markup_message_.get());
      }
      break;
    }
    case td_api::updateChatLastMessage::ID: {
      // Clear chat took the last message: the UI offers Start again. (The empty of a `bot` event is only worked out at
      // chat.open and at a full info's update, neither of which comes then.)
      const auto &u = static_cast<const td_api::updateChatLastMessage &>(update);
      const std::int64_t chat = u.chat_id_;
      if (!u.last_message_ && chat > 0 && live_is_open(chat) && user_is_bot(chat)) {
        tdlib.send(make_object<td_api::getUserFullInfo>(chat), [chat](Obj f) {
          if (!as_error(f) && live_is_open(chat)) {
            send_bot(chat, static_cast<const td_api::userFullInfo &>(*f), true);
          }
        });
      }
      break;
    }
    case td_api::updateUserFullInfo::ID: {
      const auto &u = static_cast<const td_api::updateUserFullInfo &>(update);
      ChatBrief brief = {};  // a chat with no message is not mirrored, or has no last message
      if (u.user_full_info_ && live_is_open(u.user_id_) && user_is_bot(u.user_id_)) {
        send_bot(u.user_id_, *u.user_full_info_, !(chat_brief(u.user_id_, brief) && brief.has_last));
      }
      break;
    }
    case td_api::updateBasicGroupFullInfo::ID: {
      const auto &u = static_cast<const td_api::updateBasicGroupFullInfo &>(update);
      if (u.basic_group_full_info_ && groups.count(-u.basic_group_id_) && live_is_open(-u.basic_group_id_)) {
        send_commands(-u.basic_group_id_, u.basic_group_full_info_->bot_commands_);
      }
      break;
    }
    case td_api::updateSupergroupFullInfo::ID: {
      const auto &u = static_cast<const td_api::updateSupergroupFullInfo &>(update);
      const std::int64_t chat = -1000000000000LL - u.supergroup_id_;
      if (u.supergroup_full_info_ && groups.count(chat) && live_is_open(chat)) {
        send_commands(chat, u.supergroup_full_info_->bot_commands_);
      }
      break;
    }
    default:
      break;
  }
}

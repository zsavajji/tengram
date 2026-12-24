// The chat and message requests. Replies that tell the UI to read rows wait for the flush that commits them
// (queue_reply).

#include "engine.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <memory>

namespace {

using td_api::make_object;

struct Pinned {
  std::uint64_t conn;
  std::string id;
  std::int64_t chat;
  std::int32_t topic;
  std::int64_t thread;
  std::string query;  // "": the pinned messages; else the messages Telegram's search finds for it
  std::vector<std::int64_t> found;
  int calls = 0;
};

// Pins are asked for, not kept: unpinning leaves no trace. chat.find (query set) walks Telegram's search the same way.
// Pinned rows are written for the preview and jump; a found one's come from the chat.newer window the jump opens.
void fetch_pins(const std::shared_ptr<Pinned> &p, std::int64_t from) {
  const bool pinned = p->query.empty();
  tdlib.send(make_object<td_api::searchChatMessages>(
                 p->chat, topic_object(p->topic, p->thread), p->query, nullptr, from, 0, 100,
                 pinned ? td_api::object_ptr<td_api::SearchMessagesFilter>(make_object<td_api::searchMessagesFilterPinned>())
                        : nullptr),
             [p, pinned](Obj o) {
               if (auto e = as_error(o)) {
                 say("td error: %d %s", e->code_, e->message_.c_str());
                 return reply_td_error(p->conn, p->id, *e);
               }
               auto &r = static_cast<td_api::foundChatMessages &>(*o);
               for (auto &m : r.messages_) {
                 if (m) {
                   if (pinned) {
                     messages_queue(*m);
                   }
                   p->found.push_back(m->id_);
                 }
               }
               if (r.messages_.empty() || r.next_from_message_id_ == 0 || ++p->calls >= 5) {
                 std::sort(p->found.begin(), p->found.end(), std::greater<>());
                 // A page may repeat its `from`.
                 p->found.erase(std::unique(p->found.begin(), p->found.end()), p->found.end());
                 const auto text = [](std::int64_t m) { return std::to_string(m); };
                 return queue_reply(p->conn, p->id, td::json_encode<std::string>(td::json_object([&](auto &out) {
                                      out("ids", td::json_array(p->found, text));
                                    })));
               }
               fetch_pins(p, r.next_from_message_id_);
             });
}

void chat_pins(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int32_t topic = -1;
  if (topic_field(conn, id, req, topic)) {
    fetch_pins(std::make_shared<Pinned>(Pinned{conn, id, chat, topic, 0, "", {}}), 0);
  }
}

// `query` is the text to find, not empty; `topic` or `thread` narrows it to a forum topic or a comment thread.
void chat_find(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto text = string_field(req, "query");
  if (text.is_error() || text.ok().empty()) {
    return bad_request(conn, id, "need the field query, a string that is not empty");
  }
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (topic_thread_fields(conn, id, req, topic, thread)) {
    fetch_pins(std::make_shared<Pinned>(Pinned{conn, id, chat, topic, thread, text.move_as_ok(), {}}), 0);
  }
}

// chat.mention / chat.reaction: the oldest unread mention (or our message with unread reactions), viewed, since
// Telegram reads those only on view. Its row is queued first so the UI can jump to it after the reply.
// ponytail: the oldest of the newest 100; a chat with more reaches the older ones once these are read.
void chat_mention(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat, bool reactions) {
  std::int32_t topic = -1;
  if (!topic_field(conn, id, req, topic)) {
    return;
  }
  tdlib.send(make_object<td_api::searchChatMessages>(chat, topic_object(topic), "", nullptr, 0, 0, 100,
                                                     reactions ? td_api::object_ptr<td_api::SearchMessagesFilter>(
                                                                     make_object<td_api::searchMessagesFilterUnreadReaction>())
                                                               : make_object<td_api::searchMessagesFilterUnreadMention>()),
             [conn, id, chat](Obj o) {
               if (auto e = as_error(o)) {
                 say("td error: %d %s", e->code_, e->message_.c_str());
                 return reply_td_error(conn, id, *e);
               }
               const td_api::message *oldest = nullptr;
               for (const auto &m : static_cast<td_api::foundChatMessages &>(*o).messages_) {
                 if (m && (!oldest || m->id_ < oldest->id_)) {
                   oldest = m.get();
                 }
               }
               if (!oldest) {
                 return server.reply_ok(conn, id, R"({"id":""})");
               }
               const std::int64_t found = oldest->id_;
               messages_queue(*oldest);
               tdlib.send(make_object<td_api::viewMessages>(chat, std::vector<std::int64_t>{found}, nullptr, true),
                          [](Obj o) {
                            if (auto e = as_error(o)) {
                              say("chat.mention/reaction: view: %d %s", e->code_, e->message_.c_str());
                            }
                          });
               queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &out) {
                             out("id", std::to_string(found));
                           })));
             });
}

// chat.set: several calls, one reply.

struct Several {
  std::uint64_t conn;
  std::string id;
  int left = 0;
  bool failed = false, bad_chat = false;  // the first failure
  int code = 0;
  std::string message;
};

void part_done(const std::shared_ptr<Several> &s, const td_api::error *e, bool lookup) {
  if (e) {
    say("td error: %d %s", e->code_, e->message_.c_str());
    if (!s->failed) {
      s->failed = true;
      s->bad_chat = lookup;
      s->code = e->code_;
      s->message = e->message_;
    }
  }
  if (--s->left > 0) {
    return;
  }
  if (!s->failed) {
    server.reply_ok(s->conn, s->id);
  } else if (s->bad_chat) {
    server.reply_error(s->conn, s->id, "bad_chat", s->message);
  } else {
    reply_td_error(s->conn, s->id, td_api::error(s->code, s->message));
  }
}

void chat_set(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  td::JsonValue pin, archive, unread, mute, translate;
  const int has_pin = optional_field(req, "pin", td::JsonValue::Type::Boolean, pin);
  const int has_archive = optional_field(req, "archive", td::JsonValue::Type::Boolean, archive);
  const int has_unread = optional_field(req, "unread", td::JsonValue::Type::Boolean, unread);
  const int has_mute = optional_field(req, "mute", td::JsonValue::Type::Number, mute);
  double until = 0;  // unix seconds; 0 off; -1 always
  if (has_mute == 1) {
    char *end = nullptr;
    const std::string number = mute.get_number().str();
    until = std::strtod(number.c_str(), &end);
    if (*end || !std::isfinite(until) || until != std::floor(until) || until < -1) {
      return bad_request(conn, id, "mute is unix seconds, 0 or -1");
    }
  }
  const int has_translate = optional_field(req, "translate", td::JsonValue::Type::String, translate);
  const std::string lang = has_translate == 1 ? translate.get_string().str() : std::string();
  if (has_translate == 1 && !lang.empty() && !language_code(lang)) {
    return bad_request(conn, id, "translate is a language code or an empty string");
  }
  if (has_pin < 0 || has_archive < 0 || has_unread < 0 || has_mute < 0 || has_translate < 0) {
    return bad_request(conn, id, "pin, archive and unread are true or false, mute is a number, translate a string");
  }
  if (has_pin + has_archive + has_unread + has_mute + has_translate == 0) {
    return bad_request(conn, id, "at least one of pin, mute, archive, unread, translate");
  }
  std::int64_t folder = 0;  // the folder's own pin
  if (!folder_field(conn, id, req, folder, true)) {
    return;
  }
  if (folder && !has_pin) {
    return bad_request(conn, id, "folder goes with pin");
  }
  if (has_translate) {
    chats_set_translate(chat, lang);  // local: no TDLib call
  }
  if (has_pin + has_archive + has_unread + has_mute == 0) {
    return server.reply_ok(conn, id);
  }

  auto several = std::make_shared<Several>();
  several->conn = conn;
  several->id = id;
  several->left = has_pin + has_archive + has_unread + has_mute;  // each is one part, answered once
  auto part = [several](Obj o) {
    part_done(several, as_error(o), false);
  };
  if (has_pin) {
    tdlib.send(make_object<td_api::toggleChatIsPinned>(chat_list_of(folder), chat, pin.get_boolean()),
               part);
  }
  if (has_archive) {
    td_api::object_ptr<td_api::ChatList> list;
    if (archive.get_boolean()) {
      list = make_object<td_api::chatListArchive>();
    } else {
      list = make_object<td_api::chatListMain>();
    }
    tdlib.send(make_object<td_api::addChatToList>(chat, std::move(list)), part);
  }
  if (has_unread) {
    tdlib.send(make_object<td_api::toggleChatIsMarkedAsUnread>(chat, unread.get_boolean()), part);
  }
  if (has_mute) {
    // The chat's other notification settings stay as they are: ask for them, change the mute, send them back.
    const std::int64_t at = until;
    tdlib.send(make_object<td_api::getChat>(chat), [several, chat, at](Obj o) {
      if (auto e = as_error(o)) {
        return part_done(several, e, true);
      }
      auto settings = std::move(static_cast<td_api::chat &>(*o).notification_settings_);
      if (!settings) {
        settings = make_object<td_api::chatNotificationSettings>();
      }
      settings->use_default_mute_for_ = false;
      if (at == -1) {
        settings->mute_for_ = 0x7fffffff;
      } else if (at == 0) {
        settings->mute_for_ = 0;
      } else {
        settings->mute_for_ = static_cast<std::int32_t>(std::max<std::int64_t>(1, std::min<std::int64_t>(
                                  at - std::time(nullptr), 0x7fffffff)));
      }
      tdlib.send(make_object<td_api::setChatNotificationSettings>(chat, std::move(settings)),
                 [several](Obj o2) { part_done(several, as_error(o2), false); });
    });
  }
}

void msg_delete(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  td::JsonValue list, everyone;
  if (optional_field(req, "ids", td::JsonValue::Type::Array, list) != 1 ||
      optional_field(req, "everyone", td::JsonValue::Type::Boolean, everyone) != 1) {
    return bad_request(conn, id, "need ids, an array of message ids, and everyone, true or false");
  }
  std::vector<std::int64_t> ids;
  for (const td::JsonValue &item : list.get_array()) {
    std::int64_t n = 0;
    if (item.type() != td::JsonValue::Type::String || !parse_i64(item.get_string().str(), n) || n <= 0) {
      return bad_request(conn, id, "ids are strings with message ids");
    }
    ids.push_back(n);
  }
  if (ids.empty() || ids.size() > 100) {
    return bad_request(conn, id, "ids holds 1 to 100 message ids");
  }
  // The rows go when Telegram's updateDeleteMessages comes.
  tdlib.send(make_object<td_api::deleteMessages>(chat, std::move(ids), everyone.get_boolean()),
             [conn, id](Obj o) { answer(conn, id, o); });
}

// `chat` is the message's chat, `to` the target and `topic` its forum topic. TDLib answers the new messages (null for
// one it left out); `{id}` is the first's. `copy` sends it without naming the original sender.
void msg_forward(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  auto text = string_field(req, "to");
  std::int64_t to = 0;
  if (text.is_error() || !parse_i64(text.ok(), to)) {
    return bad_request(conn, id, "need the field to, a string with a chat number");
  }
  std::int32_t topic = -1;
  if (!topic_field(conn, id, req, topic)) {
    return;
  }
  td::JsonValue want;
  const int has_copy = optional_field(req, "copy", td::JsonValue::Type::Boolean, want);
  if (has_copy < 0) {
    return bad_request(conn, id, "copy is true or false");
  }
  const bool copy = has_copy == 1 && want.get_boolean();
  tdlib.send(make_object<td_api::forwardMessages>(to, topic_object(topic), chat, std::vector<std::int64_t>{message},
                                                  nullptr, copy, false),
             [conn, id](Obj o) {
               if (auto e = as_error(o)) {
                 say("td error: %d %s", e->code_, e->message_.c_str());
                 return reply_td_error(conn, id, *e);
               }
               std::string first;
               for (auto &m : static_cast<td_api::messages &>(*o).messages_) {
                 if (m) {
                   messages_queue(*m);
                   if (first.empty()) {
                     first = std::to_string(m->id_);
                   }
                 }
               }
               mark_dirty(true);  // just sent here: the bubble shows without the 50 ms wait
               if (first.empty()) {
                 return reply_td_error(conn, id, td_api::error(400, "the message can't be forwarded"));
               }
               queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) { r("id", first); })));
             });
}

// One emoji reaction on or off; the row follows updateMessageInteractionInfo. Adding replaces ours if one is the max.
// ponytail: no take-all-back (setMessageReactions is bot-only); custom-emoji and paid reactions unhandled.
void msg_react(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  auto emoji = string_field(req, "emoji");
  td::JsonValue remove;
  if (emoji.is_error() || emoji.ok().empty() || optional_field(req, "remove", td::JsonValue::Type::Boolean, remove) < 0) {
    return bad_request(conn, id, "need the field emoji, a string that is not empty; remove is true or false");
  }
  // Telegram's reactions carry no emoji selector (U+FE0F) and TDLib compares exactly: the keyboard's "❤️" is refused.
  std::string plain = emoji.ok();
  for (size_t at; (at = plain.find("\xEF\xB8\x8F")) != std::string::npos;) {
    plain.erase(at, 3);
  }
  if (plain.empty()) {
    return bad_request(conn, id, "need the field emoji, a string that is not empty; remove is true or false");
  }
  auto type = make_object<td_api::reactionTypeEmoji>(plain);
  auto done = [conn, id](Obj o) { answer(conn, id, o); };
  if (remove.type() == td::JsonValue::Type::Boolean && remove.get_boolean()) {
    tdlib.send(make_object<td_api::removeMessageReaction>(chat, message, std::move(type)), done);
  } else {
    tdlib.send(make_object<td_api::addMessageReaction>(chat, message, std::move(type), false, true), done);
  }
}

// The emoji reactions a message allows (TDLib refuses the rest). `top` is Telegram's bar in order; `all` is top,
// recent, then popular, each once. Both empty when the message takes none.
// ponytail: premium-only and custom-emoji reactions are left out; Telegram's own apps show them to Premium accounts.
void msg_reactions(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  tdlib.send(make_object<td_api::getMessageAvailableReactions>(chat, message, 8), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      return reply_td_error(conn, id, *e);
    }
    auto &found = static_cast<td_api::availableReactions &>(*o);
    std::vector<std::string> top, all;
    const auto add = [&all](const std::vector<td_api::object_ptr<td_api::availableReaction>> &list,
                            std::vector<std::string> *first) {
      for (const auto &r : list) {
        if (!r || !r->type_ || r->type_->get_id() != td_api::reactionTypeEmoji::ID || r->needs_premium_) {
          continue;
        }
        const std::string &emoji = static_cast<const td_api::reactionTypeEmoji &>(*r->type_).emoji_;
        if (first) {
          first->push_back(emoji);
        }
        if (std::find(all.begin(), all.end(), emoji) == all.end()) {
          all.push_back(emoji);
        }
      }
    };
    add(found.top_reactions_, &top);
    add(found.recent_reactions_, nullptr);
    add(found.popular_reactions_, nullptr);
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("top", td::json_array(top, [](const std::string &s) { return s; }));
                      r("all", td::json_array(all, [](const std::string &s) { return s; }));
                    })));
  });
}

// Who reacted, 50 a call from `offset` ("" the newest); `next` is the following call's, "" at the end. One person has a
// row for each of their reactions; `emoji` is "" for a custom emoji or the paid reaction.
void msg_reactors(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  td::JsonValue offset;
  const int has_offset = optional_field(req, "offset", td::JsonValue::Type::String, offset);
  if (has_offset < 0) {
    return bad_request(conn, id, "offset is a string");
  }
  tdlib.send(make_object<td_api::getMessageAddedReactions>(
                 chat, message, nullptr, has_offset == 1 ? offset.get_string().str() : std::string(), 50),
             [conn, id](Obj o) {
               if (auto e = as_error(o)) {
                 say("td error: %d %s", e->code_, e->message_.c_str());
                 return reply_td_error(conn, id, *e);
               }
               const auto &found = static_cast<const td_api::addedReactions &>(*o);
               std::vector<std::int64_t> missing;  // the users whose photo is not here
               server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                             r("total", found.total_count_);
                             r("people", td::json_array([&](auto &people) {
                               for (const auto &re : found.reactions_) {
                                 if (!re || !re->sender_id_) {
                                   continue;
                                 }
                                 const bool user = re->sender_id_->get_id() == td_api::messageSenderUser::ID;
                                 const std::int64_t who =
                                     user ? static_cast<const td_api::messageSenderUser &>(*re->sender_id_).user_id_
                                          : static_cast<const td_api::messageSenderChat &>(*re->sender_id_).chat_id_;
                                 const std::string photo = user ? user_photo(who) : std::string();
                                 if (user && photo.empty()) {
                                   missing.push_back(who);
                                 }
                                 people(td::json_object([&](auto &one) {
                                   one("jid", std::to_string(who));
                                   one("kind", std::string(user ? "user" : "chat"));
                                   one("name", user ? user_name(who, true) : chat_title(who));  // "" when unknown
                                   if (!photo.empty()) {
                                     one("photo", photo);
                                   }
                                   const bool emoji =
                                       re->type_ && re->type_->get_id() == td_api::reactionTypeEmoji::ID;
                                   one("emoji", emoji ? static_cast<const td_api::reactionTypeEmoji &>(*re->type_).emoji_
                                                      : std::string());
                                   if (re->is_outgoing_) {
                                     one("me", td::JsonBool(true));
                                   }
                                 }));
                               }
                             }));
                             r("next", found.next_offset_);
                           })));
               // After the reply: each photo that comes arrives as a `photo` event (user_photo_ask asks a user once).
               for (std::int64_t user : missing) {
                 user_photo_ask(user);
               }
             });
}

// What msg.info has gathered so far.
struct MessageInfo {
  std::int64_t chat = 0, message = 0;
  std::int32_t sent = 0, edited = 0, read_at = 0;
  bool read = false, played = false;
  std::string why;  // why a read message has no time: "old", "theirs" or "ours" (whose privacy setting)
  std::vector<std::pair<std::int64_t, std::int32_t>> people;  // user, when; in a small group
};

void info_reply(std::uint64_t conn, const std::string &id, const MessageInfo &info) {
  std::vector<std::int64_t> missing;  // the users whose photo is not here
  server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                    r("sent", info.sent);
                    r("edited", info.edited);
                    r("read", td::JsonBool(info.read));
                    r("readAt", info.read_at);
                    r("why", info.why);
                    r("played", td::JsonBool(info.played));
                    r("people", td::json_array([&](auto &people) {
                      for (const auto &p : info.people) {
                        const std::string photo = user_photo(p.first);
                        if (photo.empty()) {
                          missing.push_back(p.first);
                        }
                        people(td::json_object([&](auto &one) {
                          one("jid", std::to_string(p.first));
                          one("kind", std::string("user"));
                          one("name", user_name(p.first, true));  // "" when unknown
                          if (!photo.empty()) {
                            one("photo", photo);
                          }
                          one("at", p.second);
                        }));
                      }
                    }));
                  })));
  for (std::int64_t user : missing) {
    user_photo_ask(user);
  }
}

// msg.info: how far a message of ours got. Telegram has the time it was read in a private chat, and who read it in a small
// group, each for some days only: what it no longer tells is left out, never an error.
void msg_info(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  tdlib.send(make_object<td_api::getMessage>(chat, message), [conn, id, chat, message](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      return reply_td_error(conn, id, *e);
    }
    const auto &m = static_cast<const td_api::message &>(*o);
    auto info = std::make_shared<MessageInfo>();
    info->sent = m.date_;
    info->edited = m.edit_date_;
    ChatBrief brief = {};
    info->read = m.is_outgoing_ && chat_brief(chat, brief) && message <= brief.read_outbox;
    if (m.is_outgoing_ && m.content_ && m.content_->get_id() == td_api::messageVoiceNote::ID) {
      info->played = static_cast<const td_api::messageVoiceNote &>(*m.content_).is_listened_;
    } else if (m.is_outgoing_ && m.content_ && m.content_->get_id() == td_api::messageVideoNote::ID) {
      info->played = static_cast<const td_api::messageVideoNote &>(*m.content_).is_viewed_;
    }
    tdlib.send(make_object<td_api::getMessageProperties>(chat, message), [conn, id, chat, message, info](Obj o) {
      if (auto e = as_error(o)) {
        say("td error: %d %s", e->code_, e->message_.c_str());
        return info_reply(conn, id, *info);
      }
      const auto &can = static_cast<const td_api::messageProperties &>(*o);
      if (can.can_get_read_date_) {
        tdlib.send(make_object<td_api::getMessageReadDate>(chat, message), [conn, id, info](Obj o) {
          if (auto e = as_error(o)) {
            say("td error: %d %s", e->code_, e->message_.c_str());
          } else if (o->get_id() == td_api::messageReadDateRead::ID) {
            info->read = true;
            info->read_at = static_cast<const td_api::messageReadDateRead &>(*o).read_date_;
          } else if (o->get_id() == td_api::messageReadDateTooOld::ID) {
            info->why = "old";
          } else if (o->get_id() == td_api::messageReadDateUserPrivacyRestricted::ID) {
            info->why = "theirs";
          } else if (o->get_id() == td_api::messageReadDateMyPrivacyRestricted::ID) {
            info->why = "ours";
          }
          info_reply(conn, id, *info);
        });
      } else if (can.can_get_viewers_) {
        tdlib.send(make_object<td_api::getMessageViewers>(chat, message), [conn, id, info](Obj o) {
          if (auto e = as_error(o)) {
            say("td error: %d %s", e->code_, e->message_.c_str());
          } else {
            for (const auto &v : static_cast<const td_api::messageViewers &>(*o).viewers_) {
              if (v) {
                info->people.emplace_back(v->user_id_, v->view_date_);
              }
            }
          }
          info_reply(conn, id, *info);
        });
      } else {
        info_reply(conn, id, *info);
      }
    });
  });
}

// msg.thread: a channel post's comments live in its discussion group; the answer names that group and the thread's root
// there, which the chat requests take as `chat` and `thread`. `count` is 0 while TDLib has no reply info.
void msg_thread(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  tdlib.send(make_object<td_api::getMessageThread>(chat, message), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      return reply_td_error(conn, id, *e);
    }
    auto &info = static_cast<td_api::messageThreadInfo &>(*o);
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("chat", std::to_string(info.chat_id_));
                      r("thread", std::to_string(info.message_thread_id_));
                      r("name", chat_title(info.chat_id_));
                      r("count", info.reply_info_ ? info.reply_info_->reply_count_ : 0);
                    })));
  });
}

// chat.read of a comment thread: viewed as thread history (Telegram counts its unread by that), leaving the group's
// read marker. Up to `upto`, or the thread's newest comment when 0.
void thread_read(std::int64_t chat, std::int64_t thread, std::int64_t upto,
                 std::function<void(const td_api::error *)> done) {
  const auto view = [chat, done](std::int64_t message) {
    tdlib.send(make_object<td_api::viewMessages>(chat, std::vector<std::int64_t>{message},
                                                 make_object<td_api::messageSourceMessageThreadHistory>(), true),
               [done](Obj o) { done(as_error(o)); });
  };
  if (upto > 0) {
    return view(upto);
  }
  tdlib.send(make_object<td_api::getMessageThread>(chat, thread), [done, view](Obj o) {
    if (auto e = as_error(o)) {
      return done(e);
    }
    const auto &info = static_cast<td_api::messageThreadInfo &>(*o);
    const std::int64_t last = info.reply_info_ ? info.reply_info_->last_message_id_ : 0;
    if (last <= 0) {
      return done(nullptr);
    }
    view(last);
  });
}

// Our answer to a poll: option positions (0-based, as extra.options); none takes the vote back. TDLib refuses what
// the poll does not allow.
void poll_vote(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  auto list = req.extract_optional_field(td::Slice("options"), td::JsonValue::Type::Null);  // any type, null too
  std::vector<std::int32_t> picked;
  if (list.is_ok() && list.ok().type() == td::JsonValue::Type::Array) {
    for (const td::JsonValue &item : list.ok().get_array()) {
      std::int64_t n = 0;
      if (item.type() != td::JsonValue::Type::Number || !parse_i64(item.get_number().str(), n) || n < 0 || n > 1000) {
        return bad_request(conn, id, "options are the numbers of the options, 0 or more");
      }
      picked.push_back(static_cast<std::int32_t>(n));
    }
  } else if (list.is_error() || list.ok().type() != td::JsonValue::Type::Null) {
    return bad_request(conn, id, "options is an array of option numbers, or missing to take the vote back");
  }
  tdlib.send(make_object<td_api::setPollAnswer>(chat, message, std::move(picked)),
             [conn, id](Obj o) { answer(conn, id, o); });
}

}  // namespace

// {text, reply?}: reply is the message the draft replies to as the reply bar shows it ({id, out, sender, text}), when it
// is in this chat and TDLib still has it.
void draft_answer(std::uint64_t conn, const std::string &id, std::int64_t chat, const td_api::draftMessage *d) {
  const std::string text = draft_text(d);
  std::int64_t quote = 0;
  if (!text.empty() && d->reply_to_ && d->reply_to_->get_id() == td_api::inputMessageReplyToMessage::ID) {
    quote = static_cast<const td_api::inputMessageReplyToMessage &>(*d->reply_to_).message_id_;
  }
  auto send = [conn, id, text](const td_api::message *m) {
    server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                      r("text", text);
                      if (m) {
                        bool service = false;
                        const std::string body = one_line(message_body(*m, service));
                        r("reply", td::json_object([&](auto &q) {
                            q("id", std::to_string(m->id_));
                            q("out", td::JsonBool(m->is_outgoing_));
                            q("sender", sender_name(*m));
                            q("text", body);
                          }));
                      }
                    })));
  };
  if (quote == 0) {
    return send(nullptr);
  }
  tdlib.send(make_object<td_api::getMessage>(chat, quote), [send](Obj o) {
    send(as_error(o) ? nullptr : static_cast<const td_api::message *>(o.get()));
  });
}

void draft_get(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  auto got = [conn, id, chat, topic, thread](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      return reply_td_error(conn, id, *e);
    }
    const td_api::draftMessage *d = thread > 0  ? static_cast<td_api::messageThreadInfo &>(*o).draft_message_.get()
                                    : topic > 0 ? static_cast<td_api::forumTopic &>(*o).draft_message_.get()
                                                : static_cast<td_api::chat &>(*o).draft_message_.get();
    draft_answer(conn, id, chat, d);
  };
  if (thread > 0) {
    tdlib.send(make_object<td_api::getMessageThread>(chat, thread), got);
  } else if (topic > 0) {
    tdlib.send(make_object<td_api::getForumTopic>(chat, topic), got);
  } else {
    tdlib.send(make_object<td_api::getChat>(chat), got);
  }
}

bool requests_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"chat.pins", "chat.find", "chat.close", "chat.read", "chat.typing", "chat.set",
                                     "draft.get", "msg.delete", "msg.forward", "msg.react", "msg.reactions", "msg.reactors", "msg.info",
                                     "msg.thread",
                                     "poll.vote", "chat.mention", "chat.reaction"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }

  if (cmd == "chat.pins") {
    chat_pins(conn, id, req, chat);
  } else if (cmd == "chat.find") {
    chat_find(conn, id, req, chat);
  } else if (cmd == "chat.mention" || cmd == "chat.reaction") {
    chat_mention(conn, id, req, chat, cmd == "chat.reaction");
  } else if (cmd == "chat.close") {
    // This connection's one open goes (live.cpp); a close it doesn't hold, as a page's second, sends TDLib nothing.
    if (live_close(conn, chat)) {
      tdlib.send(make_object<td_api::closeChat>(chat), [conn, id](Obj) { server.reply_ok(conn, id); });
    } else {
      server.reply_ok(conn, id);
    }
  } else if (cmd == "chat.read") {
    std::int64_t upto = 0;  // 0: up to the chat's newest message
    td::JsonValue v;
    const int has_upto = optional_field(req, "upto", td::JsonValue::Type::String, v);
    if (has_upto < 0 || (has_upto == 1 && (!parse_i64(v.get_string().str(), upto) || upto <= 0))) {
      bad_request(conn, id, "upto is a string with a message id");
      return true;
    }
    std::int32_t topic = -1;
    std::int64_t thread = 0;
    if (!topic_thread_fields(conn, id, req, topic, thread)) {
      return true;
    }
    auto done = [conn, id](const td_api::error *e) {
      if (e) {
        say("td error: %d %s", e->code_, e->message_.c_str());
        reply_td_error(conn, id, *e);
      } else {
        server.reply_ok(conn, id);
      }
    };
    if (thread > 0) {
      thread_read(chat, thread, upto, done);
      return true;
    }
    const bool known = topic > 0 ? topics_read(chat, topic, done, upto) : chats_read(chat, done, upto);
    if (!known) {
      // At start-up TDLib may not have sent the chat yet: getChat sends its updateNewChat before answering.
      tdlib.send(make_object<td_api::getChat>(chat), [conn, id, chat, topic, upto, done](Obj) {
        const bool now = topic > 0 ? topics_read(chat, topic, done, upto) : chats_read(chat, done, upto);
        if (!now) {
          server.reply_error(conn, id, "bad_chat", "no such chat");
        }
      });
    }
  } else if (cmd == "chat.typing") {
    td::JsonValue on;
    if (optional_field(req, "on", td::JsonValue::Type::Boolean, on) != 1) {
      bad_request(conn, id, "need the field on, true or false");
      return true;
    }
    std::int32_t topic = -1;
    std::int64_t thread = 0;
    if (!topic_thread_fields(conn, id, req, topic, thread)) {
      return true;
    }
    td_api::object_ptr<td_api::ChatAction> action;
    if (on.get_boolean()) {
      action = make_object<td_api::chatActionTyping>();
    } else {
      action = make_object<td_api::chatActionCancel>();
    }
    tdlib.send(make_object<td_api::sendChatAction>(chat, topic_object(topic, thread), "", std::move(action)),
               [conn, id](Obj o) { answer(conn, id, o); });
  } else if (cmd == "chat.set") {
    chat_set(conn, id, req, chat);
  } else if (cmd == "draft.get") {
    draft_get(conn, id, req, chat);
  } else if (cmd == "msg.delete") {
    msg_delete(conn, id, req, chat);
  } else if (cmd == "msg.forward") {
    msg_forward(conn, id, req, chat);
  } else if (cmd == "msg.react") {
    msg_react(conn, id, req, chat);
  } else if (cmd == "msg.reactions") {
    msg_reactions(conn, id, req, chat);
  } else if (cmd == "msg.reactors") {
    msg_reactors(conn, id, req, chat);
  } else if (cmd == "msg.info") {
    msg_info(conn, id, req, chat);
  } else if (cmd == "msg.thread") {
    msg_thread(conn, id, req, chat);
  } else if (cmd == "poll.vote") {
    poll_vote(conn, id, req, chat);
  }
  return true;
}

// bot.share and bot.share.options: a reply keyboard's pick-users and pick-chat buttons. bots.cpp reads the press and finds
// the button (with_reply_button); the work after that is here.

#include "engine.h"

#include <algorithm>
#include <memory>

namespace {

using td_api::make_object;

// What bot.share.options waits for: one answer per candidate, in the candidates' order; the last one sends the reply.
struct Check {
  std::vector<std::int64_t> candidates;
  std::vector<bool> accepted;
  std::size_t left = 0;
};

// Asks TDLib (only_check: from its own cache, no network) about each candidate, `make` building the request; `reply`
// gets the accepted ones when the last answer is in, at once when there are no candidates.
template <class Make, class Reply>
void check_all(std::vector<std::int64_t> candidates, Make make, Reply reply) {
  auto check = std::make_shared<Check>();
  check->candidates = std::move(candidates);
  check->accepted.assign(check->candidates.size(), false);
  check->left = check->candidates.size();
  if (check->left == 0) {
    return reply(std::vector<std::int64_t>());
  }
  for (std::size_t i = 0; i < check->candidates.size(); ++i) {
    tdlib.send(make(check->candidates[i]), [check, i, reply](Obj o) {
      check->accepted[i] = !as_error(o);
      if (--check->left == 0) {
        std::vector<std::int64_t> ok;
        for (std::size_t k = 0; k < check->candidates.size(); ++k) {
          if (check->accepted[k]) {
            ok.push_back(check->candidates[k]);
          }
        }
        reply(ok);
      }
    });
  }
}

// The chats of kind group and channel in the mirror: TDLib's check picks those the button accepts.
void chat_options(const Press &p, std::int32_t button) {
  check_all(
      chats_of_kind(1, 3),
      [p, button](std::int64_t chat) {
        return make_object<td_api::shareChatWithBot>(make_object<td_api::keyboardButtonSourceMessage>(p.chat, p.msg), button,
                                                     chat, true);
      },
      [p](const std::vector<std::int64_t> &ok) {
        server.reply_ok(p.conn, p.id, td::json_encode<std::string>(td::json_object([&](auto &o) {
                          o("chats", td::json_array([&](auto &list) {
                              for (std::int64_t chat : ok) {
                                list(std::to_string(chat));
                              }
                            }));
                        })));
      });
}

// The people we have a chat with and our contacts. A positive chat id is the user's own (a secret chat's is not).
void user_options(const Press &p, std::int32_t button) {
  tdlib.send(make_object<td_api::getContacts>(), [p, button](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(p.conn, p.id, *e);
    }
    std::vector<std::int64_t> candidates = static_cast<const td_api::users &>(*o).user_ids_;
    for (std::int64_t chat : chats_of_kind(0, 0)) {
      if (chat > 0) {
        candidates.push_back(chat);
      }
    }
    std::sort(candidates.begin(), candidates.end());
    candidates.erase(std::unique(candidates.begin(), candidates.end()), candidates.end());
    check_all(
        std::move(candidates),
        [p, button](std::int64_t user) {
          return make_object<td_api::shareUsersWithBot>(make_object<td_api::keyboardButtonSourceMessage>(p.chat, p.msg), button,
                                                        std::vector<std::int64_t>{user}, true);
        },
        [p](const std::vector<std::int64_t> &ok) {
          people_list(ok, [p](const std::string &json) { server.reply_ok(p.conn, p.id, "{\"people\":" + json + "}"); });
        });
  });
}

}  // namespace

// `users` for a pick-users button, `to` (0: not given) for a pick-chat one. TDLib checks the button's limits.
void bot_share(const Press &p, const std::vector<std::int64_t> &users, std::int64_t to) {
  with_reply_button(p, [p, users, to](const td_api::message &, const td_api::keyboardButton &b) {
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

void bot_share_options(const Press &p) {
  with_reply_button(p, [p](const td_api::message &, const td_api::keyboardButton &b) {
    switch (b.type_->get_id()) {
      case td_api::keyboardButtonTypeRequestUsers::ID:
        return user_options(p, static_cast<const td_api::keyboardButtonTypeRequestUsers &>(*b.type_).id_);
      case td_api::keyboardButtonTypeRequestChat::ID:
        return chat_options(p, static_cast<const td_api::keyboardButtonTypeRequestChat &>(*b.type_).id_);
      default:
        return bad_request(p.conn, p.id, "not a share button");
    }
  });
}

// chat.open, chat.history and chat.newer: a page of a chat's, topic's or thread's history, reconciled with its rows.

#include "engine.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <memory>

namespace {

using td_api::make_object;

std::string page_json(const std::string &oldest, const std::string &newest, std::size_t count, bool more) {
  return td::json_encode<std::string>(td::json_object([&](auto &o) {
    o("oldest", oldest);
    o("newest", newest);
    o("count", static_cast<std::int32_t>(count));
    o("more", td::JsonBool(more));
  }));
}

struct Page {
  std::uint64_t conn;
  std::string id;
  std::int64_t chat;
  std::size_t want;  // messages to collect
  std::int64_t upper;  // rows from the page's oldest up to here are reconciled (INT64_MAX: up to its newest)
  std::vector<td_api::object_ptr<td_api::message>> got;  // newest first
  bool more = true;
  int calls = 0;
  bool newer = false;  // chat.newer: upper is the newest message's id + 1, and `more` asks about newer messages
  std::int32_t topic = -1;  // a forum topic's page (its history, its rows reconciled), or -1 for the chat's
  std::int64_t last = 0;    // chat.newer of a topic or a thread: its newest message id when the request began
  std::int64_t thread = 0;  // a comment thread's page: the thread's root id in the discussion group, else 0
  bool rooted = false;      // a thread's page has asked for the root post, once
};

// The newest message the engine knows of in the page's chat, or topic or thread; 0 when there is none.
std::int64_t newest_known(const Page &p) {
  ChatBrief brief = {};
  if (p.topic > 0 || p.thread > 0) {
    return p.last;
  }
  return chat_brief(p.chat, brief) && brief.has_last ? brief.last_id : 0;
}

// The history call of the page. A topic's or a thread's comes from Telegram every time: TDLib keeps no local list of it.
td_api::object_ptr<td_api::Function> history_call(const Page &p, std::int64_t from, int offset, int limit) {
  if (p.thread > 0) {
    return make_object<td_api::getMessageThreadHistory>(p.chat, p.thread, from, offset, limit);
  }
  if (p.topic > 0) {
    return make_object<td_api::getForumTopicHistory>(p.chat, p.topic, from, offset, limit);
  }
  return make_object<td_api::getChatHistory>(p.chat, from, offset, limit, false);
}

void finish(const std::shared_ptr<Page> &p) {
  if (p->got.empty()) {  // nothing to compare with, nothing written, so nothing to wait for
    server.reply_ok(p->conn, p->id, page_json("", "", 0, false));
    return;
  }
  const std::int64_t oldest = p->got.back()->id_;
  const std::int64_t newest = p->got.front()->id_;
  std::int64_t upper = p->upper;
  if (p->newer) {  // the newest message itself is part of the page
    p->more = newest < newest_known(*p);
  }
  // chat.open's and chat.newer's pages reconcile only up to their newest message: rows above came from later updates
  // (or are ours still sending) and would be erased. A deletion above still arrives as updateDeleteMessages.
  if (p->newer || upper == INT64_MAX) {
    upper = newest + 1;
  }
  messages_reconcile(p->chat, p->thread > 0 ? p->thread : p->topic, p->got, oldest, upper);
  queue_reply(p->conn, p->id, page_json(std::to_string(oldest), std::to_string(newest), p->got.size(), p->more));
}

// getMessageThreadHistory leaves the root out, so the post (the group's copy) is fetched and goes below the oldest
// comment. A failure only costs the post.
void add_root(const std::shared_ptr<Page> &p) {
  tdlib.send(make_object<td_api::getMessageThread>(p->chat, p->thread), [p](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
    } else {
      const std::int64_t below = p->got.empty() ? INT64_MAX : p->got.back()->id_;
      for (auto &m : static_cast<td_api::messageThreadInfo &>(*o).messages_) {  // newest first, as the page
        if (m && m->chat_id_ == p->chat && m->id_ < below) {
          p->got.push_back(std::move(m));
        }
      }
    }
    finish(p);
  });
}

// TDLib may answer with fewer messages than asked (often one, the first time), so this asks again from the oldest so
// far. The filter drops from_message_id should TDLib return it with offset 0.
void fetch(const std::shared_ptr<Page> &p, std::int64_t from) {
  const int limit = static_cast<int>(std::min<std::size_t>(100, p->want - p->got.size()));
  tdlib.send(history_call(*p, from, 0, limit), [p, from](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      reply_td_error(p->conn, p->id, *e);
      return;
    }
    const std::size_t before = p->got.size();
    for (auto &m : static_cast<td_api::messages &>(*o).messages_) {
      if (m && (from == 0 || m->id_ < from)) {
        p->got.push_back(std::move(m));
      }
    }
    if (p->got.size() == before) {
      // TDLib answers empty only after trying its database and the server: this is the start of the history.
      if (from != 0) {
        say("history: nothing older than %lld in %lld", static_cast<long long>(from), static_cast<long long>(p->chat));
      }
      p->more = false;
      if (p->thread > 0 && !p->rooted) {
        p->rooted = true;
        return add_root(p);
      }
      return finish(p);
    }
    if (p->got.size() >= p->want || ++p->calls >= 20) {
      return finish(p);
    }
    fetch(p, p->got.back()->id_);
  });
}

// chat.newer's page: the messages after `from`, newest first. Never a negative offset with `from` >= the chat's last
// message id: if TDLib has unloaded that message (closeChat), get_history's CHECK(!have_a_gap) aborts the process. The
// id comes from TDLib's updates, so it is never ahead of TDLib's, and is read again before each call. A topic's or
// thread's page has no such abort; its newest (Page::last) ends the page the same way.
void fetch_newer(const std::shared_ptr<Page> &p, std::int64_t from) {
  if (from >= newest_known(*p)) {
    return finish(p);
  }
  // offset -k, limit k: the k messages above `from`, newest first (near the newest, `from` and older can come back:
  // filtered). A topic's or thread's history answers `from` and k - 1 above, so it asks offset -(k + 1), limit k + 1;
  // -offset must stay under 100.
  const int extra = p->topic > 0 || p->thread > 0 ? 1 : 0;
  const int k = static_cast<int>(std::min<std::size_t>(99 - extra, p->want - p->got.size()));
  tdlib.send(history_call(*p, from, -k - extra, k + extra), [p, from](Obj o) {
    if (auto e = as_error(o)) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      reply_td_error(p->conn, p->id, *e);
      return;
    }
    std::vector<td_api::object_ptr<td_api::message>> batch;
    for (auto &m : static_cast<td_api::messages &>(*o).messages_) {
      if (m && m->id_ > from) {
        batch.push_back(std::move(m));
      }
    }
    if (batch.empty()) {  // TDLib has tried its database and the server: nothing newer, or nothing it can give
      say("history: nothing newer than %lld in %lld", static_cast<long long>(from), static_cast<long long>(p->chat));
      return finish(p);
    }
    p->got.insert(p->got.begin(), std::make_move_iterator(batch.begin()), std::make_move_iterator(batch.end()));
    if (p->got.size() >= p->want || ++p->calls >= 20) {
      return finish(p);
    }
    fetch_newer(p, p->got.front()->id_);
  });
}

// The optional number field "limit", a whole number from 1 to `most`, else 50. False after the reply.
bool parse_limit(std::uint64_t conn, const std::string &id, td::JsonObject &req, long most, long &limit) {
  limit = 50;
  td::JsonValue v;
  const int given = optional_field(req, "limit", td::JsonValue::Type::Number, v);
  if (given == 1) {
    char *end = nullptr;
    const std::string number = v.get_number().str();
    limit = std::strtol(number.c_str(), &end, 10);
    if (*end) {
      limit = 0;
    }
  }
  if (given < 0 || limit < 1 || limit > most) {
    bad_request(conn, id, "limit is a number from 1 to " + std::to_string(most));
    return false;
  }
  return true;
}

void chat_open(std::uint64_t conn, const std::string &id, std::int64_t chat, std::size_t want, std::int32_t topic,
               std::int64_t thread) {
  tdlib.send(chat_lookup(chat), [=](Obj o) {
    if (as_error(o)) {
      return server.reply_error(conn, id, "bad_chat", "no such chat");
    }
    auto opened = [=] {
      bots_open(chat);  // a bot's keyboard and commands
      auto page = std::make_shared<Page>(Page{conn, id, chat, want, INT64_MAX, {}});
      page->topic = topic;
      page->thread = thread;
      if (topic > 0) {
        topics_watch(chat);
      }
      fetch(page, 0);
    };
    // A connection holds one of TDLib's opens (live.cpp): asked again (a page again, a window left), only the page.
    if (live_has(conn, chat)) {
      return opened();
    }
    // Held from the request on, not from TDLib's answer: a chat.close that comes before the answer finds the open and
    // closes it (TDLib takes the two in order). Typing and presence flow for the chat from here.
    live_open(conn, chat);
    tdlib.send(make_object<td_api::openChat>(chat), [=](Obj o2) {
      if (auto e = as_error(o2)) {
        say("td error: %d %s", e->code_, e->message_.c_str());
        live_close(conn, chat);  // TDLib opened nothing
        return reply_td_error(conn, id, *e);
      }
      opened();
    });
  });
}

void chat_history(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t before = 0;
  auto text = string_field(req, "before");
  if (text.is_error() || !parse_i64(text.ok(), before) || before <= 0) {
    return bad_request(conn, id, "need the field before, a string with a message id");
  }
  long limit = 0;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!parse_limit(conn, id, req, 100, limit) || !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  auto page = std::make_shared<Page>(Page{conn, id, chat, static_cast<std::size_t>(limit), before, {}});
  page->topic = topic;
  page->thread = thread;
  fetch(page, before);
}

void newer_start(std::uint64_t conn, const std::string &id, std::int64_t chat, std::int64_t after, std::size_t limit,
                 std::int32_t topic, std::int64_t thread);

void chat_newer(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t after = 0;
  long limit = 0;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!message_id(conn, id, req, "after", after) || !parse_limit(conn, id, req, 100, limit) ||
      !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  // getChat first, as chat.open and topics.list: right after a start the chat may not be in the table yet ("no such chat" to a
  // topic's window 0.4 s after authorizationStateReady, 2026-12-18); TDLib answers after its updates of the chat.
  tdlib.send(chat_lookup(chat), [=](Obj o) {
    ChatBrief brief = {};
    if (as_error(o) || !chat_brief(chat, brief)) {
      return server.reply_error(conn, id, "bad_chat", "no such chat");
    }
    newer_start(conn, id, chat, after, static_cast<std::size_t>(limit), topic, thread);
  });
}

void newer_start(std::uint64_t conn, const std::string &id, std::int64_t chat, std::int64_t after, std::size_t limit,
                 std::int32_t topic, std::int64_t thread) {
  auto page = std::make_shared<Page>(Page{conn, id, chat, limit, 0, {}});
  page->newer = true;
  page->topic = topic;
  page->thread = thread;
  if (thread > 0) {
    // The thread's newest comment is Telegram's to say, as a topic's: the group's own last message is not it.
    tdlib.send(make_object<td_api::getMessageThread>(chat, thread), [page, after](Obj o) {
      if (auto e = as_error(o)) {
        say("td error: %d %s", e->code_, e->message_.c_str());
        return reply_td_error(page->conn, page->id, *e);
      }
      const auto &info = static_cast<td_api::messageThreadInfo &>(*o);
      page->last = info.reply_info_ ? info.reply_info_->last_message_id_ : 0;
      fetch_newer(page, after);
    });
    return;
  }
  if (topic < 0) {
    // Replies at once with the empty page when `after` is the chat's last message or newer.
    return fetch_newer(page, after);
  }
  // The topic's newest message is Telegram's to say: the UI may never have asked for the chat's topics.
  topics_fetch(chat, topic, [page, after](const td_api::error *e, std::int64_t last) {
    if (e) {
      say("td error: %d %s", e->code_, e->message_.c_str());
      return reply_td_error(page->conn, page->id, *e);
    }
    page->last = last;
    fetch_newer(page, after);
  });
}

}  // namespace

bool history_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"chat.open", "chat.history", "chat.newer"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }

  if (cmd == "chat.open") {
    long limit = 0;
    std::int32_t topic = -1;
    std::int64_t thread = 0;
    if (parse_limit(conn, id, req, 200, limit) && topic_thread_fields(conn, id, req, topic, thread)) {
      chat_open(conn, id, chat, static_cast<std::size_t>(limit), topic, thread);
    }
  } else if (cmd == "chat.history") {
    chat_history(conn, id, req, chat);
  } else if (cmd == "chat.newer") {
    chat_newer(conn, id, req, chat);
  }
  return true;
}

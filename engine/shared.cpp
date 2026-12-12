// shared.list and shared.counts: a chat's shared media, the tabs of its info page (Media, Files, Links, Music, Voice).

#include "engine.h"

#include <algorithm>
#include <memory>

namespace {

using td_api::make_object;

constexpr std::int32_t kPage = 50;
constexpr const char *kTabs[] = {"media", "files", "links", "music", "voice"};

// Telegram's Voice tab holds the round videos too.
td_api::object_ptr<td_api::SearchMessagesFilter> tab_filter(const std::string &tab) {
  if (tab == "media") {
    return make_object<td_api::searchMessagesFilterPhotoAndVideo>();
  } else if (tab == "files") {
    return make_object<td_api::searchMessagesFilterDocument>();
  } else if (tab == "links") {
    return make_object<td_api::searchMessagesFilterUrl>();
  } else if (tab == "music") {
    return make_object<td_api::searchMessagesFilterAudio>();
  } else if (tab == "voice") {
    return make_object<td_api::searchMessagesFilterVoiceAndVideoNote>();
  }
  return nullptr;
}

struct Page {
  std::uint64_t conn;
  std::string id;
  std::int64_t chat;
  std::string tab;
  std::vector<std::string> ids;
  int calls = 0;
};

// A page may come back empty with more behind it: it is asked again from there, a few times.
void fetch_page(const std::shared_ptr<Page> &p, std::int64_t from) {
  tdlib.send(make_object<td_api::searchChatMessages>(p->chat, nullptr, "", nullptr, from, 0, kPage, tab_filter(p->tab)),
             [p](Obj o) {
               if (auto e = as_error(o)) {
                 say("td error: %d %s", e->code_, e->message_.c_str());
                 return reply_td_error(p->conn, p->id, *e);
               }
               auto &r = static_cast<td_api::foundChatMessages &>(*o);
               bool any = false;
               for (auto &m : r.messages_) {
                 if (m) {
                   any = true;
                   messages_queue(*m);
                   const std::string key = std::to_string(m->id_);
                   if (std::find(p->ids.begin(), p->ids.end(), key) == p->ids.end()) {
                     p->ids.push_back(key);
                   }
                 }
               }
               if (!any && r.next_from_message_id_ != 0 && ++p->calls < 5) {
                 return fetch_page(p, r.next_from_message_id_);
               }
               const std::string next = r.next_from_message_id_ ? std::to_string(r.next_from_message_id_) : "";
               queue_reply(p->conn, p->id, td::json_encode<std::string>(td::json_object([&](auto &out) {
                             out("ids", td::json_array(p->ids, [](const std::string &s) { return s; }));
                             out("next", next);
                           })));
             });
}

void shared_list(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto tab = string_field(req, "tab");
  if (tab.is_error() || !tab_filter(tab.ok())) {
    return bad_request(conn, id, "need the field tab: media, files, links, music or voice");
  }
  std::int64_t before = 0;
  td::JsonValue v;
  const int has_before = optional_field(req, "before", td::JsonValue::Type::String, v);
  if (has_before < 0 || (has_before == 1 && (!parse_i64(v.get_string().str(), before) || before <= 0))) {
    return bad_request(conn, id, "before is a string with a message id");
  }
  fetch_page(std::make_shared<Page>(Page{conn, id, chat, tab.move_as_ok(), {}}), before);
}

struct Counts {
  std::uint64_t conn = 0;
  std::string id;
  int pending = 5;
  std::int32_t n[5] = {};
  td_api::object_ptr<td_api::error> failed;
};

void shared_counts(std::uint64_t conn, const std::string &id, std::int64_t chat) {
  auto c = std::make_shared<Counts>();
  c->conn = conn;
  c->id = id;
  for (int i = 0; i < 5; ++i) {
    tdlib.send(make_object<td_api::getChatMessageCount>(chat, nullptr, tab_filter(kTabs[i]), false), [c, i](Obj o) {
      if (auto e = as_error(o)) {
        say("td error: %d %s", e->code_, e->message_.c_str());
        if (!c->failed) {
          c->failed = make_object<td_api::error>(e->code_, e->message_);
        }
      } else {
        c->n[i] = static_cast<td_api::count &>(*o).count_;  // -1: TDLib has no count (a secret chat)
      }
      if (--c->pending > 0) {
        return;
      }
      if (c->failed) {
        return reply_td_error(c->conn, c->id, *c->failed);
      }
      server.reply_ok(c->conn, c->id, td::json_encode<std::string>(td::json_object([&](auto &out) {
                        for (int k = 0; k < 5; ++k) {
                          out(td::Slice(kTabs[k]), c->n[k]);
                        }
                      })));
    });
  }
}

}  // namespace

bool shared_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  if (cmd != "shared.list" && cmd != "shared.counts") {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  if (cmd == "shared.list") {
    shared_list(conn, id, req, chat);
  } else {
    shared_counts(conn, id, chat);
  }
  return true;
}

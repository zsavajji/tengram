// search.chats, search.messages, search.recentAdd and search.recentClear: the search page.

#include "engine.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <memory>

namespace {

using td_api::make_object;

constexpr std::int32_t kSearchMax = 50;  // chats from each of TDLib's searches (its recent list holds 50)
constexpr std::int32_t kTopMax = 30;     // getTopChats gives up to 30

// One row of the search page, from what TDLib holds of a chat (its own memory: nothing is asked of Telegram).
struct Found {
  bool ok = false;  // false: the lookup failed, or the chat is of no kind the page has (a secret chat)
  std::string jid, name, kind, username, photo;  // kind: person, bot, group or channel
  std::int32_t count = 0;                        // members or subscribers; 0 for a person or a bot, or unknown
  bool member = false;
  std::int64_t user = 0;  // the user of a person or a bot, whose photo may be asked after the reply
};

struct Search {
  std::uint64_t conn;
  std::string id, tab, text;     // text "" asks for the suggestions (top and recent), else for the results
  std::vector<std::int64_t> ids;  // the first list's chats (top, local), then the second's (recent, global)
  std::size_t split = 0;          // where the second list starts in ids
  std::vector<Found> found;
  std::size_t pending = 0;
};

// The tabs: Chats has the people and the groups, Channels the channels, Apps the bots.
bool tab_has(const std::string &tab, const std::string &kind) {
  return tab == "chats" ? kind == "person" || kind == "group" : kind == (tab == "channels" ? "channel" : "bot");
}

// Asks TDLib for the tab's kind only, so the 50 a search gives are not mostly of another (null: all kinds).
td_api::object_ptr<td_api::SearchChatTypeFilter> tab_filter(const std::string &tab) {
  if (tab == "channels") {
    return make_object<td_api::searchChatTypeFilterChannel>();
  }
  if (tab == "apps") {
    return make_object<td_api::searchChatTypeFilterBot>();
  }
  return nullptr;
}

std::vector<std::int64_t> chat_ids(const Obj &o) {
  return as_error(o) ? std::vector<std::int64_t>() : static_cast<const td_api::chats &>(*o).chat_ids_;
}

std::string first_username(const td_api::usernames *u) {
  return u && !u->active_usernames_.empty() ? u->active_usernames_[0] : std::string();
}

void search_describe(std::int64_t chat, std::function<void(Found)> done) {
  tdlib.send(chat_lookup(chat), [chat, done](Obj o) {
    if (as_error(o)) {
      return done(Found());
    }
    const auto &c = static_cast<const td_api::chat &>(*o);
    Found f;
    f.ok = true;
    f.jid = std::to_string(chat);
    f.name = c.title_;
    f.member = !c.chat_lists_.empty();
    if (c.type_ && c.type_->get_id() == td_api::chatTypePrivate::ID) {
      f.user = person_of(c);
      f.photo = user_photo(f.user);
      return tdlib.send(make_object<td_api::getUser>(f.user), [f, done](Obj u) mutable {
        if (as_error(u)) {
          return done(Found());
        }
        const auto &user = static_cast<const td_api::user &>(*u);
        f.kind = user.type_ && user.type_->get_id() == td_api::userTypeBot::ID ? "bot" : "person";
        f.username = first_username(user.usernames_.get());
        done(std::move(f));
      });
    }
    // A group's or a channel's picture, when TDLib has it here (the `photo` event is for people's alone).
    const td_api::file *small = c.photo_ ? c.photo_->small_.get() : nullptr;
    if (small && small->local_ && small->local_->is_downloading_completed_) {
      f.photo = small->local_->path_;
    }
    if (const std::int64_t basic = basic_group_of(c)) {
      f.kind = "group";
      return tdlib.send(make_object<td_api::getBasicGroup>(basic), [f, done](Obj g) mutable {
        if (as_error(g)) {
          return done(Found());
        }
        f.count = static_cast<const td_api::basicGroup &>(*g).member_count_;
        done(std::move(f));
      });
    }
    const std::int64_t channel = supergroup_of(c, true);
    const std::int64_t super = channel ? channel : supergroup_of(c, false);
    if (!super) {  // a secret chat
      return done(Found());
    }
    f.kind = channel ? "channel" : "group";
    tdlib.send(make_object<td_api::getSupergroup>(super), [f, done](Obj g) mutable {
      if (as_error(g)) {
        return done(Found());
      }
      const auto &group = static_cast<const td_api::supergroup &>(*g);
      f.count = group.member_count_;
      f.username = first_username(group.usernames_.get());
      done(std::move(f));
    });
  });
}

// The reply: the rows of the tab's kinds, each list as TDLib ordered it. The photos of the people and bots that have none
// here are asked after it, and each arrives as a `photo` event.
void search_reply(const std::shared_ptr<Search> &s) {
  std::vector<std::int64_t> missing;
  auto rows = [&](std::size_t from, std::size_t to) {
    return td::json_array([&, from, to](auto &list) {
      for (std::size_t i = from; i < to; ++i) {
        const Found &f = s->found[i];
        if (!f.ok || !tab_has(s->tab, f.kind)) {
          continue;
        }
        if (f.user && f.photo.empty()) {
          missing.push_back(f.user);
        }
        list(td::json_object([&](auto &one) {
          one("jid", f.jid);
          one("name", f.name);
          one("kind", f.kind);
          one("username", f.username);
          one("count", f.count);
          one("member", td::JsonBool(f.member));
          if (!f.photo.empty()) {
            one("photo", f.photo);
          }
        }));
      }
    });
  };
  const bool results = !s->text.empty();
  server.reply_ok(s->conn, s->id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                    // Slices: a ?: of two literals is a const char *, which the builder takes no field name from.
                    r(td::Slice(results ? "local" : "top"), rows(0, s->split));
                    r(td::Slice(results ? "global" : "recent"), rows(s->split, s->found.size()));
                  })));
  for (std::int64_t user : missing) {
    user_photo_ask(user);
  }
}

// Both lists are known: describes every chat of them, and replies when the last is done. A search with text leaves out
// of the second list what the first has; the suggestions do not (a chat can be a top one and a recent one).
void search_go(const std::shared_ptr<Search> &s, std::vector<std::int64_t> first,
               const std::vector<std::int64_t> &second) {
  s->split = first.size();
  s->ids = std::move(first);
  for (std::int64_t chat : second) {
    if (s->text.empty() || std::find(s->ids.begin(), s->ids.begin() + s->split, chat) == s->ids.begin() + s->split) {
      s->ids.push_back(chat);
    }
  }
  s->found.resize(s->ids.size());
  s->pending = s->ids.size();
  if (s->pending == 0) {
    return search_reply(s);
  }
  for (std::size_t slot = 0; slot < s->ids.size(); ++slot) {
    search_describe(s->ids[slot], [s, slot](Found f) {
      s->found[slot] = std::move(f);
      if (--s->pending == 0) {
        search_reply(s);
      }
    });
  }
}

// No text: the people, channels or bots Telegram says the user writes to most (an error gives none: top chats can be
// turned off in the privacy settings), then the chats found before.
void search_suggest(const std::shared_ptr<Search> &s) {
  td_api::object_ptr<td_api::TopChatCategory> category = make_object<td_api::topChatCategoryUsers>();
  if (s->tab == "channels") {
    category = make_object<td_api::topChatCategoryChannels>();
  } else if (s->tab == "apps") {
    category = make_object<td_api::topChatCategoryBots>();
  }
  tdlib.send(make_object<td_api::getTopChats>(std::move(category), kTopMax), [s](Obj top) {
    tdlib.send(make_object<td_api::searchRecentlyFoundChats>("", tab_filter(s->tab), kSearchMax),
               [s, first = chat_ids(top)](Obj recent) { search_go(s, first, chat_ids(recent)); });
  });
}

void add_new(std::vector<std::int64_t> &list, const std::vector<std::int64_t> &more) {
  for (std::int64_t chat : more) {
    if (std::find(list.begin(), list.end(), chat) == list.end()) {
      list.push_back(chat);
    }
  }
}

// The username in a text typed as one, "@name" (letters, digits and _, 4 to 32 of them, a letter first); "" for any other.
std::string typed_username(const std::string &text) {
  if (text.size() < 5 || text.size() > 33 || text[0] != '@' || !std::isalpha(static_cast<unsigned char>(text[1]))) {
    return std::string();
  }
  for (std::size_t i = 2; i < text.size(); ++i) {
    if (!std::isalnum(static_cast<unsigned char>(text[i])) && text[i] != '_') {
      return std::string();
    }
  }
  return text.substr(1);
}

// With text, the second half: the public chats Telegram finds (an error gives none: it refuses a text that is too short).
// A text typed as a username ("@name") also resolves that username, and its chat goes first: Telegram's search does not list
// every public chat to every account. Only for "@name": resolving is rate-limited, every word typed would spend it.
void search_global(const std::shared_ptr<Search> &s, std::vector<std::int64_t> local) {
  tdlib.send(make_object<td_api::searchPublicChats>(s->text, tab_filter(s->tab)), [s, local = std::move(local)](Obj o) {
    const std::string username = typed_username(s->text);
    if (username.empty()) {
      return search_go(s, local, chat_ids(o));
    }
    tdlib.send(make_object<td_api::searchPublicChat>(username), [s, local, found = chat_ids(o)](Obj exact) {
      std::vector<std::int64_t> global;
      if (!as_error(exact)) {
        const std::int64_t chat = static_cast<const td_api::chat &>(*exact).id_;
        if (std::find(local.begin(), local.end(), chat) == local.end()) {
          global.push_back(chat);
        }
      }
      add_new(global, found);
      search_go(s, local, global);
    });
  });
}

// On the chats tab, the address book's people after the chats (a user's chat has their id); then the global half.
void search_people(const std::shared_ptr<Search> &s, std::vector<std::int64_t> local) {
  if (s->tab != "chats") {
    return search_global(s, std::move(local));
  }
  tdlib.send(make_object<td_api::searchContacts>(s->text, kSearchMax), [s, local = std::move(local)](Obj people) mutable {
    if (!as_error(people)) {
      add_new(local, static_cast<const td_api::users &>(*people).user_ids_);
    }
    search_global(s, std::move(local));
  });
}

// With text, the first half: the chats TDLib knows by title or username, then the user's own chats Telegram's server finds
// (searchChatsOnServer: a channel we follow that TDLib hasn't loaded is only there), then the people (search_people).
void search_local(const std::shared_ptr<Search> &s) {
  tdlib.send(make_object<td_api::searchChats>(s->text, tab_filter(s->tab), kSearchMax), [s](Obj o) {
    tdlib.send(make_object<td_api::searchChatsOnServer>(s->text, tab_filter(s->tab), kSearchMax),
               [s, local = chat_ids(o)](Obj mine) mutable {
                 add_new(local, chat_ids(mine));
                 search_people(s, std::move(local));
               });
  });
}

void search_chats(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto text = string_field(req, "query");
  auto tab = string_field(req, "tab");
  if (text.is_error() || tab.is_error() || (tab.ok() != "chats" && tab.ok() != "channels" && tab.ok() != "apps")) {
    return bad_request(conn, id, "need the fields query, a string, and tab: chats, channels or apps");
  }
  auto s = std::make_shared<Search>();
  s->conn = conn;
  s->id = id;
  s->tab = tab.move_as_ok();
  s->text = text.move_as_ok();
  if (s->text.empty()) {
    search_suggest(s);
  } else {
    search_local(s);
  }
}

// search.messages: Telegram's search of the messages of every chat (the search page's "Messages")

constexpr std::int32_t kMessagesPage = 30;

struct Where {
  bool ok = false;  // false: the lookup failed, so its messages are left out
  bool group = false;  // a group: its rows say who wrote the message
  std::string name, photo;
};

struct Hits {
  std::uint64_t conn;
  std::string id;
  std::vector<td_api::object_ptr<td_api::message>> messages;  // in the order Telegram found them
  std::string next;                                            // the offset of the next page, "" when there is none
  std::map<std::int64_t, Where> where;
  std::size_t pending = 0;
};

// Not written to chats.db: the messages are shown on the search page, and a tap opens a window of history at one.
void hits_reply(const std::shared_ptr<Hits> &h) {
  server.reply_ok(h->conn, h->id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                    r("messages", td::json_array([&](auto &list) {
                        for (const auto &m : h->messages) {
                          const Where &w = h->where[m->chat_id_];
                          if (!w.ok) {
                            continue;
                          }
                          bool service = false;
                          const std::string text = message_body(*m, service);
                          const std::string who = w.group ? sender_name(*m) : std::string();
                          list(td::json_object([&](auto &one) {
                            one("chat", std::to_string(m->chat_id_));
                            one("id", std::to_string(m->id_));
                            one("name", w.name);
                            if (!w.photo.empty()) {
                              one("photo", w.photo);
                            }
                            one("sender", who);
                            one("text", text);
                            one("ts", m->date_);
                            one("out", td::JsonBool(m->is_outgoing_));
                          }));
                        }
                      }));
                    r("next", h->next);
                  })));
}

void search_messages(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto text = string_field(req, "query");
  td::JsonValue from;
  const int has_offset = optional_field(req, "offset", td::JsonValue::Type::String, from);
  if (text.is_error() || text.ok().empty() || has_offset < 0) {
    return bad_request(conn, id, "need the field query, a string that is not empty, and offset, a string, when given");
  }
  const std::string offset = has_offset == 1 ? from.get_string().str() : std::string();
  tdlib.send(make_object<td_api::searchMessages>(nullptr, text.ok(), offset, kMessagesPage, nullptr, nullptr, 0, 0),
             [conn, id](Obj o) {
               if (auto e = as_error(o)) {
                 return manage_td_failed(conn, id, *e);
               }
               auto &found = static_cast<td_api::foundMessages &>(*o);
               auto h = std::make_shared<Hits>();
               h->conn = conn;
               h->id = id;
               h->next = found.next_offset_;
               for (auto &m : found.messages_) {
                 if (m) {
                   h->where[m->chat_id_];
                   h->messages.push_back(std::move(m));
                 }
               }
               h->pending = h->where.size();
               if (h->pending == 0) {
                 return hits_reply(h);
               }
               for (const auto &entry : h->where) {
                 const std::int64_t chat = entry.first;
                 tdlib.send(chat_lookup(chat), [h, chat](Obj c) {
                   if (!as_error(c)) {
                     const auto &info = static_cast<const td_api::chat &>(*c);
                     Where &w = h->where[chat];
                     w.ok = true;
                     w.name = info.title_;
                     w.group = basic_group_of(info) != 0 || supergroup_of(info, false) != 0;
                     const td_api::file *small = info.photo_ ? info.photo_->small_.get() : nullptr;
                     if (small && small->local_ && small->local_->is_downloading_completed_) {
                       w.photo = small->local_->path_;
                     }
                   }
                   if (--h->pending == 0) {
                     hits_reply(h);
                   }
                 });
               }
             });
}

}  // namespace

bool search_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"search.chats", "search.messages", "search.recentAdd", "search.recentClear"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  if (cmd == "search.chats" || cmd == "search.messages" || cmd == "search.recentClear") {  // no chat
    if (!link_ready()) {
      server.reply_error(conn, id, "unlinked", "not logged in");
    } else if (cmd == "search.chats") {
      search_chats(conn, id, req);
    } else if (cmd == "search.messages") {
      search_messages(conn, id, req);
    } else if (cmd == "search.recentClear") {
      tdlib.send(make_object<td_api::clearRecentlyFoundChats>(), [conn, id](Obj o) { answer(conn, id, o); });
    }
    return true;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  if (cmd == "search.recentAdd") {  // names a chat, but needs no getChat: TDLib says if it has none
    tdlib.send(make_object<td_api::addRecentlyFoundChat>(chat), [conn, id](Obj o) { answer(conn, id, o); });
  }
  return true;
}

// bot.inline and bot.inline.send: inline mode, `@bot query` typed in any chat. The results are listed as the UI shows
// them (a game, and a results button that opens a web app, are hidden); a thumbnail that is not here yet is downloaded
// and comes as an `inline.thumb` event, unless a newer reply no longer needs it.

#include "engine.h"

#include <sys/stat.h>

#include <algorithm>
#include <map>
#include <memory>

namespace {

using td_api::make_object;

// The thumbnails of the last reply still downloading: file id -> that reply's query. The engine answers one composer, so
// the next reply cancels those it doesn't need itself; a file no longer here (or taken by a newer query) sends no event.
std::map<std::int32_t, std::string> downloading;

// A thumbnail the UI can show (JPEG, PNG or WebP), else nullptr.
const td_api::file *picture(const td_api::thumbnail *t) {
  if (!t || !t->format_) {
    return nullptr;
  }
  switch (t->format_->get_id()) {
    case td_api::thumbnailFormatJpeg::ID:
    case td_api::thumbnailFormatPng::ID:
    case td_api::thumbnailFormatWebp::ID:
      return t->file_.get();
    default:
      return nullptr;
  }
}

// What the UI lists of a result. thumb points into the result.
struct Shown {
  std::string id;
  const char *kind = "";
  std::string title, desc;
  const td_api::file *thumb = nullptr;
  std::int32_t w = 0, h = 0;
  // The content's own file (for a gif: the animation, which the UI fetches with stickers.file) and its minithumbnail, the
  // still of a tile whose thumbnail is no picture (an animated one).
  const td_api::file *own = nullptr;
  const td_api::minithumbnail *mini = nullptr;
};

// A photo result's tile, from its sizes in TDLib's order (smallest first): the first whose shorter side is at least
// 150 px, else the largest with dimensions, else (a web result's sizes are 0 x 0) the first, never the largest. w and h
// are the largest's.
void photo_shown(const td_api::photo &p, Shown &s) {
  const td_api::photoSize *tile = nullptr, *big = nullptr, *first = nullptr;
  for (const auto &z : p.sizes_) {
    if (!z) {
      continue;
    }
    if (!first) {
      first = z.get();
    }
    if (z->width_ > 0 && z->height_ > 0) {
      if (!big || z->width_ * z->height_ > big->width_ * big->height_) {
        big = z.get();
      }
      if (!tile && std::min(z->width_, z->height_) >= 150) {
        tile = z.get();
      }
    }
  }
  const td_api::photoSize *pick = tile ? tile : big ? big : first;
  if (pick) {  // a photo size is always a JPEG
    s.thumb = pick->photo_.get();
  }
  if (big) {
    s.w = big->width_;
    s.h = big->height_;
  }
}

// False for a result the UI doesn't show: a game.
bool shown(const td_api::InlineQueryResult &r, Shown &s) {
  switch (r.get_id()) {
    case td_api::inlineQueryResultArticle::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultArticle &>(r);
      s = {a.id_, "article", a.title_, a.description_, picture(a.thumbnail_.get())};
      return true;
    }
    case td_api::inlineQueryResultPhoto::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultPhoto &>(r);
      s = {a.id_, "photo", a.title_, a.description_};
      if (a.photo_) {
        photo_shown(*a.photo_, s);
      }
      return true;
    }
    case td_api::inlineQueryResultAnimation::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultAnimation &>(r);
      s = {a.id_, "gif", a.title_, ""};
      if (const auto *g = a.animation_.get()) {
        s.thumb = picture(g->thumbnail_.get());
        s.w = g->width_;
        s.h = g->height_;
        s.own = g->animation_.get();
        s.mini = g->minithumbnail_.get();
      }
      return true;
    }
    case td_api::inlineQueryResultSticker::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultSticker &>(r);
      s = {a.id_, "sticker", "", ""};
      if (const auto *t = a.sticker_.get()) {
        s.thumb = picture(t->thumbnail_.get());
        s.w = t->width_;
        s.h = t->height_;
      }
      return true;
    }
    case td_api::inlineQueryResultVideo::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultVideo &>(r);
      s = {a.id_, "video", a.title_, a.description_};
      if (const auto *v = a.video_.get()) {
        s.thumb = picture(v->thumbnail_.get());
        s.w = v->width_;
        s.h = v->height_;
        s.own = v->video_.get();
        s.mini = v->minithumbnail_.get();
      }
      return true;
    }
    case td_api::inlineQueryResultAudio::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultAudio &>(r);
      s = {a.id_, "audio", "", ""};
      if (const auto *t = a.audio_.get()) {
        s.title = t->title_;
        s.desc = t->performer_;
        s.thumb = picture(t->album_cover_thumbnail_.get());
        s.own = t->audio_.get();
        s.mini = t->album_cover_minithumbnail_.get();
      }
      return true;
    }
    case td_api::inlineQueryResultVoiceNote::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultVoiceNote &>(r);
      s = {a.id_, "voice", a.title_, ""};
      return true;
    }
    case td_api::inlineQueryResultDocument::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultDocument &>(r);
      s = {a.id_, "doc", a.title_, a.description_, a.document_ ? picture(a.document_->thumbnail_.get()) : nullptr};
      if (a.document_) {
        s.own = a.document_->document_.get();
        s.mini = a.document_->minithumbnail_.get();
      }
      return true;
    }
    case td_api::inlineQueryResultLocation::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultLocation &>(r);
      s = {a.id_, "location", a.title_, "", picture(a.thumbnail_.get())};
      return true;
    }
    case td_api::inlineQueryResultVenue::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultVenue &>(r);
      s = {a.id_, "venue", a.venue_ ? a.venue_->title_ : "", a.venue_ ? a.venue_->address_ : "", picture(a.thumbnail_.get())};
      return true;
    }
    case td_api::inlineQueryResultContact::ID: {
      const auto &a = static_cast<const td_api::inlineQueryResultContact &>(r);
      s = {a.id_, "contact", "", "", picture(a.thumbnail_.get())};
      if (const auto *k = a.contact_.get()) {
        s.title = k->first_name_ + (k->last_name_.empty() ? "" : " " + k->last_name_);
        s.desc = k->phone_number_;
      }
      return true;
    }
    default:  // inlineQueryResultGame
      return false;
  }
}

bool here(const td_api::file *f) {
  return f && f->local_ && f->local_->is_downloading_completed_;
}

// The minithumbnail (a tiny JPEG) as a file under cache/inline, named after the content's file, for a tile that has no
// picture to download; "" when it can't be written.
std::string mini_path(const td_api::minithumbnail &m, const td_api::file &own) {
  const std::string cache = data_dir + "/cache", dir = cache + "/inline";
  mkdir(cache.c_str(), 0700);
  mkdir(dir.c_str(), 0700);
  const std::string name = own.remote_ && !own.remote_->unique_id_.empty() ? own.remote_->unique_id_ : std::to_string(own.id_);
  const std::string path = dir + "/" + name + ".jpg";
  struct stat st;
  if (stat(path.c_str(), &st) != 0 && !write_file(path, m.data_)) {
    return "";
  }
  return path;
}

// The reply; then each thumbnail not here yet is downloaded and comes as an `inline.thumb` event. location: the bot
// wants the user's position and has none.
void inline_reply(std::uint64_t conn, const std::string &id, const td_api::inlineQueryResults &res,
                  const std::string &placeholder, bool location) {
  const std::string query = std::to_string(res.inline_query_id_);
  std::vector<Shown> list;
  for (const auto &r : res.results_) {
    Shown s;
    if (r && shown(*r, s)) {
      list.push_back(std::move(s));
    }
  }
  const auto *button = res.button_.get();
  const bool start = button && button->type_ && button->type_->get_id() == td_api::inlineQueryResultsButtonTypeStartBot::ID;
  server.reply_ok(conn, id, td::json_encode<std::string>(td::json_object([&](auto &o) {
                    o("query", query);
                    o("next", res.next_offset_);
                    o("placeholder", placeholder);
                    o("location", td::JsonBool(location));
                    o("results", td::json_array([&](auto &all) {
                        for (const Shown &s : list) {
                          all(td::json_object([&](auto &one) {
                            one("id", s.id);
                            one("kind", s.kind);
                            one("title", s.title);
                            one("desc", s.desc);
                            if (here(s.thumb)) {
                              one("thumb", s.thumb->local_->path_);
                            } else if (!s.thumb && s.own && s.mini && !s.mini->data_.empty()) {
                              const std::string still = mini_path(*s.mini, *s.own);
                              if (!still.empty()) {
                                one("thumb", still);
                              }
                            }
                            if (s.own && std::string(s.kind) == "gif") {
                              one("file", std::to_string(s.own->id_));
                            }
                            if (s.w > 0 && s.h > 0) {
                              one("w", s.w);
                              one("h", s.h);
                            }
                          }));
                        }
                      }));
                    if (start) {
                      o("button", td::json_object([&](auto &b) {
                          b("text", button->text_);
                          b("start", static_cast<const td_api::inlineQueryResultsButtonTypeStartBot &>(*button->type_).parameter_);
                        }));
                    }
                  })));
  std::map<std::int32_t, std::string> wanted;
  for (const Shown &s : list) {
    if (s.thumb && !here(s.thumb)) {
      wanted[s.thumb->id_] = query;
    }
  }
  for (const auto &old : downloading) {
    if (!wanted.count(old.first)) {
      tdlib.send(make_object<td_api::cancelDownloadFile>(old.first, false));
    }
  }
  downloading = wanted;
  for (const Shown &s : list) {
    if (s.thumb && !here(s.thumb)) {
      download_path(s.thumb, "inline thumb", [query, result = s.id, file = s.thumb->id_](const std::string &path) {
        auto it = downloading.find(file);
        if (it == downloading.end() || it->second != query) {  // cancelled, or a newer query's now
          return;
        }
        downloading.erase(it);
        if (!path.empty()) {
          server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) {
            o("ev", "inline.thumb");
            o("query", query);
            o("id", result);
            o("path", path);
          })));
        }
      });
    }
  }
}

// One bot.inline: the bot by its username, then its results (or, for a bot that wants a position and got none, none).
struct Ask {
  std::uint64_t conn = 0;
  std::string id;
  std::int64_t chat = 0;
  std::string bot, query, offset;
  bool point = false;
  double lat = 0, lon = 0;
};

void ask_bot(const std::shared_ptr<Ask> &a, std::int64_t user) {
  tdlib.send(make_object<td_api::getUser>(user), [a, user](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(a->conn, a->id, *e);
    }
    const auto &u = static_cast<const td_api::user &>(*o);
    const auto *bot = u.type_ && u.type_->get_id() == td_api::userTypeBot::ID
                          ? static_cast<const td_api::userTypeBot *>(u.type_.get())
                          : nullptr;
    if (!bot || !bot->is_inline_) {
      return server.reply_error(a->conn, a->id, "not_inline", "@" + a->bot + " is no inline bot");
    }
    const std::string placeholder = bot->inline_query_placeholder_;
    // A bot that wants the user's position is asked without one too, as Telegram's apps do: a user who declines to
    // share it still gets results. `location` asks the UI to offer it, and ask again with lat and lon.
    const bool location = bot->need_location_ && !a->point;
    auto where = a->point ? make_object<td_api::location>(a->lat, a->lon, 0) : nullptr;
    tdlib.send(make_object<td_api::getInlineQueryResults>(user, a->chat, std::move(where), a->query, a->offset),
               [a, placeholder, location](Obj r) {
                 if (auto e = as_error(r)) {
                   return manage_td_failed(a->conn, a->id, *e);
                 }
                 inline_reply(a->conn, a->id, static_cast<const td_api::inlineQueryResults &>(*r), placeholder, location);
               });
  });
}

void bot_inline(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto a = std::make_shared<Ask>();
  a->conn = conn;
  a->id = id;
  a->chat = chat;
  auto bot = string_field(req, "bot");
  auto query = string_field(req, "query");
  if (bot.is_error() || bot.ok().empty() || query.is_error()) {
    return bad_request(conn, id, "need the fields bot, the inline bot's username, and query, a string");
  }
  a->bot = bot.move_as_ok();
  a->query = query.move_as_ok();
  td::JsonValue v;
  const int has_offset = optional_field(req, "offset", td::JsonValue::Type::String, v);
  if (has_offset < 0) {
    return bad_request(conn, id, "offset is a string, the previous page's next");
  }
  if (has_offset == 1) {
    a->offset = v.get_string().str();
  }
  constexpr double kNone = 1000;  // outside both ranges
  double lat = kNone, lon = kNone;
  if (!number_field(conn, id, req, "lat", -90, 90, true, lat) || !number_field(conn, id, req, "lon", -180, 180, true, lon)) {
    return;
  }
  if ((lat == kNone) != (lon == kNone)) {
    return bad_request(conn, id, "lat and lon come together");
  }
  a->point = lat != kNone;
  a->lat = lat;
  a->lon = lon;
  tdlib.send(make_object<td_api::searchPublicChat>(a->bot), [a](Obj o) {
    if (auto e = as_error(o)) {  // a username nobody has is no inline bot; anything else is TDLib's
      if (e->code_ == 400 || e->code_ == 404 || manage_has(*e, "USERNAME_")) {
        return manage_refuse(a->conn, a->id, "not_inline", *e);
      }
      return manage_td_failed(a->conn, a->id, *e);
    }
    const auto &c = static_cast<const td_api::chat &>(*o);
    if (!c.type_ || c.type_->get_id() != td_api::chatTypePrivate::ID) {
      return server.reply_error(a->conn, a->id, "not_inline", "@" + a->bot + " is no inline bot");
    }
    ask_bot(a, person_of(c));
  });
}

void inline_send(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto query = string_field(req, "query");
  auto result = string_field(req, "result");
  std::int64_t query_id = 0;
  if (query.is_error() || !parse_i64(query.ok(), query_id) || result.is_error() || result.ok().empty()) {
    return bad_request(conn, id, "need the fields query, bot.inline's query, and result, a result's id");
  }
  td_api::object_ptr<td_api::InputMessageReplyTo> reply;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!quote_field(conn, id, req, reply) || !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  tdlib.send(make_object<td_api::sendInlineQueryResultMessage>(chat, topic_object(topic, thread), std::move(reply), nullptr,
                                                               query_id, result.ok(), false),
             [conn, id](Obj o) { reply_sent(conn, id, o); });
}

// The bots for the composer's "@" list: those used lately from this TDLib, in its order (it keeps them locally, so an
// account that used inline bots elsewhere has none), then the ones Telegram says the user uses most (top chats; an error,
// as when they are turned off in the privacy settings, gives none). Each once; a bot with no username can't be typed.
// A top chat of a bot has its user's id, and TDLib sent that user's updateUser before it answered.
void bot_recent(std::uint64_t conn, const std::string &id) {
  tdlib.send(make_object<td_api::getRecentInlineBots>(), [conn, id](Obj o) {
    if (auto e = as_error(o)) {
      return manage_td_failed(conn, id, *e);
    }
    auto bots = std::make_shared<std::vector<std::int64_t>>(static_cast<const td_api::users &>(*o).user_ids_);
    tdlib.send(make_object<td_api::getTopChats>(make_object<td_api::topChatCategoryInlineBots>(), 20),
               [conn, id, bots](Obj top) {
                 if (!as_error(top)) {
                   for (std::int64_t chat : static_cast<const td_api::chats &>(*top).chat_ids_) {
                     if (chat > 0 && std::find(bots->begin(), bots->end(), chat) == bots->end()) {
                       bots->push_back(chat);
                     }
                   }
                 }
                 server.reply_ok(conn, id, td::json_encode<std::string>(td::json_array([&](auto &list) {
                                   for (std::int64_t bot : *bots) {
                                     if (!user_username(bot).empty()) {
                                       list(td::json_object([&](auto &one) {
                                         one("name", user_username(bot));
                                         one("title", user_name(bot, true));
                                       }));
                                     }
                                   }
                                 })));
               });
  });
}

}  // namespace

bool bots_inline_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  if (cmd == "bot.recent") {  // no chat
    if (link_ready()) {
      bot_recent(conn, id);
    } else {
      server.reply_error(conn, id, "unlinked", "not logged in");
    }
    return true;
  }
  if (cmd != "bot.inline" && cmd != "bot.inline.send") {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  if (cmd == "bot.inline") {
    bot_inline(conn, id, req, chat);
  } else {
    inline_send(conn, id, req, chat);
  }
  return true;
}

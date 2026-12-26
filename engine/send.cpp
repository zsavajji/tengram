// msg.send, media.send, media.album, msg.edit and draft.set: texts with mentions, files with captions, send_content.

#include "engine.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <iterator>

namespace {

using td_api::make_object;

// A text exactly as given, with the entities it has. A draft's: its marks stay as typed, so the composer gets them back.
td_api::object_ptr<td_api::formattedText> plain_text(
    const std::string &text, std::vector<td_api::object_ptr<td_api::textEntity>> entities = {}) {
  return make_object<td_api::formattedText>(text, std::move(entities));
}

// The UTF-16 code units in the first `bytes` bytes of a UTF-8 string, which is how TDLib counts: a character of four
// bytes is two units, any other one.
std::int32_t utf16_units(const std::string &s, std::size_t bytes) {
  std::int32_t units = 0;
  for (std::size_t i = 0; i < bytes; ++i) {
    const unsigned char c = static_cast<unsigned char>(s[i]);
    if ((c & 0xC0) != 0x80) {  // not the middle of a character
      units += c >= 0xF0 ? 2 : 1;
    }
  }
  return units;
}

// One textEntityTypeMentionName per mention, at the first "@name" no earlier mention took, sorted by offset. A mention
// whose "@name" is missing or whose jid is not a user id is skipped.
std::vector<td_api::object_ptr<td_api::textEntity>> mention_entities(
    const std::string &text, const std::vector<std::pair<std::string, std::string>> &mentions) {
  struct Found {
    std::size_t at, size;
    std::int64_t user;
  };
  std::vector<Found> found;
  for (const auto &mention : mentions) {
    std::int64_t user = 0;
    if (mention.second.empty() || !parse_i64(mention.first, user) || user <= 0) {
      continue;
    }
    const std::string needle = "@" + mention.second;
    for (std::size_t at = text.find(needle); at != std::string::npos; at = text.find(needle, at + 1)) {
      const bool taken = std::any_of(found.begin(), found.end(), [&](const Found &f) {
        return at < f.at + f.size && f.at < at + needle.size();
      });
      if (!taken) {
        found.push_back({at, needle.size(), user});
        break;
      }
    }
  }
  std::sort(found.begin(), found.end(), [](const Found &a, const Found &b) { return a.at < b.at; });
  std::vector<td_api::object_ptr<td_api::textEntity>> entities;
  for (const Found &f : found) {
    entities.push_back(make_object<td_api::textEntity>(utf16_units(text, f.at),
                                                       utf16_units(text.substr(f.at, f.size), f.size),
                                                       make_object<td_api::textEntityTypeMentionName>(f.user)));
  }
  return entities;
}

// A typed text: its Telegram Markdown becomes entities by TDLib's parser (parseMarkdown runs only synchronously). The
// entities given (mentions) move to their new places; marks that don't pair stay text.
td_api::object_ptr<td_api::formattedText> typed_text(
    const std::string &text, std::vector<td_api::object_ptr<td_api::textEntity>> entities = {}) {
  Obj parsed = td::ClientManager::execute(make_object<td_api::parseMarkdown>(plain_text(text, std::move(entities))));
  if (parsed && parsed->get_id() == td_api::formattedText::ID) {
    return td_api::move_object_as<td_api::formattedText>(parsed);
  }
  return plain_text(text);
}

void msg_send(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto text = string_field(req, "text");
  if (text.is_error() || text.ok().empty()) {
    return bad_request(conn, id, "need the field text, a string that is not empty");
  }
  td_api::object_ptr<td_api::InputMessageReplyTo> reply;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!quote_field(conn, id, req, reply) || !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  std::vector<std::pair<std::string, std::string>> mentions;  // jid, name
  td::JsonValue list;
  const int has_mentions = optional_field(req, "mentions", td::JsonValue::Type::Array, list);
  if (has_mentions == 1) {
    for (td::JsonValue &item : list.get_array()) {
      if (item.type() != td::JsonValue::Type::Object) {
        return bad_request(conn, id, "mentions are objects with jid and name");
      }
      auto jid = string_field(item.get_object(), "jid");
      auto name = string_field(item.get_object(), "name");
      if (jid.is_error() || name.is_error()) {
        return bad_request(conn, id, "mentions are objects with jid and name, both strings");
      }
      mentions.emplace_back(jid.move_as_ok(), name.move_as_ok());
    }
  } else if (has_mentions < 0) {
    return bad_request(conn, id, "mentions is an array of objects with jid and name");
  }
  // local: the UI's name for the row it already shows; it comes back as extra.local so the message takes exactly that
  // row (quick identical sends can't swap). Only [a-z0-9-]: it goes into JSON unescaped.
  std::string local;
  td::JsonValue lv;
  const int has_local = optional_field(req, "local", td::JsonValue::Type::String, lv);
  if (has_local == 1) {
    local = lv.get_string().str();
    const bool ok = !local.empty() && local.size() <= 32 &&
                    std::all_of(local.begin(), local.end(), [](char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-'; });
    if (!ok) {
      return bad_request(conn, id, "local is a short name of a-z, 0-9 and -");
    }
  } else if (has_local < 0) {
    return bad_request(conn, id, "local is a string");
  }
  auto content = make_object<td_api::inputMessageText>(
      typed_text(text.ok(), mention_entities(text.ok(), mentions)), nullptr, true);
  send_content(conn, id, chat, topic, thread, std::move(reply), std::move(content), local);
}

// The optional field `name`, a whole number from 0 up, into `out` (which stays as it was when the field is
// missing). False after the bad_request reply.
bool size_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, std::int32_t &out) {
  td::JsonValue v;
  int given = optional_field(req, name, td::JsonValue::Type::Number, v);
  if (given == 1) {
    char *end = nullptr;
    const std::string number = v.get_number().str();
    const long n = std::strtol(number.c_str(), &end, 10);
    if (*end || n < 0) {
      given = -1;
    } else {
      out = static_cast<std::int32_t>(std::min<long>(n, INT32_MAX));
    }
  }
  if (given < 0) {
    bad_request(conn, id, std::string(name) + " is a whole number, 0 or more");
    return false;
  }
  return true;
}

// A big-endian number of n bytes.
std::uint64_t be(const unsigned char *p, int n) {
  std::uint64_t v = 0;
  for (int i = 0; i < n; ++i) {
    v = v << 8 | p[i];
  }
  return v;
}

// An MP4's (3GP's, MOV's) length in whole seconds from moov's mvhd box, 0 when unreadable; Telegram shows 0:00
// without it. moov may follow mdat, so top-level boxes are skipped by size.
int video_seconds(const std::string &path) {
  std::FILE *f = std::fopen(path.c_str(), "rb");
  if (!f) {
    return 0;
  }
  int seconds = 0;
  long end = -1;  // the end of the box being looked into: the file, then moov
  if (std::fseek(f, 0, SEEK_END) == 0) {
    end = std::ftell(f);
  }
  long at = 0;
  unsigned char h[32];
  while (end > 0 && at + 8 <= end && std::fseek(f, at, SEEK_SET) == 0 && std::fread(h, 1, 8, f) == 8) {
    std::uint64_t size = be(h, 4);
    long head = 8;
    if (size == 1) {  // the size follows as 64 bits
      if (std::fread(h + 8, 1, 8, f) != 8) {
        break;
      }
      size = be(h + 8, 8);
      head = 16;
    } else if (size == 0) {  // to the end
      size = static_cast<std::uint64_t>(end - at);
    }
    if (size < static_cast<std::uint64_t>(head) || at + static_cast<long>(size) > end) {
      break;
    }
    if (std::memcmp(h + 4, "moov", 4) == 0) {  // look inside it
      end = at + static_cast<long>(size);
      at += head;
      continue;
    }
    if (std::memcmp(h + 4, "mvhd", 4) == 0) {
      // version, flags; then the times, timescale and duration: 4 bytes each in version 0, 8 (but timescale) in 1
      unsigned char b[32];
      if (std::fseek(f, at + head, SEEK_SET) == 0 && std::fread(b, 1, sizeof b, f) == sizeof b) {
        const bool wide = b[0] == 1;
        const std::uint64_t scale = be(b + (wide ? 20 : 12), 4);
        const std::uint64_t length = be(b + (wide ? 24 : 16), wide ? 8 : 4);
        if (scale > 0 && length != (wide ? ~std::uint64_t{0} : 0xFFFFFFFFu)) {
          seconds = static_cast<int>((length + scale / 2) / scale);
        }
      }
      break;
    }
    at += static_cast<long>(size);
  }
  std::fclose(f);
  return seconds;
}

// The extension of a path in lower case, with its dot (".jpg"); "" when the file name has none.
std::string extension(const std::string &path) {
  const std::size_t dot = path.find_last_of("./");
  if (dot == std::string::npos || path[dot] == '/') {
    return "";
  }
  std::string ext = path.substr(dot);
  for (char &c : ext) {
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  }
  return ext;
}

// What Telegram takes of a file (without a Premium account), in bytes.
constexpr std::int64_t kMaxFile = std::int64_t{2000} << 20;

// The content for the file at `path`: its kind from the extension, a document whatever it is when `document` (a
// picture uncompressed). `text` is the caption, "" for none; `once` makes a photo or video view-once. The request's `thumb` is unused: TDLib makes thumbnails.
td_api::object_ptr<td_api::InputMessageContent> file_content(const std::string &path, bool document, std::int32_t width,
                                                             std::int32_t height, const std::string &text,
                                                             bool once = false) {
  auto destruct = [&]() -> td_api::object_ptr<td_api::MessageSelfDestructType> {
    return once ? make_object<td_api::messageSelfDestructTypeImmediately>() : nullptr;
  };
  auto caption = [&]() -> td_api::object_ptr<td_api::formattedText> {
    return text.empty() ? nullptr : typed_text(text);  // null is TDLib's empty caption
  };
  auto file = [&] { return make_object<td_api::inputFileLocal>(path); };

  static const char *const audio[] = {".mp3", ".m4a", ".aac", ".amr", ".ogg", ".wav"};
  const std::string ext = extension(path);
  if (document) {
    return make_object<td_api::inputMessageDocument>(make_object<td_api::inputDocument>(file(), nullptr, false),
                                                     caption());
  }
  if (ext == ".jpg" || ext == ".jpeg") {
    return make_object<td_api::inputMessagePhoto>(
        make_object<td_api::inputPhoto>(file(), nullptr, nullptr, std::vector<std::int32_t>(), width, height),
        caption(), false, destruct(), false);
  }
  if (ext == ".mp4" || ext == ".3gp" || ext == ".mov") {
    return make_object<td_api::inputMessageVideo>(
        make_object<td_api::inputVideo>(file(), nullptr, nullptr, 0, std::vector<std::int32_t>(),
                                        video_seconds(path), width, height, true),
        caption(), false, destruct(), false);
  }
  if (std::find(std::begin(audio), std::end(audio), ext) != std::end(audio)) {
    return make_object<td_api::inputMessageAudio>(make_object<td_api::inputAudio>(file(), nullptr, 0, "", ""),
                                                  caption());
  }
  return make_object<td_api::inputMessageDocument>(make_object<td_api::inputDocument>(file(), nullptr, false),
                                                   caption());
}

// Whether file_content makes a photo or a video of it (else a document or an audio file).
bool picture_content(const std::string &path, bool document) {
  const std::string ext = extension(path);
  return !document && (ext == ".jpg" || ext == ".jpeg" || ext == ".mp4" || ext == ".3gp" || ext == ".mov");
}

// media.send: one file, by file_content, with its caption.
void media_send(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto path = string_field(req, "path");
  std::int64_t bytes = 0;
  if (path.is_error() || !regular_file(path.ok(), bytes) || bytes > kMaxFile) {
    return bad_request(conn, id, "need the field path, the absolute path of a file of at most 2000 MB");
  }
  td_api::object_ptr<td_api::InputMessageReplyTo> reply;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!quote_field(conn, id, req, reply) || !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  td::JsonValue v;
  const int has_caption = optional_field(req, "caption", td::JsonValue::Type::String, v);
  if (has_caption < 0) {
    return bad_request(conn, id, "caption is a string");
  }
  std::int32_t width = 0, height = 0;
  if (!size_field(conn, id, req, "width", width) || !size_field(conn, id, req, "height", height)) {
    return;
  }
  td::JsonValue as_file;
  const int has_file = optional_field(req, "file", td::JsonValue::Type::Boolean, as_file);
  if (has_file < 0) {
    return bad_request(conn, id, "file is true or false");
  }
  const bool document = has_file == 1 && as_file.get_boolean();  // a picture as it is, not as a compressed photo
  td::JsonValue view_once;
  const int has_once = optional_field(req, "once", td::JsonValue::Type::Boolean, view_once);
  const bool once = has_once == 1 && view_once.get_boolean();
  // Refused rather than sent to stay: anything else can't be view-once.
  if (has_once < 0 || (once && !picture_content(path.ok(), document))) {
    return bad_request(conn, id, "once is true or false, and true only for a photo or a video");
  }
  send_content(conn, id, chat, topic, thread, std::move(reply),
               file_content(path.ok(), document, width, height, has_caption == 1 ? v.get_string().str() : "", once));
}

// media.album: 2 to 10 files (`items`, each as media.send's) as one album; TDLib refuses bad mixes. The caption rides
// on the first picture or the last file, where Telegram's apps show it. `{ids}` are the queued rows', in order.
void media_album(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  td::JsonValue list;
  if (optional_field(req, "items", td::JsonValue::Type::Array, list) != 1 || list.get_array().size() < 2 ||
      list.get_array().size() > 10) {
    return bad_request(conn, id, "need the field items, an array of 2 to 10 objects with a path");
  }
  td_api::object_ptr<td_api::InputMessageReplyTo> reply;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!quote_field(conn, id, req, reply) || !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  td::JsonValue v;
  const int has_caption = optional_field(req, "caption", td::JsonValue::Type::String, v);
  if (has_caption < 0) {
    return bad_request(conn, id, "caption is a string");
  }
  std::vector<td_api::object_ptr<td_api::InputMessageContent>> contents;
  const std::size_t count = list.get_array().size();
  for (td::JsonValue &item : list.get_array()) {
    if (item.type() != td::JsonValue::Type::Object) {
      return bad_request(conn, id, "items are objects with a path, and optionally width, height and file");
    }
    td::JsonObject &o = item.get_object();
    auto path = string_field(o, "path");
    std::int64_t bytes = 0;
    if (path.is_error() || !regular_file(path.ok(), bytes) || bytes > kMaxFile) {
      return bad_request(conn, id, "every item needs a path, the absolute path of a file of at most 2000 MB");
    }
    std::int32_t width = 0, height = 0;
    if (!size_field(conn, id, o, "width", width) || !size_field(conn, id, o, "height", height)) {
      return;
    }
    td::JsonValue as_file;
    const int has_file = optional_field(o, "file", td::JsonValue::Type::Boolean, as_file);
    if (has_file < 0) {
      return bad_request(conn, id, "file is true or false");
    }
    const bool document = has_file == 1 && as_file.get_boolean();
    // An album is all pictures or all files (TDLib refuses a mix), so the item decides for the album.
    const std::size_t at = picture_content(path.ok(), document) ? 0 : count - 1;
    contents.push_back(file_content(path.ok(), document, width, height,
                                    contents.size() == at && has_caption == 1 ? v.get_string().str() : ""));
  }
  tdlib.send(make_object<td_api::sendMessageAlbum>(chat, topic_object(topic, thread), std::move(reply), nullptr,
                                                   std::move(contents)),
             [conn, id](Obj o) {
               if (auto e = as_error(o)) {
                 say("td error: %d %s", e->code_, e->message_.c_str());
                 return reply_td_error(conn, id, *e);
               }
               std::vector<std::string> ids;
               for (auto &m : static_cast<td_api::messages &>(*o).messages_) {
                 if (m) {
                   messages_queue(*m);  // the rows, state 0, under their temporary ids
                   ids.push_back(std::to_string(m->id_));
                 }
               }
               mark_dirty(true);  // just sent here: the bubbles show without the 50 ms wait
               queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                             r("ids", td::json_array(ids, [](const std::string &s) { return s; }));
                           })));
             });
}

void msg_edit(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  auto text = string_field(req, "text");
  if (text.is_error() || text.ok().empty()) {
    return bad_request(conn, id, "need the field text, a string that is not empty");
  }
  // The row's kind decides how the message is edited; the row itself changes with TDLib's edit updates.
  const int kind = message_kind(chat, message);
  if (kind < 0) {
    return server.reply_error(conn, id, "not_found", "no such message");
  }
  auto done = [conn, id](Obj o) { answer(conn, id, o); };
  if (kind == 0) {
    auto content = make_object<td_api::inputMessageText>(typed_text(text.ok()), nullptr, false);
    tdlib.send(make_object<td_api::editMessageText>(chat, message, nullptr, std::move(content)), done);
  } else if (kind == 1 || kind == 2) {
    tdlib.send(make_object<td_api::editMessageCaption>(chat, message, nullptr, typed_text(text.ok()), false), done);
  } else {
    bad_request(conn, id, "only a text, a photo or a video can be edited");
  }
}

}  // namespace

void reply_sent(std::uint64_t conn, const std::string &id, const Obj &o, const std::string &local) {
  if (auto e = as_error(o)) {
    say("td error: %d %s", e->code_, e->message_.c_str());
    return reply_td_error(conn, id, *e);
  }
  const auto &m = static_cast<const td_api::message &>(*o);
  messages_queue(m, local);  // the row, state 0, under its temporary id, with the UI's name for it
  mark_dirty(true);          // written now, not with the next 50 ms batch: the user waits for this bubble
  queue_reply(conn, id, td::json_encode<std::string>(td::json_object([&](auto &r) { r("id", std::to_string(m.id_)); })));
}

// Sends the content as a new message of the chat. TDLib's answer is the message: its row is queued, state 0 under
// a temporary id, and `{id}` is that id.
void send_content(std::uint64_t conn, const std::string &id, std::int64_t chat, std::int32_t topic, std::int64_t thread,
                  td_api::object_ptr<td_api::InputMessageReplyTo> reply,
                  td_api::object_ptr<td_api::InputMessageContent> content,
                  const std::string &local) {
  tdlib.send(make_object<td_api::sendMessage>(chat, topic_object(topic, thread), std::move(reply), nullptr, nullptr,
                                              std::move(content)),
             [conn, id, local](Obj o) { reply_sent(conn, id, o, local); });
}

// text '' removes the draft; quote, a message id, is the message it replies to. Plain text: formatting isn't kept.
void draft_set(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  auto text = string_field(req, "text");
  if (text.is_error()) {
    return bad_request(conn, id, "need the field text, a string ('' removes the draft)");
  }
  td_api::object_ptr<td_api::InputMessageReplyTo> reply;
  std::int32_t topic = -1;
  std::int64_t thread = 0;
  if (!quote_field(conn, id, req, reply) || !topic_thread_fields(conn, id, req, topic, thread)) {
    return;
  }
  td_api::object_ptr<td_api::draftMessage> draft;
  if (!text.ok().empty()) {
    draft = make_object<td_api::draftMessage>(
        std::move(reply), 0, make_object<td_api::draftMessageContentText>(plain_text(text.ok()), nullptr), 0, nullptr);
  }
  tdlib.send(make_object<td_api::setChatDraftMessage>(chat, topic_object(topic, thread), std::move(draft)),
             [conn, id](Obj o) { answer(conn, id, o); });
}

bool send_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"draft.set", "msg.send", "media.send", "media.album", "msg.edit"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }

  if (cmd == "draft.set") {
    draft_set(conn, id, req, chat);
  } else if (cmd == "msg.send") {
    msg_send(conn, id, req, chat);
  } else if (cmd == "media.send") {
    media_send(conn, id, req, chat);
  } else if (cmd == "media.album") {
    media_album(conn, id, req, chat);
  } else if (cmd == "msg.edit") {
    msg_edit(conn, id, req, chat);
  }
  return true;
}

// chat.export: a chat's history as a text file in the phone's Downloads.

#include "engine.h"

#include <sys/stat.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>

namespace {

using td_api::make_object;

// ponytail: an export keeps its lines in memory (the history comes newest first), so it stops at the newest 200 000 messages or
// 24 MiB of text (the engine's cap is 128 MiB); a longer one would page into a temporary file and be reversed on the way out.
constexpr std::size_t kExportMessages = 200000;
constexpr std::size_t kExportBytes = std::size_t{24} << 20;

struct Export {
  std::uint64_t conn;
  std::string id, title;
  std::int64_t chat;
  bool person;                     // a chat with a person: the other side is named by the chat's title
  std::vector<std::string> lines;  // finished lines, newest first as the history comes
  std::size_t bytes = 0;
};

// What a line says: the text or the caption; "<Media omitted>" for a media with neither; a service message as the chat
// list words it, which already holds the name, so `service` is set and the line gets no "Name: " in front.
std::string export_text(const td_api::message &m, bool &service) {
  const std::string body = message_body(m, service);
  if (service || !m.content_) {
    return body;
  }
  if (const td_api::formattedText *text = shown_text(*m.content_); text && !text->text_.empty()) {
    return text->text_;
  }
  switch (m.content_->get_id()) {
    case td_api::messagePhoto::ID:
    case td_api::messageVideo::ID:
    case td_api::messageAnimation::ID:
    case td_api::messageVideoNote::ID:
    case td_api::messageVoiceNote::ID:
    case td_api::messageAudio::ID:
    case td_api::messageDocument::ID:
    case td_api::messageSticker::ID:
      return "<Media omitted>";
    default:
      return body;  // a poll, a place, a contact: as the chat list words them
  }
}

std::string export_sender(const td_api::message &m, const Export &e) {
  if (m.is_outgoing_) {
    return "You";
  }
  if (e.person) {
    return e.title;
  }
  std::string name;
  if (m.sender_id_ && m.sender_id_->get_id() == td_api::messageSenderUser::ID) {
    name = user_name(static_cast<const td_api::messageSenderUser &>(*m.sender_id_).user_id_, true);
  } else if (m.sender_id_) {
    name = chat_title(static_cast<const td_api::messageSenderChat &>(*m.sender_id_).chat_id_);
  }
  return name.empty() ? "Someone" : name;
}

// "dd/mm/yy, HH:MM - Name: text" in local time; a multi-line text keeps its lines.
std::string export_line(const td_api::message &m, const Export &e) {
  bool service = false;
  const std::string text = export_text(m, service);
  char stamp[32] = "";
  const std::time_t at = m.date_;
  struct tm local;
  if (localtime_r(&at, &local)) {
    std::strftime(stamp, sizeof stamp, "%d/%m/%y, %H:%M - ", &local);
  }
  return std::string(stamp) + (service ? std::string() : export_sender(m, e) + ": ") + text + "\n";
}

// The phone's Downloads folder, else the engine's own.
std::string export_dir() {
  static const char *const shared = "/accounts/1000/shared/downloads";
  struct stat st;
  if (stat(shared, &st) == 0 && S_ISDIR(st.st_mode)) {
    return shared;
  }
  const std::string own = data_dir + "/downloads";
  mkdir(own.c_str(), 0700);  // there already is fine; a folder that can't be made fails the write below
  return own;
}

void export_done(const std::shared_ptr<Export> &e) {
  std::string name = e->title.empty() ? "chat" : e->title;
  for (char &c : name) {
    if (static_cast<unsigned char>(c) < 0x20 || std::strchr("/\\:*?\"<>|", c)) {
      c = '_';
    }
  }
  const std::string path = export_dir() + "/Telegram Chat with " + name + ".txt";
  // The oldest line first. Written line by line: one string of the whole chat would double the memory.
  std::FILE *f = std::fopen(path.c_str(), "w");
  bool ok = f != nullptr;
  for (auto line = e->lines.rbegin(); ok && line != e->lines.rend(); ++line) {
    ok = std::fwrite(line->data(), 1, line->size(), f) == line->size();
  }
  if (f && std::fclose(f) != 0) {
    ok = false;
  }
  if (!ok) {
    say("chat.export: could not write the file");
    return server.reply_error(e->conn, e->id, "write_failed", "could not write " + path);
  }
  chmod(path.c_str(), 0644);  // the engine's umask is 077; the file is for the user's other apps
  say("chat.export: %ld lines", static_cast<long>(e->lines.size()));
  server.reply_ok(e->conn, e->id, path_json(path));
}

// One page of the history, from the message before `from` (0: the newest) down.
void export_page(const std::shared_ptr<Export> &e, std::int64_t from) {
  tdlib.send(make_object<td_api::getChatHistory>(e->chat, from, 0, 100, false), [e, from](Obj o) {
    if (!server.alive(e->conn)) {  // the UI went away: no reason to walk the rest
      return;
    }
    if (auto err = as_error(o)) {
      return manage_td_failed(e->conn, e->id, *err);
    }
    // TDLib may give fewer than 100 (often one at first), and may give `from` itself; only an empty page is the end.
    std::int64_t oldest = 0;
    for (const auto &m : static_cast<const td_api::messages &>(*o).messages_) {
      if (m && (from == 0 || m->id_ < from)) {
        e->lines.push_back(export_line(*m, *e));
        e->bytes += e->lines.back().size();
        oldest = m->id_;
      }
    }
    if (oldest == 0 || e->lines.size() >= kExportMessages || e->bytes >= kExportBytes) {
      return export_done(e);
    }
    export_page(e, oldest);
  });
}

void chat_export(std::uint64_t conn, const std::string &id, std::int64_t chat) {
  with_chat(conn, id, chat, [conn, id, chat](const td_api::chat &c) {
    auto e = std::make_shared<Export>();
    e->conn = conn;
    e->id = id;
    e->title = c.title_;
    e->chat = chat;
    e->person = person_of(c) != 0;
    export_page(e, 0);
  });
}

}  // namespace

bool export_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"chat.export"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }
  chat_export(conn, id, chat);
  return true;
}

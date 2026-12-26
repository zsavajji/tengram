// media.get and media.cancel, and the media.progress events of the downloads they start and of our uploads.

#include "engine.h"

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <unordered_map>
#include <unordered_set>

namespace {

using td_api::make_object;

// The files a media.get (not a preview) is downloading, for media.progress: the message each belongs to and when its
// last event went. And the files media.cancel stopped, for the media.get still waiting on each: it answers `cancelled`.
struct Watched {
  std::int64_t chat, message;
  std::chrono::steady_clock::time_point sent;
};
std::unordered_map<std::int32_t, Watched> watched;
std::unordered_set<std::int32_t> cancelled;
// The files of our messages still sending (upload_watch), for media.progress: the sending message and its last event.
std::unordered_map<std::int32_t, Watched> uploads;

void download_failed(std::uint64_t conn, const std::string &id, const std::string &why) {
  say("media.get: %s", why.c_str());
  server.reply_error(conn, id, "download_failed", why);
}

// media.get with save: the file's copy in the phone's shared folders, or why there is none.
void reply_saved(std::uint64_t conn, const std::string &id, const td_api::message &m, const std::string &path) {
  const std::string to = save_copy(m, path);
  if (to.empty()) {
    return server.reply_error(conn, id, "not_saved", "this file can't be saved");
  }
  queue_reply(conn, id, path_json(to));
}

std::string opened_dir() {
  return data_dir + "/cache/once";
}

// A self-destructing file: TDLib deletes it when the message's content is opened (a view-once one's at once), so the viewer gets a
// copy of its own, which the UI deletes on closing. Opened only once the copy is there: a view that can't be shown isn't spent.
void reply_opened(std::uint64_t conn, const std::string &id, std::int64_t chat, std::int64_t message, const std::string &path) {
  media_clear_opened();  // one a killed UI left behind
  mkdir((data_dir + "/cache").c_str(), 0700);
  mkdir(opened_dir().c_str(), 0700);
  const std::size_t dot = path.rfind('.'), slash = path.rfind('/');
  const bool dotted = dot != std::string::npos && (slash == std::string::npos || dot > slash);
  const std::string to = opened_dir() + "/" + std::to_string(message) + (dotted ? path.substr(dot) : "");
  if (!copy_file(path, to)) {
    return download_failed(conn, id, "could not copy a self-destructing file");
  }
  tdlib.send(make_object<td_api::openMessageContent>(chat, message), [=](Obj o) {
    if (auto e = as_error(o)) {
      unlink(to.c_str());
      return download_failed(conn, id, std::to_string(e->code_) + " " + e->message_);
    }
    queue_reply(conn, id, path_json(to));
  });
}

void media_get(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  // preview: the picture a bubble shows before the file is opened (message_preview_file) instead of the file itself.
  td::JsonValue want;
  const int has_preview = optional_field(req, "preview", td::JsonValue::Type::Boolean, want);
  if (has_preview < 0) {
    return bad_request(conn, id, "preview is true or false");
  }
  const bool preview = has_preview == 1 && want.get_boolean();
  // save: also copy the file to the phone's shared folders, and answer with the copy (the menu's Download).
  const int has_save = optional_field(req, "save", td::JsonValue::Type::Boolean, want);
  if (has_save < 0) {
    return bad_request(conn, id, "save is true or false");
  }
  const bool save = !preview && has_save == 1 && want.get_boolean();
  tdlib.send(make_object<td_api::getMessage>(chat, message), [=](Obj o) {
    if (as_error(o)) {
      return server.reply_error(conn, id, "not_found", "no such message");
    }
    auto &m = static_cast<td_api::message &>(*o);
    // A self-destructing one is opened by this (reply_opened), a preview isn't, and it is never saved: refused before it opens.
    const bool opens = !preview && m.self_destruct_type_;
    if (opens && save) {
      return server.reply_error(conn, id, "not_saved", "this file can't be saved");
    }
    if (preview && m.content_ &&
        (m.content_->get_id() == td_api::messageLocation::ID || m.content_->get_id() == td_api::messageVenue::ID ||
         m.content_->get_id() == td_api::messageLiveLocation::ID)) {
      return location_map(conn, id, m);  // a map picture, not a file of the message
    }
    const td_api::file *file = preview ? message_preview_file(m) : message_file(m);
    if (!file) {
      return server.reply_error(conn, id, "not_found",
                                preview ? "the message has no preview picture" : "the message has no file");
    }
    if (file->local_ && file->local_->is_downloading_completed_) {
      messages_queue(m);  // its row may still say the file is on the server (or have no extra.preview)
      if (opens) {
        return reply_opened(conn, id, chat, message, file->local_->path_);
      }
      if (save) {
        return reply_saved(conn, id, m, file->local_->path_);
      }
      return queue_reply(conn, id, path_json(file->local_->path_));
    }
    // Synchronous: answered once the download ends; concurrent media.gets of one message share nothing here.
    // Previews (every picture a page shows) rank below a tap, so the opened photo comes first.
    const std::int32_t file_id = file->id_;
    if (!preview) {
      cancelled.erase(file_id);
      watched[file_id] = {chat, message, {}};
    }
    tdlib.send(make_object<td_api::downloadFile>(file_id, preview ? 8 : 16, 0, 0, true), [=](Obj o2) {
      watched.erase(file_id);
      auto failed = [=](const std::string &why) {
        if (cancelled.erase(file_id)) {
          return server.reply_error(conn, id, "cancelled", "the download was cancelled");
        }
        download_failed(conn, id, why);
      };
      if (auto e = as_error(o2)) {
        return failed(std::to_string(e->code_) + " " + e->message_);
      }
      const auto &got = static_cast<const td_api::file &>(*o2);
      if (!got.local_ || !got.local_->is_downloading_completed_) {
        return failed("the download did not finish");
      }
      const std::string path = got.local_->path_;
      tdlib.send(make_object<td_api::getMessage>(chat, message), [=](Obj o3) {
        if (!as_error(o3)) {
          auto &m = static_cast<td_api::message &>(*o3);
          messages_queue(m);  // now with media_state 2 and the path, or extra.preview
          if (opens) {
            return reply_opened(conn, id, chat, message, path);
          }
          if (!preview) {
            gallery_save(m, path);
          }
          if (save) {
            return reply_saved(conn, id, m, path);
          }
        } else if (opens) {
          return server.reply_error(conn, id, "not_found", "no such message");
        } else if (save) {
          return server.reply_error(conn, id, "not_saved", "this file can't be saved");
        }
        queue_reply(conn, id, path_json(path));
      });
    });
  });
}

void media_cancel(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t chat) {
  std::int64_t message = 0;
  if (!message_id(conn, id, req, "id", message)) {
    return;
  }
  tdlib.send(make_object<td_api::getMessage>(chat, message), [=](Obj o) {
    if (as_error(o)) {
      return server.reply_error(conn, id, "not_found", "no such message");
    }
    const td_api::file *file = message_file(static_cast<td_api::message &>(*o));
    if (!file) {
      return server.reply_error(conn, id, "not_found", "the message has no file");
    }
    if (watched.erase(file->id_)) {  // a media.get is waiting on it
      cancelled.insert(file->id_);
    }
    tdlib.send(make_object<td_api::cancelDownloadFile>(file->id_, false), [conn, id](Obj o2) { answer(conn, id, o2); });
  });
}

}  // namespace

void media_clear_opened() {
  DIR *d = opendir(opened_dir().c_str());
  if (!d) {
    return;
  }
  while (const dirent *f = readdir(d)) {
    if (f->d_name[0] != '.') {
      unlink((opened_dir() + "/" + f->d_name).c_str());
    }
  }
  closedir(d);
}

void media_progress(const td_api::file &f) {
  const auto now = std::chrono::steady_clock::now();
  const std::int64_t size = f.size_ ? f.size_ : f.expected_size_;
  auto event = [&](const Watched &w, std::int64_t done, bool up) {
    server.broadcast(td::json_encode<std::string>(td::json_object([&](auto &o) {
      o("ev", "media.progress");
      o("chat", std::to_string(w.chat));
      o("id", std::to_string(w.message));
      o("done", done);
      o("size", size);
      if (up) {
        o("up", td::JsonBool(true));
      }
    })));
  };
  auto w = watched.find(f.id_);
  if (w != watched.end() && f.local_ && !f.local_->is_downloading_completed_ &&
      now - w->second.sent >= std::chrono::milliseconds(200)) {
    w->second.sent = now;
    event(w->second, f.local_->downloaded_size_, false);
  }
  auto u = uploads.find(f.id_);
  if (u == uploads.end() || !f.remote_ || size == 0) {
    return;
  }
  if (f.remote_->is_uploading_completed_) {  // the last event is never throttled: the bar ends full
    event(u->second, size, true);
    uploads.erase(u);
  } else if (now - u->second.sent >= std::chrono::milliseconds(200)) {
    u->second.sent = now;
    event(u->second, f.remote_->uploaded_size_, true);
  }
}

void upload_watch(const td_api::message &m) {
  if (!m.sending_state_ || m.sending_state_->get_id() != td_api::messageSendingStatePending::ID) {
    return;
  }
  const td_api::file *file = message_file(m);
  if (file && file->remote_ && !file->remote_->is_uploading_completed_) {
    uploads[file->id_] = {m.chat_id_, m.id_, {}};
  }
}

void upload_forget(std::int64_t chat, std::int64_t message) {
  for (auto u = uploads.begin(); u != uploads.end();) {
    u = u->second.chat == chat && u->second.message == message ? uploads.erase(u) : std::next(u);
  }
}

bool media_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  static const char *const ours[] = {"media.get", "media.cancel"};
  if (std::find(std::begin(ours), std::end(ours), cmd) == std::end(ours)) {
    return false;
  }
  std::int64_t chat = 0;
  if (!request_chat(conn, id, req, chat)) {
    return true;
  }

  if (cmd == "media.cancel") {
    media_cancel(conn, id, req, chat);
  } else {
    media_get(conn, id, req, chat);
  }
  return true;
}

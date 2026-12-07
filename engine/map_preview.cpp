// The map picture of a location, venue or live location message, for media.get with preview: map_path, location_map.

#include "engine.h"

#include <sys/stat.h>
#include <unistd.h>

#include <cmath>

namespace {

using td_api::make_object;

// zoom 15, 320 x 160 at scale 2: a 640 x 320 PNG, half as tall as wide, as the UI's bubble draws it.
constexpr int kMapZoom = 15, kMapWidth = 320, kMapHeight = 160, kMapScale = 2;

// The point of a location, venue or live location message; false for any other content.
bool point_of(const td_api::message &m, double &lat, double &lon) {
  if (!m.content_) {
    return false;
  }
  const td_api::location *where = nullptr;
  switch (m.content_->get_id()) {
    case td_api::messageLocation::ID:
      where = static_cast<const td_api::messageLocation &>(*m.content_).location_.get();
      break;
    case td_api::messageVenue::ID: {
      const auto *venue = static_cast<const td_api::messageVenue &>(*m.content_).venue_.get();
      where = venue ? venue->location_.get() : nullptr;
      break;
    }
    case td_api::messageLiveLocation::ID: {
      const auto *live = static_cast<const td_api::messageLiveLocation &>(*m.content_).location_.get();
      where = live ? live->location_.get() : nullptr;
      break;
    }
    default:
      break;
  }
  if (!where) {
    return false;
  }
  lat = where->latitude_;
  lon = where->longitude_;
  return true;
}

void map_failed(std::uint64_t conn, const std::string &id, const std::string &why) {
  say("media.get: map: %s", why.c_str());
  server.reply_error(conn, id, "download_failed", why);
}

}  // namespace

std::string map_path(double lat, double lon) {
  return data_dir + "/cache/maps/" + std::to_string(std::llround(lat * 1e6)) + "_" + std::to_string(std::llround(lon * 1e6)) +
         ".png";
}

void location_map(std::uint64_t conn, const std::string &id, const td_api::message &m) {
  double lat = 0, lon = 0;
  if (!point_of(m, lat, lon)) {
    return server.reply_error(conn, id, "not_found", "the message has no point");
  }
  const std::string path = map_path(lat, lon);
  if (access(path.c_str(), F_OK) == 0) {
    messages_queue(m);  // its row may not have extra.preview yet
    return queue_reply(conn, id, path_json(path));
  }
  const std::int64_t chat = m.chat_id_, message = m.id_;
  tdlib.send(make_object<td_api::getMapThumbnailFile>(make_object<td_api::location>(lat, lon, 0), kMapZoom, kMapWidth,
                                                       kMapHeight, kMapScale, chat),
             [=](Obj o) {
               if (auto e = as_error(o)) {
                 return map_failed(conn, id, std::to_string(e->code_) + " " + e->message_);
               }
               download_path(static_cast<const td_api::file *>(o.get()), "media.get map", [=](const std::string &from) {
                 if (from.empty()) {
                   return map_failed(conn, id, "the map did not download");
                 }
                 const std::string cache = data_dir + "/cache";
                 mkdir(cache.c_str(), 0700);
                 mkdir((cache + "/maps").c_str(), 0700);
                 if (!copy_file(from, path)) {
                   return map_failed(conn, id, "the map could not be kept");
                 }
                 tdlib.send(make_object<td_api::getMessage>(chat, message), [=](Obj o2) {
                   if (!as_error(o2)) {
                     messages_queue(static_cast<const td_api::message &>(*o2));  // now with extra.preview
                   }
                   queue_reply(conn, id, path_json(path));
                 });
               });
             });
}

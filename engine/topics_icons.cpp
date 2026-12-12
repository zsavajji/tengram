// The pictures of the forum topics' custom emoji icons (topics.icon, topics.icon_paint). Each emoji id is asked of TDLib
// once a run, the ids met while a page or a fetch was processed in one getCustomEmojiStickers.

#include "engine.h"

#include <map>
#include <utility>

namespace {

using td_api::make_object;

struct Icon {
  bool known = false;  // false: asked, the picture has not come
  std::string path;    // "" when the emoji has no picture
  int paint = 0;
};

std::map<std::string, Icon> cache;  // an id that is not here has not been asked for
std::vector<std::int64_t> pending;  // met, to be asked for with the next topic_icons_ask

}  // namespace

bool topic_icon(const std::string &emoji, std::string &path, int &paint) {
  const auto it = cache.find(emoji);
  if (it == cache.end() || !it->second.known) {
    return false;
  }
  path = it->second.path;
  paint = it->second.paint;
  return true;
}

void topic_icon_want(const std::string &emoji) {
  std::int64_t id = 0;
  if (cache.emplace(emoji, Icon()).second && parse_i64(emoji, id)) {
    pending.push_back(id);
  }
}

void topic_icons_ask() {
  if (pending.empty()) {
    return;
  }
  std::vector<std::int64_t> ids = std::exchange(pending, {});
  tdlib.send(make_object<td_api::getCustomEmojiStickers>(std::vector<std::int64_t>(ids)), [ids](Obj o) {
    if (auto e = as_error(o)) {
      say("getCustomEmojiStickers: %d %s", e->code_, e->message_.c_str());
      for (std::int64_t id : ids) {
        cache.erase(std::to_string(id));  // asked for again with the next row
      }
      return;
    }
    for (const auto &s : static_cast<const td_api::stickers &>(*o).stickers_) {
      if (!s || !s->full_type_ || s->full_type_->get_id() != td_api::stickerFullTypeCustomEmoji::ID) {
        continue;
      }
      const auto &type = static_cast<const td_api::stickerFullTypeCustomEmoji &>(*s->full_type_);
      const std::string emoji = std::to_string(type.custom_emoji_id_);
      const int paint = type.needs_repainting_ ? 1 : 0;
      const td_api::file *pic = sticker_pic(*s);
      if (!pic) {
        cache[emoji] = Icon{true, "", paint};
        continue;
      }
      download_path(pic, "topic icon", [emoji, paint](const std::string &path) {
        if (path.empty()) {
          cache.erase(emoji);  // asked for again with the next row
          return;
        }
        cache[emoji] = Icon{true, path, paint};
        topics_icon_here(emoji, path, paint);
      });
    }
  });
}

void topic_icons_reset() {
  cache.clear();
  pending.clear();
}

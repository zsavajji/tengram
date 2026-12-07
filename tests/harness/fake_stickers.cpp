// The fake TDLib's stickers (ids 9001 to 9005 are sets, 9100 to 9199 files of stickers and their thumbnails): the installed sets,
// a set, the recent and the favourite stickers, getFile and the downloads of those files. The stickers differ in format and in
// thumbnail so that every picture the grid may be given is reached (see kStickers). The stdin commands are
//   sfail <Request> <code> <message...>   the next request of that name is answered with this error
// and every command ends with the line "FAKE stickers ack <cmd>" on stderr, which the drive waits for before it goes on.
#include "fake.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace {

namespace T = td::td_api;
using fake::Ctx;
template <class X> using P = T::object_ptr<X>;
template <class X, class... A> P<X> mk(A &&...a) { return T::make_object<X>(std::forward<A>(a)...); }

std::mutex mu;
std::map<std::string, std::pair<int, std::string>> fails;
bool failed(Ctx &ctx, const char *name) {
  std::lock_guard<std::mutex> l(mu);
  auto it = fails.find(name);
  if (it == fails.end()) return false;
  ctx.error(it->second.first, it->second.second);
  fails.erase(it);
  return true;
}

enum Format { Webp, Tgs, Webm, NoFormat };
enum Thumb { NoThumb, ThWebp, ThJpeg, ThPng, ThTgs, ThWebm, ThGif, ThMpeg4, ThNoFile, ThNoFormat };
struct S {
  int file;
  Format format;
  Thumb thumb;
  int thumb_file;  // 0: the thumbnail's file is the one after the sticker's own
  bool thumb_done, own_done;
  const char *emoji;
};
const S kStickers[] = {
    {9101, Webp, ThWebp, 9111, false, false, "\xF0\x9F\x98\x80"},   // a thumbnail to ask for
    {9102, Tgs, ThTgs, 9112, true, false, "\xF0\x9F\x90\xB1"},      // a thumbnail that is here
    {9103, Tgs, NoThumb, 0, false, false, "\xF0\x9F\x90\xB6"},      // its own file is the picture, to ask for
    {9104, Tgs, NoThumb, 0, false, true, "\xE2\x9D\xA4"},           // its own file is the picture, and it is here
    {9105, Webm, ThWebp, 9115, true, false, "\xF0\x9F\x8E\xAC"},    // a video with a still thumbnail
    {9106, Webm, ThWebm, 9116, true, false, "\xF0\x9F\x8E\xA5"},    // a video whose thumbnail is a video: no picture
    {9107, Webm, NoThumb, 0, false, false, "\xF0\x9F\x8E\xB5"},     // a video with none
    {9108, Webp, ThNoFile, 0, false, false, "\xF0\x9F\x91\x8D"},    // a thumbnail with no file
    {9109, Webp, ThNoFormat, 9119, false, false, "\xF0\x9F\x91\x8E"},  // a thumbnail with no format
    {9110, Webp, ThJpeg, 9120, true, false, "\xF0\x9F\x8D\x95"},
    {9121, Webp, ThPng, 9131, false, false, "\xF0\x9F\x8D\x94"},
    {9122, Webp, ThGif, 9132, false, false, "\xF0\x9F\x8D\xA6"},    // a thumbnail format that is no picture: the sticker itself
    {9123, Webp, ThMpeg4, 9133, false, true, "\xF0\x9F\x8E\xAF"},
    {9124, NoFormat, NoThumb, 0, false, true, "\xF0\x9F\x8E\xB2"},  // TDLib gave no format
};
const S *sticker_of(int file) {
  for (const S &s : kStickers) {
    if (s.file == file) return &s;
  }
  return nullptr;
}

P<T::file> mkfile(int id, bool done, const char *kind) {
  return fake::file(id, 20000, done, done ? std::string("/files/") + kind + std::to_string(id) : "");
}

P<T::sticker> mksticker(const S &s, bool no_file = false) {
  P<T::StickerFormat> format;
  if (s.format == Webp) format = mk<T::stickerFormatWebp>();
  else if (s.format == Tgs) format = mk<T::stickerFormatTgs>();
  else if (s.format == Webm) format = mk<T::stickerFormatWebm>();
  P<T::thumbnail> thumb;
  if (s.thumb != NoThumb) {
    P<T::ThumbnailFormat> tf;
    switch (s.thumb) {
      case ThWebp: tf = mk<T::thumbnailFormatWebp>(); break;
      case ThJpeg: tf = mk<T::thumbnailFormatJpeg>(); break;
      case ThPng: tf = mk<T::thumbnailFormatPng>(); break;
      case ThTgs: tf = mk<T::thumbnailFormatTgs>(); break;
      case ThWebm: tf = mk<T::thumbnailFormatWebm>(); break;
      case ThGif: tf = mk<T::thumbnailFormatGif>(); break;
      case ThMpeg4: tf = mk<T::thumbnailFormatMpeg4>(); break;
      default: break;
    }
    if (s.thumb == ThNoFormat) tf = nullptr;
    thumb = mk<T::thumbnail>(std::move(tf), 128, 128, s.thumb == ThNoFile ? nullptr : mkfile(s.thumb_file, s.thumb_done, "t"));
  }
  return mk<T::sticker>(s.file, 9001, 512, 512, s.emoji, std::move(format), mk<T::stickerFullTypeRegular>(), std::move(thumb),
                        no_file ? nullptr : mkfile(s.file, s.own_done, "s"));
}

std::vector<P<T::sticker>> stickers_of(std::initializer_list<int> files) {
  std::vector<P<T::sticker>> v;
  for (int f : files) v.push_back(mksticker(*sticker_of(f)));
  return v;
}

P<T::stickerSetInfo> info(int64_t id, const char *title, int size, std::vector<P<T::sticker>> covers) {
  return mk<T::stickerSetInfo>(id, title, "set" + std::to_string(id), nullptr, nullptr, false, true, false, true, mk<T::stickerTypeRegular>(), false, false,
                               true, size, std::move(covers));
}

std::vector<int> faves = {9102};

bool request(T::Function &f, Ctx &ctx) {
  switch (f.get_id()) {
    case T::getInstalledStickerSets::ID: {
      if (failed(ctx, "getInstalledStickerSets")) return true;
      std::vector<P<T::stickerSetInfo>> v;
      v.push_back(info(9001, "Cats", 3, stickers_of({9101, 9102})));
      v.push_back(nullptr);
      v.push_back(info(9002, "Dogs", 120, stickers_of({9102})));
      v.push_back(info(9003, "Birds", 0, {}));
      std::vector<P<T::sticker>> hollow;  // a cover that has no file
      hollow.push_back(mksticker(kStickers[0], true));
      v.push_back(info(9004, "Ghosts", 5, std::move(hollow)));
      v.push_back(info(9005, "Clips", 8, stickers_of({9105})));
      ctx.reply(mk<T::stickerSets>(static_cast<int32_t>(v.size()), std::move(v)));
      return true;
    }
    case T::getStickerSet::ID: {
      if (failed(ctx, "getStickerSet")) return true;
      const int64_t id = static_cast<T::getStickerSet &>(f).set_id_;
      std::vector<P<T::sticker>> v;
      if (id == 9001) {
        v = stickers_of({9101, 9102});
        v.push_back(nullptr);
        v.push_back(mksticker(kStickers[0], true));  // no file: left out
        v.push_back(mksticker(kStickers[2]));
      } else if (id == 9002) {
        v = stickers_of({9104, 9105, 9106, 9107, 9108, 9109, 9110, 9121, 9122, 9123, 9124});
      } else {
        ctx.error(400, "STICKERSET_INVALID");
        return true;
      }
      ctx.reply(mk<T::stickerSet>(id, id == 9001 ? "Cats" : "Dogs", "set" + std::to_string(id), nullptr, nullptr, false, true, false, true,
                                  mk<T::stickerTypeRegular>(), false, false, true, std::move(v), std::vector<P<T::emojis>>()));
      return true;
    }
    case T::getRecentStickers::ID: {
      if (failed(ctx, "getRecentStickers")) return true;
      ctx.reply(mk<T::stickers>(stickers_of({9103, 9101})));
      return true;
    }
    case T::getFavoriteStickers::ID: {
      if (failed(ctx, "getFavoriteStickers")) return true;
      std::vector<P<T::sticker>> v;
      std::lock_guard<std::mutex> l(mu);
      for (int f2 : faves) v.push_back(mksticker(*sticker_of(f2)));
      ctx.reply(mk<T::stickers>(std::move(v)));
      return true;
    }
    case T::addFavoriteSticker::ID:
    case T::removeFavoriteSticker::ID: {
      const bool add = f.get_id() == T::addFavoriteSticker::ID;
      if (failed(ctx, add ? "addFavoriteSticker" : "removeFavoriteSticker")) return true;
      const T::InputFile &in = add ? *static_cast<T::addFavoriteSticker &>(f).sticker_ : *static_cast<T::removeFavoriteSticker &>(f).sticker_;
      const int file = in.get_id() == T::inputFileId::ID ? static_cast<const T::inputFileId &>(in).id_ : 0;
      if (!sticker_of(file)) return ctx.error(400, "STICKER_ID_INVALID"), true;
      std::lock_guard<std::mutex> l(mu);
      faves.erase(std::remove(faves.begin(), faves.end(), file), faves.end());
      if (add) faves.push_back(file);
      ctx.ok();
      return true;
    }
    case T::getFile::ID: {
      if (failed(ctx, "getFile")) return true;
      const int id = static_cast<T::getFile &>(f).file_id_;
      if (id == 404404) return ctx.error(404, "File not found"), true;
      if (id == 9190) return ctx.error(500, "Internal error"), true;
      if (id < 9100 || id > 9199) return ctx.error(400, "Invalid file identifier"), true;
      const S *s = sticker_of(id);
      ctx.reply(fake::file(id, 20000, s && s->own_done, s && s->own_done ? "/files/s" + std::to_string(id) : ""));
      return true;
    }
    case T::downloadFile::ID: {
      auto &p = static_cast<T::downloadFile &>(f);
      if (!p.synchronous_ || p.file_id_ < 9100 || p.file_id_ > 9199) return false;
      if (failed(ctx, "downloadFile")) return true;
      if (p.file_id_ == 9191) return ctx.error(500, "Download failed"), true;
      if (p.file_id_ == 9192) return ctx.reply(fake::file(9192, 20000, false)), true;  // ends without the file
      fake::mark_downloaded(p.file_id_);
      ctx.reply(fake::file(p.file_id_, 20000, true));
      return true;
    }
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &) {
  if (cmd != "sfail") return false;
  std::string name, msg;
  int code = 400;
  in >> name >> code;
  std::getline(in, msg);
  {
    std::lock_guard<std::mutex> l(mu);
    fails[name] = {code, msg.empty() ? msg : msg.substr(1)};
  }
  fprintf(stderr, "FAKE stickers ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command};

}  // namespace

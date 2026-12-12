// The fake TDLib's inline mode, for the bots of fake_bots.cpp (7702 @gif, 7703 @near_bot, which wants the user's position).
// getInlineQueryResults: @gif's "cats" in two pages (every kind of result, a game among them), "boom" an error, "slow" and
// "slow2" with thumbnails that wait, "web" photos whose sizes have no dimensions or small ones; @near_bot a place near
// the position, another without one. sendInlineQueryResultMessage of those queries. Thumbnail files 7750 to 7799
// download at once when asked, but 7760 and 7761, which wait for `bdone` (cancelDownloadFile ends them with an error).
// The stdin command:
//   bdone <file>                the held download of 7760 or 7761 finishes
// It ends with the line "FAKE bots ack bdone" on stderr, as fake_bots.cpp's commands.
#include "fake.h"

#include <cstdio>
#include <map>
#include <mutex>
#include <string>
#include <tuple>
#include <vector>

namespace {

namespace T = td::td_api;
using fake::Ctx;
template <class X> using P = T::object_ptr<X>;
template <class X, class... A> P<X> mk(A &&...a) { return T::make_object<X>(std::forward<A>(a)...); }

constexpr int64_t kMe = 123456789012345LL;
constexpr int64_t kQuery = 1234567890123456789LL;  // @gif's first page; its second is +1, @near_bot's +2, slow +3...

std::mutex mu;
std::map<int, std::vector<Ctx>> held;  // the downloads of 7760 and 7761 waiting for bdone

P<T::thumbnail> thumb(P<T::ThumbnailFormat> format, int file, bool here) {
  return mk<T::thumbnail>(std::move(format), 90, 90, fake::file(file, 1000, here, "/files/t" + std::to_string(file) + ".jpg"));
}

// @gif's results: every kind, a game among them (hidden); the first page's thumbnails partly here, partly not.
P<T::inlineQueryResults> gif_results(bool second) {
  std::vector<P<T::InlineQueryResult>> v;
  if (second) {
    v.push_back(mk<T::inlineQueryResultArticle>("a2", "", "Last", "", nullptr));
    return mk<T::inlineQueryResults>(kQuery + 1, mk<T::inlineQueryResultsButton>("App", mk<T::inlineQueryResultsButtonTypeWebApp>("https://app.example.org/")),
                                      std::move(v), "");
  }
  v.push_back(mk<T::inlineQueryResultArticle>("a1", "https://example.org/cats", "Cats", "All about cats", thumb(mk<T::thumbnailFormatJpeg>(), 7751, true)));
  auto photo = mk<T::photo>();
  for (auto [type, w, h, file] : {std::tuple{"s", 90, 68, 7752}, std::tuple{"m", 320, 240, 7753}, std::tuple{"x", 800, 600, 7754}}) {
    photo->sizes_.push_back(mk<T::photoSize>(type, fake::file(file, 1000, false, "/files/t" + std::to_string(file) + ".jpg"), w, h, std::vector<int32_t>()));
  }
  v.push_back(mk<T::inlineQueryResultPhoto>("p1", std::move(photo), "", ""));
  auto anim = mk<T::animation>();
  anim->width_ = 320;
  anim->height_ = 240;
  anim->thumbnail_ = thumb(mk<T::thumbnailFormatMpeg4>(), 7755, false);  // not a picture: the minithumbnail is the still
  anim->minithumbnail_ = mk<T::minithumbnail>(40, 30, std::string("\xff\xd8mini-g1\xff\xd9"));
  anim->animation_ = fake::file(7770, 50000, false);
  anim->animation_->remote_ = mk<T::remoteFile>("rid", "uq7770", false, false, 0);
  v.push_back(mk<T::inlineQueryResultAnimation>("g1", std::move(anim), "Funny"));
  auto jpeg = mk<T::animation>();  // a JPEG thumbnail (here): that is the still
  jpeg->width_ = 200;
  jpeg->height_ = 100;
  jpeg->thumbnail_ = thumb(mk<T::thumbnailFormatJpeg>(), 7771, true);
  jpeg->minithumbnail_ = mk<T::minithumbnail>(40, 30, std::string("unused"));
  jpeg->animation_ = fake::file(7772, 60000, false);
  v.push_back(mk<T::inlineQueryResultAnimation>("g2", std::move(jpeg), "Jpeg"));
  auto bare = mk<T::animation>();  // neither a picture nor a minithumbnail
  bare->width_ = 100;
  bare->height_ = 100;
  bare->animation_ = fake::file(7773, 70000, false);
  v.push_back(mk<T::inlineQueryResultAnimation>("g3", std::move(bare), "Bare"));
  auto sticker = mk<T::sticker>();
  sticker->width_ = 512;
  sticker->height_ = 512;
  sticker->thumbnail_ = thumb(mk<T::thumbnailFormatWebp>(), 7756, true);
  v.push_back(mk<T::inlineQueryResultSticker>("s1", std::move(sticker)));
  auto video = mk<T::video>();
  video->width_ = 640;
  video->height_ = 480;
  video->thumbnail_ = thumb(mk<T::thumbnailFormatJpeg>(), 7757, false);
  v.push_back(mk<T::inlineQueryResultVideo>("v1", std::move(video), "Clip", "A clip"));
  auto audio = mk<T::audio>();
  audio->title_ = "Song";
  audio->performer_ = "Singer";
  audio->album_cover_thumbnail_ = thumb(mk<T::thumbnailFormatPng>(), 7758, false);
  v.push_back(mk<T::inlineQueryResultAudio>("au1", std::move(audio)));
  v.push_back(mk<T::inlineQueryResultVoiceNote>("vo1", mk<T::voiceNote>(), "Hello voice"));
  auto doc = mk<T::document>();
  doc->thumbnail_ = thumb(mk<T::thumbnailFormatTgs>(), 7759, false);  // not a picture either
  v.push_back(mk<T::inlineQueryResultDocument>("d1", std::move(doc), "Paper", "PDF"));
  v.push_back(mk<T::inlineQueryResultLocation>("l1", mk<T::location>(45.5, 9.2, 0), "Somewhere", nullptr));
  v.push_back(mk<T::inlineQueryResultVenue>("ve1", mk<T::venue>(mk<T::location>(45.5, 9.2, 0), "Bar", "Main St 1", "", "", ""), nullptr));
  v.push_back(mk<T::inlineQueryResultContact>("c1", mk<T::contact>("+391234", "Dan", "Ed", "", 0), nullptr));
  v.push_back(mk<T::inlineQueryResultGame>("gm1", mk<T::game>()));
  return mk<T::inlineQueryResults>(kQuery, mk<T::inlineQueryResultsButton>("Open Gif", mk<T::inlineQueryResultsButtonTypeStartBot>("inline")), std::move(v), "p2");
}

bool request(T::Function &f, Ctx &ctx) {
  switch (f.get_id()) {
    case T::getInlineQueryResults::ID: {
      auto &p = static_cast<T::getInlineQueryResults &>(f);
      if (p.bot_user_id_ == 7703) {
        std::vector<P<T::InlineQueryResult>> v;
        if (p.user_location_) v.push_back(mk<T::inlineQueryResultVenue>("near1", mk<T::venue>(mk<T::location>(p.user_location_->latitude_, p.user_location_->longitude_, 0), "Bar near", "Close by", "", "", ""), nullptr));
        else v.push_back(mk<T::inlineQueryResultVenue>("far1", mk<T::venue>(mk<T::location>(41.9, 12.5, 0), "Bar far", "Somewhere", "", "", ""), nullptr));
        return ctx.reply(mk<T::inlineQueryResults>(kQuery + 2, nullptr, std::move(v), "")), true;
      }
      if (p.query_ == "boom") return ctx.error(400, "BOT_RESPONSE_TIMEOUT"), true;
      if (p.query_ == "slow" || p.query_ == "slow2") {  // thumbnails that wait for bdone
        std::vector<P<T::InlineQueryResult>> v;
        if (p.query_ == "slow") v.push_back(mk<T::inlineQueryResultArticle>("sa", "", "Slow A", "", thumb(mk<T::thumbnailFormatJpeg>(), 7760, false)));
        v.push_back(mk<T::inlineQueryResultArticle>("sb", "", "Slow B", "", thumb(mk<T::thumbnailFormatJpeg>(), 7761, false)));
        return ctx.reply(mk<T::inlineQueryResults>(kQuery + (p.query_ == "slow" ? 3 : 4), nullptr, std::move(v), "")), true;
      }
      if (p.query_ == "web") {  // web photos: sizes of 0 x 0 (the first is the tile), or all under 150 px (the largest)
        std::vector<P<T::InlineQueryResult>> v;
        auto photo = [](std::vector<std::tuple<const char *, int, int, int>> sizes) {
          auto x = mk<T::photo>();
          for (auto [type, w, h, file] : sizes) x->sizes_.push_back(mk<T::photoSize>(type, fake::file(file, 1000, true, "/files/t" + std::to_string(file) + ".jpg"), w, h, std::vector<int32_t>()));
          return x;
        };
        v.push_back(mk<T::inlineQueryResultPhoto>("w1", photo({{"s", 0, 0, 7762}, {"x", 0, 0, 7763}}), "Web", ""));
        v.push_back(mk<T::inlineQueryResultPhoto>("w2", photo({{"s", 90, 68, 7764}, {"m", 120, 90, 7765}, {"x", 0, 0, 7766}}), "Small", ""));
        return ctx.reply(mk<T::inlineQueryResults>(kQuery + 5, nullptr, std::move(v), "")), true;
      }
      ctx.reply(gif_results(p.offset_ == "p2"));
      return true;
    }
    case T::sendInlineQueryResultMessage::ID: {
      auto &p = static_cast<T::sendInlineQueryResultMessage &>(f);
      if (p.query_id_ < kQuery || p.query_id_ > kQuery + 2) return ctx.error(400, "QUERY_ID_INVALID"), true;
      auto one = [&] {  // as TDLib: updateNewMessage, then the answer, both pending under id 7000, via the bot
        auto m = fake::message(p.chat_id_, 7000, kMe, true, "out", "inline " + p.result_id_);
        m->via_bot_user_id_ = p.query_id_ == kQuery + 2 ? 7703 : 7702;
        m->sending_state_ = mk<T::messageSendingStatePending>();
        return m;
      };
      ctx.update(mk<T::updateNewMessage>(one()));
      ctx.reply(one());
      return true;
    }
    case T::downloadFile::ID: {  // a result's thumbnail: here at once, or held
      auto &p = static_cast<T::downloadFile &>(f);
      if (p.file_id_ < 7750 || p.file_id_ > 7799) return false;
      if ((p.file_id_ == 7760 || p.file_id_ == 7761) && !fake::is_downloaded(p.file_id_)) {
        std::lock_guard<std::mutex> l(mu);
        held[p.file_id_].push_back(ctx);
        return true;
      }
      fake::mark_downloaded(p.file_id_);
      ctx.reply(fake::file(p.file_id_, 1000, true, "/files/t" + std::to_string(p.file_id_) + ".jpg"));
      return true;
    }
    case T::cancelDownloadFile::ID: {  // a held download ends as TDLib's does when cancelled
      const int file = static_cast<T::cancelDownloadFile &>(f).file_id_;
      if (file < 7750 || file > 7799) return false;
      std::vector<Ctx> waiting;
      {
        std::lock_guard<std::mutex> l(mu);
        waiting.swap(held[file]);
      }
      for (Ctx &w : waiting) w.error(400, "File download has failed or was canceled");
      ctx.ok();
      return true;
    }
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &) {
  if (cmd != "bdone") {
    return false;
  }
  int file = 0;
  in >> file;
  std::vector<Ctx> waiting;
  {
    std::lock_guard<std::mutex> l(mu);
    waiting.swap(held[file]);
  }
  fake::mark_downloaded(file);
  for (Ctx &w : waiting) w.reply(fake::file(file, 1000, true, "/files/t" + std::to_string(file) + ".jpg"));
  fprintf(stderr, "FAKE bots ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command, true};

}  // namespace

// The fake TDLib's shared media (searchChatMessages with the info page's five filters, getChatMessageCount), for drive28. Chat 5020
// holds: media 8160 (photo), 8150 (video), 8140 (photo) in two pages, the second starting with the first one's last message; files
// 8250 and 8240, after a first answer that is empty with a way on; a link 8550; music 8350; voice 8460 and a round video 8450.
// Chat 5021 has nothing, counts of -1 (as TDLib's for a secret chat) and links whose every page is empty with a way on. Chat 5099
// fails. Any other search is fake_requests.cpp's.
#include "fake.h"

#include <map>
#include <string>
#include <vector>

namespace {
using fake::Ctx;
using namespace td::td_api;

// Message id -> the fake's content kind.
const std::map<int64_t, std::string> kinds = {{8160, "photo"}, {8150, "video"},     {8140, "photo"}, {8250, "docfull"}, {8240, "docfull"},
                                              {8350, "audiofull"}, {8460, "wave"}, {8450, "vnote"}, {8550, "textlink"}};

bool tab(int filter) {
  return filter == searchMessagesFilterPhotoAndVideo::ID || filter == searchMessagesFilterDocument::ID ||
         filter == searchMessagesFilterUrl::ID || filter == searchMessagesFilterAudio::ID ||
         filter == searchMessagesFilterVoiceAndVideoNote::ID;
}

void answer_search(const searchChatMessages &p, Ctx &ctx) {
  if (p.chat_id_ == 5099) return ctx.error(400, "CHAT_NOT_FOUND");
  const int filter = p.filter_->get_id();
  const int64_t from = p.from_message_id_;
  std::vector<int64_t> ids;
  int64_t next = 0;
  if (p.chat_id_ == 5021) {
    if (filter == searchMessagesFilterUrl::ID) next = (from ? from : 9000) - 1;
  } else if (p.chat_id_ == 5020) {
    if (filter == searchMessagesFilterPhotoAndVideo::ID) {
      ids = from == 0 ? std::vector<int64_t>{8160, 8150} : std::vector<int64_t>{8150, 8140};
      next = from == 0 ? 8150 : 0;
    } else if (filter == searchMessagesFilterDocument::ID) {
      if (from == 0) next = 8260;
      else ids = {8250, 8240};
    } else if (filter == searchMessagesFilterUrl::ID) {
      ids = {8550};
    } else if (filter == searchMessagesFilterAudio::ID) {
      ids = {8350};
    } else {
      ids = {8460, 8450};
    }
  }
  std::vector<object_ptr<message>> out;
  for (int64_t id : ids) {
    auto m = fake::message(p.chat_id_, id, 12, false, kinds.at(id));
    m->date_ = 3000 + static_cast<int32_t>(id);
    m->can_be_saved_ = true;
    out.push_back(std::move(m));
  }
  const int n = static_cast<int>(out.size());
  ctx.reply(make_object<foundChatMessages>(n, std::move(out), next));
}

void answer_count(const getChatMessageCount &p, Ctx &ctx) {
  if (p.chat_id_ == 5099) return ctx.error(400, "CHAT_NOT_FOUND");
  const int f = p.filter_ ? p.filter_->get_id() : 0;
  int n = 0;
  if (p.chat_id_ == 5021) n = -1;
  else if (p.chat_id_ == 5020)
    n = f == searchMessagesFilterPhotoAndVideo::ID ? 5 : f == searchMessagesFilterDocument::ID ? 2 : f == searchMessagesFilterUrl::ID ? 1
        : f == searchMessagesFilterAudio::ID ? 3 : f == searchMessagesFilterVoiceAndVideoNote::ID ? 4 : 0;
  ctx.reply(make_object<count>(n));
}

bool request(Function &f, Ctx &ctx) {
  if (f.get_id() == getChatMessageCount::ID) {
    answer_count(static_cast<getChatMessageCount &>(f), ctx);
    return true;
  }
  if (f.get_id() != searchChatMessages::ID) return false;
  auto &p = static_cast<searchChatMessages &>(f);
  if (!p.filter_ || !tab(p.filter_->get_id()) || !p.query_.empty() || p.topic_id_) return false;
  answer_search(p, ctx);
  return true;
}

// first: before fake_requests.cpp, which answers every searchChatMessages.
fake::Group g{request, nullptr, true};
}  // namespace

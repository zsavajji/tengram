// The fake TDLib's storage, network statistics and automatic downloads: getStorageStatisticsFast, optimizeStorage, getNetworkStatistics,
// resetNetworkStatistics, and a message world of its own whose files download as the drive says (message ids and file ids 9200 to 9299).
// The stdin commands are
//   dmsg <chat> <id> <kind> <file> <size> [<state> [out|pending|secret]]
//        a new incoming message whose file is `file` (kind photo|video|anim|doc|audio|vnote|voice|sticker|text); state new (to download), done,
//        active (downloading already) or nodl (cannot be downloaded); the last word makes it outgoing, still sending or self-destructing
//   dfinish <file>      the file's download ends: updateFile with the finished file
//   dfail <Request> <code> <message...>   the next request of that name is answered with this error
// A file of 9250 to 9269 is answered finished at once by downloadFile, 9299 with an error, the others are held until `dfinish`.
// Every command ends with the line "FAKE data ack <cmd>" on stderr, which the drive waits for before it goes on.
#include "fake.h"

#include <cstdio>
#include <map>
#include <mutex>
#include <set>
#include <string>

namespace {

namespace T = td::td_api;
using fake::Ctx;
template <class X> using P = T::object_ptr<X>;
template <class X, class... A> P<X> mk(A &&...a) { return T::make_object<X>(std::forward<A>(a)...); }

struct Msg {
  int64_t chat;
  std::string kind, flag;
  int file, state;  // state 0 new, 1 done, 2 active, 3 nodl
  int64_t size;
};

std::mutex mu;
std::map<int64_t, Msg> msgs;                       // by message id
std::map<std::string, std::pair<int, std::string>> fails;
std::set<int> finished_files;

bool failed(Ctx &ctx, const char *name) {
  std::lock_guard<std::mutex> l(mu);
  auto it = fails.find(name);
  if (it == fails.end()) return false;
  ctx.error(it->second.first, it->second.second);
  fails.erase(it);
  return true;
}

P<T::file> file_of(const Msg &m) {
  const bool done = m.state == 1 || finished_files.count(m.file);
  const std::string path = "/files/auto" + std::to_string(m.file) + (m.kind == "photo" ? ".jpg" : m.kind.rfind("doc", 0) == 0 ? ".pdf" : "");
  return mk<T::file>(m.file, m.size, m.size, mk<T::localFile>(done ? path : "", m.state == 0 && !done, false, m.state == 2 && !done, done, 0, 0, 0), nullptr);
}

P<T::message> message_of(int64_t id, const Msg &m) {
  P<T::MessageContent> c;
  auto cap = [] { return fake::text(""); };
  if (m.kind == "photo") {
    auto x = mk<T::messagePhoto>(); x->caption_ = cap(); x->photo_ = mk<T::photo>();
    x->photo_->sizes_.push_back(mk<T::photoSize>("x", file_of(m), 800, 600, std::vector<int32_t>()));
    c = std::move(x);
  } else if (m.kind == "video") {
    auto x = mk<T::messageVideo>(); x->caption_ = cap(); x->video_ = mk<T::video>(); x->video_->video_ = file_of(m); c = std::move(x);
  } else if (m.kind == "anim") {
    auto x = mk<T::messageAnimation>(); x->caption_ = cap(); x->animation_ = mk<T::animation>(); x->animation_->animation_ = file_of(m); c = std::move(x);
  } else if (m.kind.rfind("doc", 0) == 0) {  // doc, docdot (a hidden name), docweird (characters a file system refuses), docempty
    auto x = mk<T::messageDocument>(); x->caption_ = cap(); x->document_ = mk<T::document>();
    x->document_->file_name_ = m.kind == "docdot" ? ".hidden" : m.kind == "docweird" ? "a/b:c*d.pdf" : m.kind == "docempty" ? "" : "a.pdf";
    x->document_->document_ = file_of(m); c = std::move(x);
  } else if (m.kind == "audio") {
    auto x = mk<T::messageAudio>(); x->caption_ = cap(); x->audio_ = mk<T::audio>(); x->audio_->audio_ = file_of(m); c = std::move(x);
  } else if (m.kind == "vnote") {
    auto x = mk<T::messageVideoNote>(); x->video_note_ = mk<T::videoNote>(); x->video_note_->video_ = file_of(m); c = std::move(x);
  } else if (m.kind == "voice") {
    auto x = mk<T::messageVoiceNote>(); x->caption_ = cap(); x->voice_note_ = mk<T::voiceNote>(); x->voice_note_->voice_ = file_of(m); c = std::move(x);
  } else if (m.kind == "sticker") {
    auto x = mk<T::messageSticker>(); x->sticker_ = mk<T::sticker>(); x->sticker_->sticker_ = file_of(m); c = std::move(x);
  } else {
    c = mk<T::messageText>(fake::text("text"), nullptr, nullptr);
  }
  const bool out = m.flag == "out";
  auto r = mk<T::message>();
  r->id_ = id;
  r->chat_id_ = m.chat;
  r->sender_id_ = mk<T::messageSenderUser>(out ? 123456789012345LL : 12);
  r->is_outgoing_ = out;
  r->can_be_saved_ = true;
  r->date_ = 6000;
  r->content_ = std::move(c);
  if (m.flag == "pending") r->sending_state_ = mk<T::messageSendingStatePending>();
  if (m.flag == "secret") r->self_destruct_type_ = mk<T::messageSelfDestructTypeImmediately>();
  return r;
}

bool request(T::Function &f, Ctx &ctx) {
  switch (f.get_id()) {
    case T::getMessage::ID: {
      auto &p = static_cast<T::getMessage &>(f);
      std::lock_guard<std::mutex> l(mu);
      auto it = msgs.find(p.message_id_);
      if (it == msgs.end() || it->second.chat != p.chat_id_) return false;
      ctx.reply(message_of(p.message_id_, it->second));
      return true;
    }
    case T::downloadFile::ID: {
      auto &p = static_cast<T::downloadFile &>(f);
      if (p.file_id_ < 9200 || p.file_id_ > 9299) return false;
      if (failed(ctx, "downloadFile")) return true;
      if (p.file_id_ == 9299) return ctx.error(500, "Download refused"), true;
      if (p.file_id_ >= 9250 && p.file_id_ <= 9269) {
        fake::mark_downloaded(p.file_id_);
        std::lock_guard<std::mutex> l(mu);
        finished_files.insert(p.file_id_);
        ctx.reply(mk<T::file>(p.file_id_, 100, 100, mk<T::localFile>("/files/auto" + std::to_string(p.file_id_), true, false, false, true, 100, 100, 100), nullptr));
        return true;
      }
      ctx.reply(mk<T::file>(p.file_id_, 100, 100, mk<T::localFile>("", true, false, true, false, 0, 0, 0), nullptr));
      return true;
    }
    case T::getStorageStatisticsFast::ID:
      if (failed(ctx, "getStorageStatisticsFast")) return true;
      ctx.reply(mk<T::storageStatisticsFast>(7340032, 42, 1048576, 2048, 4096));
      return true;
    case T::optimizeStorage::ID:
      if (failed(ctx, "optimizeStorage")) return true;
      ctx.reply(mk<T::storageStatistics>(5242880, 17, std::vector<P<T::storageStatisticsByChat>>()));
      return true;
    case T::getNetworkStatistics::ID: {
      if (failed(ctx, "getNetworkStatistics")) return true;
      std::vector<P<T::NetworkStatisticsEntry>> v;
      v.push_back(mk<T::networkStatisticsEntryFile>(mk<T::fileTypePhoto>(), mk<T::networkTypeWiFi>(), 1000, 2000));
      v.push_back(mk<T::networkStatisticsEntryFile>(mk<T::fileTypeVideo>(), mk<T::networkTypeMobile>(), 30, 40));
      v.push_back(mk<T::networkStatisticsEntryFile>(mk<T::fileTypeDocument>(), mk<T::networkTypeMobileRoaming>(), 5, 6));
      v.push_back(mk<T::networkStatisticsEntryFile>(mk<T::fileTypeAudio>(), mk<T::networkTypeOther>(), 70, 80));
      v.push_back(mk<T::networkStatisticsEntryFile>(mk<T::fileTypeAudio>(), mk<T::networkTypeNone>(), 1, 1));
      v.push_back(mk<T::networkStatisticsEntryFile>(mk<T::fileTypeAudio>(), nullptr, 2, 2));
      v.push_back(mk<T::networkStatisticsEntryCall>(mk<T::networkTypeWiFi>(), 300, 400, 12.5));
      v.push_back(mk<T::networkStatisticsEntryCall>(nullptr, 9, 9, 1.0));
      v.push_back(nullptr);
      ctx.reply(mk<T::networkStatistics>(1700000000, std::move(v)));
      return true;
    }
    case T::resetNetworkStatistics::ID:
      if (failed(ctx, "resetNetworkStatistics")) return true;
      ctx.ok();
      return true;
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  if (cmd == "dmsg") {
    Msg m;
    int64_t id = 0;
    std::string state = "new";
    in >> m.chat >> id >> m.kind >> m.file >> m.size;
    in >> state >> m.flag;
    m.state = state == "done" ? 1 : state == "active" ? 2 : state == "nodl" ? 3 : 0;
    P<T::message> message;
    {
      std::lock_guard<std::mutex> l(mu);
      msgs[id] = m;
      message = message_of(id, m);
    }
    ctx.update(mk<T::updateNewMessage>(std::move(message)));
  } else if (cmd == "dfinish") {
    int file = 0;
    in >> file;
    fake::mark_downloaded(file);
    {
      std::lock_guard<std::mutex> l(mu);
      finished_files.insert(file);
    }
    ctx.update(mk<T::updateFile>(mk<T::file>(file, 100, 100, mk<T::localFile>("/files/auto" + std::to_string(file), true, false, false, true, 100, 100, 100), nullptr)));
  } else if (cmd == "dfail") {
    std::string name, msg;
    int code = 400;
    in >> name >> code;
    std::getline(in, msg);
    std::lock_guard<std::mutex> l(mu);
    fails[name] = {code, msg.empty() ? msg : msg.substr(1)};
  } else {
    return false;
  }
  fprintf(stderr, "FAKE data ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command};

}  // namespace

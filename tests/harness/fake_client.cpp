// A scripted TDLib for testing tengramd on the Mac: replaces td::ClientManager.
#include <td/telegram/Client.h>

#include "fake.h"
#include "hub.h"
#include "trace.h"

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <iostream>
#include <sstream>
#include <thread>
#include <map>
#include <tuple>
#include <set>

namespace td_api = td::td_api;
using td_api::make_object;


using namespace td_api;
void notifier_action(const std::string &action, int64_t chat);
void mode_network(bool available, bool wifi);
void mode_screen(bool on);

// One line to the file FAKE_TRACE names and, with to_stderr, to stderr as "FAKE <line>".
static void trace_line(const std::string &line, bool to_stderr) {
  static std::mutex mu;
  static FILE *f = getenv("FAKE_TRACE") ? fopen(getenv("FAKE_TRACE"), "w") : nullptr;
  std::lock_guard<std::mutex> l(mu);
  if (f) { fprintf(f, "%s\n", line.c_str()); fflush(f); }
  if (to_stderr) fprintf(stderr, "FAKE %s\n", line.c_str());
}
void ftrace(const char *fmt, ...) {
  char buf[4096];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  trace_line(buf, true);
}
// TDLib's to_string hides secrets; the transcripts check the (made-up) values the engine sends, so they go back in.
static void reveal(std::string &line, const char *field, const std::string &value) {
  const std::string hidden = std::string(" ") + field + " = [REDACTED]";
  const std::size_t at = line.find(hidden);
  if (at != std::string::npos) line.replace(at, hidden.size(), std::string(" ") + field + " = " + value);
}
static void reveal_secrets(std::string &line, const td_api::Function &f) {
  auto quoted = [](const std::string &s) { return "\"" + s + "\""; };
  switch (f.get_id()) {
    case td_api::setAuthenticationPhoneNumber::ID: {
      const auto &s = static_cast<const td_api::setAuthenticationPhoneNumber &>(f).settings_;
      if (s && s->authentication_tokens_.empty()) reveal(line, "authentication_tokens", "vector[0] { }");
      break;
    }
    case td_api::checkAuthenticationPassword::ID:
      reveal(line, "password", quoted(static_cast<const td_api::checkAuthenticationPassword &>(f).password_));
      break;
    case td_api::setPassword::ID: {
      const auto &p = static_cast<const td_api::setPassword &>(f);
      reveal(line, "old_password", quoted(p.old_password_));
      reveal(line, "new_password", quoted(p.new_password_));
      break;
    }
    case td_api::setRecoveryEmailAddress::ID:
      reveal(line, "password", quoted(static_cast<const td_api::setRecoveryEmailAddress &>(f).password_));
      break;
    case td_api::getCallbackQueryAnswer::ID: {
      const auto &p = static_cast<const td_api::getCallbackQueryAnswer &>(f).payload_;
      if (p && p->get_id() == td_api::callbackQueryPayloadDataWithPassword::ID)
        reveal(line, "password", quoted(static_cast<const td_api::callbackQueryPayloadDataWithPassword &>(*p).password_));
      break;
    }
  }
}
// td_api's to_string on one line (runs of white space in its layout become one space).
static std::string request_line(const td_api::Function &f) {
  std::string in = td_api::to_string(f), out;
  bool space = false;
  for (char ch : in) {
    if (ch == '\n' || ch == ' ') { space = true; continue; }
    if (space && !out.empty()) out += ' ';
    space = false;
    out += ch;
  }
  reveal_secrets(out, f);
  return out;
}

static object_ptr<message> msg(int64_t id, int64_t sender, bool out, int date, object_ptr<MessageContent> c) {
  auto m = make_object<message>();
  m->id_ = id;
  m->sender_id_ = make_object<messageSenderUser>(sender);
  m->is_outgoing_ = out;
  m->date_ = date;
  m->content_ = std::move(c);
  return m;
}
static object_ptr<formattedText> ft(const std::string &t) { return make_object<formattedText>(t, std::vector<object_ptr<textEntity>>()); }
static object_ptr<MessageContent> txt(const std::string &t) { return make_object<messageText>(ft(t), nullptr, nullptr); }

static object_ptr<MessageContent> photo_msg(const std::string &cap) {
  auto p = make_object<messagePhoto>(); p->photo_ = make_object<photo>(); p->caption_ = ft(cap); return p;
}
static object_ptr<MessageContent> voice_msg(int secs) {
  auto v = make_object<messageVoiceNote>(); v->voice_note_ = make_object<voiceNote>(); v->voice_note_->duration_ = secs; v->caption_ = ft(""); return v;
}

static std::mutex dmu;
static std::set<int> downloaded = [] { std::set<int> d; if (getenv("FAKE_DOWNLOADED")) d.insert(atoi(getenv("FAKE_DOWNLOADED"))); return d; }();
struct ChatSpec {
  int64_t id; int type; /*0 private 1 basic group 2 supergroup 3 channel*/ std::string title;
  bool main, archive; bool pinned; int unread; bool marked;
  bool default_mute; int mute_for;
  int photo_file; // 0 none, else file id (not downloaded); negative = already downloaded
  object_ptr<message> last;
  int64_t read_outbox;
};

// The scenario's chat muted for an hour (mute_for 3600). With FAKE_MUTE_T0 (the second the data folder was first used) the fake
// says what is left of T0 + 1 h, so a restart learns the same end however long after the first start it happens.
static int mute_left(int mute_for) {
  const char *t0 = getenv("FAKE_MUTE_T0");
  if (!t0 || mute_for != 3600) return mute_for;
  return std::max<long>(1, atol(t0) + 3600 - (long)time(nullptr));
}

static object_ptr<chat> make_chat(ChatSpec &s) {
  auto c = make_object<chat>();
  c->id_ = s.id;
  if (s.type == 0) c->type_ = make_object<chatTypePrivate>(s.id);
  else if (s.type == 1) c->type_ = make_object<chatTypeBasicGroup>(s.id);
  else c->type_ = make_object<chatTypeSupergroup>(s.id, s.type == 3);
  c->title_ = s.title;
  if (s.photo_file) {
    int id = s.photo_file < 0 ? -s.photo_file : s.photo_file;
    bool done = s.photo_file < 0 || downloaded.count(id);
    c->photo_ = make_object<chatPhotoInfo>(make_object<file>(id, 100, 100,
        make_object<localFile>(done ? "/files/photo" + std::to_string(id) + ".jpg" : "", !done, false, false, done, 0, 0, 0), nullptr), nullptr, nullptr, false, false);
  }
  if (s.main) { c->chat_lists_.push_back(make_object<chatListMain>()); c->positions_.push_back(make_object<chatPosition>(make_object<chatListMain>(), s.pinned ? 5 : 0, s.pinned, nullptr)); }
  if (s.archive) { c->chat_lists_.push_back(make_object<chatListArchive>()); c->positions_.push_back(make_object<chatPosition>(make_object<chatListArchive>(), 0, false, nullptr)); }
  c->unread_count_ = s.unread; c->is_marked_as_unread_ = s.marked;
  c->last_read_outbox_message_id_ = s.read_outbox;
  if (getenv("FAKE_READ_INBOX")) c->last_read_inbox_message_id_ = atoll(getenv("FAKE_READ_INBOX"));
  c->notification_settings_ = make_object<chatNotificationSettings>(s.default_mute, mute_left(s.mute_for), true, 0, true, false, true, false, true, 0, true, false, true, false, true, false);
  if (s.last) { s.last->chat_id_ = s.id; c->last_message_ = std::move(s.last); }
  return c;
}

static std::vector<std::tuple<int64_t, int, std::string>> injected;
static std::mutex injmu;
static std::vector<ChatSpec> scenario() {
  std::vector<ChatSpec> v;
  // 1 private, text with newline, incoming, pinned, photo to download
  v.push_back({1, 0, "Anna", true, false, true, 2, false, true, 0, 101, msg(10, 11, false, 1000, txt("hello\nworld\tx")), 0});
  // 2 basic group, photo without caption from Bob, own mute 1 h
  // FAKE_LAST2=n: the chat's newest message is n, which the history below (10 to 1000 by 10) holds when n is one of them
  v.push_back({2, 1, "Friends", true, false, false, 0, false, false, 3600, 0, getenv("FAKE_LAST2") ? msg(atoi(getenv("FAKE_LAST2")), 12, false, 2000, txt("m" + std::string(getenv("FAKE_LAST2")))) : msg(20, 12, false, 2000, photo_msg("")), 0});
  // 3 channel, default mute (channel scope), text
  v.push_back({3, 3, "News", true, false, false, 0, true, true, 0, -103, msg(30, 13, false, 3000, txt("Breaking")), 0});
  // 4 archived private, our voice note of 75 s, read by them
  v.push_back({4, 0, "Carl", false, true, false, 0, false, true, 0, 0, msg(40, 99, true, 4000, voice_msg(75)), 40});
  { std::lock_guard<std::mutex> l(injmu); for (auto &t : injected) v.push_back({std::get<0>(t), std::get<1>(t), std::get<2>(t), true, false, false, 0, false, true, 0, 0, nullptr, 0}); }
  return v;
}

static std::vector<object_ptr<Object>> scenario_updates() {
  std::vector<object_ptr<Object>> out;
  for (int64_t uid : {11, 12, 13}) {
    auto u = make_object<user>(); u->id_ = uid; u->first_name_ = uid == 11 ? "Anna" : uid == 12 ? "Bob" : "Cleo"; u->last_name_ = uid == 12 ? "Brown" : "";
    out.push_back(make_object<updateUser>(std::move(u)));
  }
  return out;
}

template <class T> static object_ptr<textEntity> ent(int o, int l, object_ptr<T> t) { return make_object<textEntity>(o, l, std::move(t)); }
static object_ptr<formattedText> fte(const std::string &t, std::vector<object_ptr<textEntity>> es) { return make_object<formattedText>(t, std::move(es)); }
static std::vector<object_ptr<textEntity>> bolds(int o, int l) { std::vector<object_ptr<textEntity>> v; v.push_back(ent(o, l, make_object<textEntityTypeBold>())); return v; }

static std::map<int, std::string> real_paths;  // files whose local path is a file the drive made (kinds voicefile, voicedl), by id
static object_ptr<file> mkfile(int id, int64_t size, bool done, const std::string &path) {
  { std::lock_guard<std::mutex> l(dmu); done = done || downloaded.count(id); }
  std::string p = path;
  if (p.empty()) { std::lock_guard<std::mutex> l(dmu); auto r = real_paths.find(id); p = r != real_paths.end() ? r->second : "/files/dl" + std::to_string(id); }
  return make_object<file>(id, size, size, make_object<localFile>(done ? p : "", !done, false, false, done, 0, 0, 0), nullptr);
}
static object_ptr<minithumbnail> mini() { auto t = make_object<minithumbnail>(); t->width_ = 4; t->height_ = 3; t->data_ = "\xFF\xD8mini"; return t; }
static std::string wave_input() { std::string w(100, 0); for (int i = 0; i < 100; i++) w[i] = (char)((i * 37 + 11) & 0xFF); return w; }

static object_ptr<MessageContent> build_content(const std::string &kind, const std::string &rest, bool &out) {
  object_ptr<MessageContent> ct;
        if (kind == "photocap") ct = photo_msg("a caption");
        else if (kind == "voice") ct = voice_msg(5);
        else if (kind == "text") ct = txt(rest);
        else if (kind == "out") { ct = txt(rest); out = true; }
        else if (kind == "add") { auto m = make_object<messageChatAddMembers>(); m->member_user_ids_ = {13}; ct = std::move(m); }
        else if (kind == "addself") { auto m = make_object<messageChatAddMembers>(); m->member_user_ids_ = {12}; ct = std::move(m); }
        else if (kind == "addmany") { auto m = make_object<messageChatAddMembers>(); m->member_user_ids_ = {13, 14, 15}; ct = std::move(m); }
        else if (kind == "left") { auto m = make_object<messageChatDeleteMember>(); m->user_id_ = 12; ct = std::move(m); }
        else if (kind == "title") { auto m = make_object<messageChatChangeTitle>(); m->title_ = rest; ct = std::move(m); }
        else if (kind == "pin") ct = make_object<messagePinMessage>(5);
        else if (kind == "call") { auto m = make_object<messageCall>(); m->is_video_ = false; m->discard_reason_ = make_object<callDiscardReasonMissed>(); ct = std::move(m); }
        else if (kind == "poll") { auto m = make_object<messagePoll>(); m->poll_ = make_object<poll>(); m->poll_->question_ = ft("Lunch?"); ct = std::move(m); }
        else if (kind == "contact") { auto m = make_object<messageContact>(); m->contact_ = make_object<contact>(); m->contact_->first_name_ = "Dan"; m->contact_->last_name_ = "Ed"; ct = std::move(m); }
        else if (kind == "sticker") { auto m = make_object<messageSticker>(); m->sticker_ = make_object<sticker>(); m->sticker_->emoji_ = "\xF0\x9F\x98\x80"; ct = std::move(m); }
        else if (kind == "doc") { auto m = make_object<messageDocument>(); m->document_ = make_object<document>(); m->document_->file_name_ = "a.pdf"; m->caption_ = ft(""); ct = std::move(m); }
        else if (kind == "audio") { auto m = make_object<messageAudio>(); m->audio_ = make_object<audio>(); m->audio_->performer_ = "P"; m->audio_->title_ = "T"; m->caption_ = ft(""); ct = std::move(m); }
        else if (kind == "textlink") { auto m = make_object<messageText>(); m->text_ = ft("see this"); m->link_preview_ = make_object<linkPreview>(); m->link_preview_->title_ = "Site title"; m->link_preview_->description_ = ft("Site desc"); m->link_preview_->url_ = "http://example.org/"; ct = std::move(m); }
        else if (kind == "photo") {
          auto m = make_object<messagePhoto>(); m->caption_ = ft(rest); m->photo_ = make_object<photo>(); m->photo_->minithumbnail_ = mini();
          auto a = make_object<photoSize>(); a->type_ = "s"; a->width_ = 90; a->height_ = 60; a->photo_ = mkfile(301, 1000, false, "");
          auto b = make_object<photoSize>(); b->type_ = "x"; b->width_ = 800; b->height_ = 600; b->photo_ = mkfile(302, 55555, true, "/files/p302.jpg");
          m->photo_->sizes_.push_back(std::move(a)); m->photo_->sizes_.push_back(std::move(b)); ct = std::move(m); }
        else if (kind == "video") { auto m = make_object<messageVideo>(); m->caption_ = ft(rest.empty() ? "vcap" : rest); m->video_ = make_object<video>(); m->video_->duration_ = 12; m->video_->width_ = 640; m->video_->height_ = 480; m->video_->minithumbnail_ = mini(); m->video_->video_ = mkfile(311, 9999, false, ""); ct = std::move(m); }
        else if (kind == "anim") { auto m = make_object<messageAnimation>(); m->caption_ = ft(""); m->animation_ = make_object<animation>(); m->animation_->duration_ = 3; m->animation_->width_ = 320; m->animation_->height_ = 240; m->animation_->animation_ = mkfile(341, 777, true, "/files/g341.mp4"); ct = std::move(m); }
        else if (kind == "vnote") { auto m = make_object<messageVideoNote>(); m->is_viewed_ = true; m->video_note_ = make_object<videoNote>(); m->video_note_->duration_ = 7; m->video_note_->length_ = 240; m->video_note_->minithumbnail_ = mini(); m->video_note_->video_ = mkfile(351, 4242, false, ""); ct = std::move(m); }
        else if (kind == "wave") { auto m = make_object<messageVoiceNote>(); m->caption_ = ft(""); m->voice_note_ = make_object<voiceNote>(); m->voice_note_->duration_ = 9; m->voice_note_->waveform_ = wave_input(); m->voice_note_->voice_ = mkfile(321, 500, true, "/files/v321.oga"); ct = std::move(m); }
        else if (kind == "voicefile" || kind == "voicedl") {  // a voice note whose file is at the path `rest`: here already, or to download
          int fid = kind == "voicefile" ? 323 : 322;
          { std::lock_guard<std::mutex> l(dmu); real_paths[fid] = rest; if (kind == "voicedl") downloaded.erase(fid); }
          auto m = make_object<messageVoiceNote>(); m->caption_ = ft(""); m->voice_note_ = make_object<voiceNote>(); m->voice_note_->duration_ = 3;
          m->voice_note_->voice_ = mkfile(fid, 500, kind == "voicefile", rest); ct = std::move(m); }
        else if (kind == "docfull") { auto m = make_object<messageDocument>(); m->caption_ = ft("doc cap"); m->document_ = make_object<document>(); m->document_->file_name_ = "report.pdf"; m->document_->minithumbnail_ = mini(); m->document_->document_ = mkfile(331, 123456, false, ""); ct = std::move(m); }
        else if (kind == "stickerwebp" || kind == "stickertgs") { auto m = make_object<messageSticker>(); m->sticker_ = make_object<sticker>(); m->sticker_->emoji_ = "\xF0\x9F\x98\x80"; m->sticker_->width_ = 512; m->sticker_->height_ = 512; if (kind == "stickerwebp") m->sticker_->format_ = make_object<stickerFormatWebp>(); else m->sticker_->format_ = make_object<stickerFormatTgs>(); m->sticker_->sticker_ = mkfile(361, 20000, false, ""); ct = std::move(m); }
        else if (kind == "audiofull") { auto m = make_object<messageAudio>(); m->caption_ = ft(""); m->audio_ = make_object<audio>(); m->audio_->performer_ = "Perf"; m->audio_->title_ = "Song"; m->audio_->duration_ = 200; m->audio_->audio_ = mkfile(371, 3000000, false, ""); ct = std::move(m); }
        else if (kind == "loc") { auto m = make_object<messageLocation>(); m->location_ = make_object<location>(); m->location_->latitude_ = 45.4642; m->location_->longitude_ = 9.19; ct = std::move(m); }
        else if (kind == "venue") { auto m = make_object<messageVenue>(); m->venue_ = make_object<venue>(); m->venue_->title_ = "Bar"; m->venue_->address_ = "Via 1"; m->venue_->location_ = make_object<location>(); m->venue_->location_->latitude_ = -1.5; m->venue_->location_->longitude_ = 2.25; ct = std::move(m); }
        else if (kind == "contactfull") { auto m = make_object<messageContact>(); m->contact_ = make_object<contact>(); m->contact_->first_name_ = "Dan"; m->contact_->last_name_ = "Ed"; m->contact_->phone_number_ = "+391234"; ct = std::move(m); }
        else if (kind == "pollone" || kind == "pollmulti") { auto m = make_object<messagePoll>(); m->poll_ = make_object<poll>(); m->poll_->question_ = ft("Lunch?"); for (const char *o : {"Pizza", "Pasta"}) { auto op = make_object<pollOption>(); op->text_ = ft(o); m->poll_->options_.push_back(std::move(op)); } m->poll_->allows_multiple_answers_ = kind == "pollmulti"; ct = std::move(m); }
        else if (kind == "callok") { auto m = make_object<messageCall>(); m->is_video_ = true; m->duration_ = 65; m->discard_reason_ = make_object<callDiscardReasonHungUp>(); ct = std::move(m); }
        else if (kind == "callvideomissed") { auto m = make_object<messageCall>(); m->is_video_ = true; m->discard_reason_ = make_object<callDiscardReasonDeclined>(); ct = std::move(m); }
        else if (kind == "photolater" || kind == "photolater2") {
          auto m = make_object<messagePhoto>(); m->caption_ = ft(rest); m->photo_ = make_object<photo>();
          auto a = make_object<photoSize>(); a->type_ = "x"; a->width_ = 800; a->height_ = 600; a->photo_ = mkfile(kind == "photolater" ? 303 : 304, 4444, false, "");
          m->photo_->sizes_.push_back(std::move(a)); ct = std::move(m); }
        else if (kind == "docbad" || kind == "docinc") { auto m = make_object<messageDocument>(); m->caption_ = ft(""); m->document_ = make_object<document>(); m->document_->file_name_ = "x.bin"; m->document_->document_ = mkfile(kind == "docbad" ? 999 : 998, 10, false, ""); ct = std::move(m); }
        else if (kind == "textent") {
          std::vector<object_ptr<textEntity>> es;
          es.push_back(ent(0, 4, make_object<textEntityTypeBold>()));
          es.push_back(ent(5, 4, make_object<textEntityTypeTextUrl>("http://x.org/")));
          es.push_back(ent(2, 2, make_object<textEntityTypeCashtag>()));          // left out
          es.push_back(ent(10, 4, make_object<textEntityTypeMentionName>(11)));
          auto m = make_object<messageText>(); m->text_ = fte("bold link @ann", std::move(es)); ct = std::move(m); }
        else if (kind == "textentlink") {
          auto m = make_object<messageText>(); m->text_ = fte("see this", bolds(0, 3)); m->link_preview_ = make_object<linkPreview>(); m->link_preview_->title_ = "Site title"; ct = std::move(m); }
        else if (kind == "textonlyskipped") {
          std::vector<object_ptr<textEntity>> es; es.push_back(ent(0, 2, make_object<textEntityTypeCustomEmoji>(5))); es.push_back(ent(0, 2, make_object<textEntityTypeBankCardNumber>()));
          auto m = make_object<messageText>(); m->text_ = fte("only skipped", std::move(es)); ct = std::move(m); }
        else if (kind == "textall") {
          std::vector<object_ptr<textEntity>> es; int i = 0;
          es.push_back(ent(i++, 1, make_object<textEntityTypeItalic>())); es.push_back(ent(i++, 1, make_object<textEntityTypeUnderline>()));
          es.push_back(ent(i++, 1, make_object<textEntityTypeStrikethrough>())); es.push_back(ent(i++, 1, make_object<textEntityTypeSpoiler>()));
          es.push_back(ent(i++, 1, make_object<textEntityTypeCode>())); es.push_back(ent(i++, 1, make_object<textEntityTypePre>()));
          es.push_back(ent(i++, 1, make_object<textEntityTypePreCode>("cpp"))); es.push_back(ent(i++, 1, make_object<textEntityTypePreCode>("")));
          es.push_back(ent(i++, 1, make_object<textEntityTypeBlockQuote>())); es.push_back(ent(i++, 1, make_object<textEntityTypeExpandableBlockQuote>()));
          es.push_back(ent(i++, 1, make_object<textEntityTypeUrl>())); es.push_back(ent(i++, 1, make_object<textEntityTypeMention>()));
          es.push_back(ent(i++, 1, make_object<textEntityTypeHashtag>())); es.push_back(ent(i++, 1, make_object<textEntityTypeBotCommand>()));
          es.push_back(ent(i++, 1, make_object<textEntityTypeEmailAddress>())); es.push_back(ent(i++, 1, make_object<textEntityTypePhoneNumber>()));
          auto m = make_object<messageText>(); m->text_ = fte("abcdefghijklmnopq", std::move(es)); ct = std::move(m); }
        else if (kind == "photoent") {
          auto m = make_object<messagePhoto>(); m->photo_ = make_object<photo>();
          std::vector<object_ptr<textEntity>> es; es.push_back(ent(0, 7, make_object<textEntityTypeItalic>())); es.push_back(ent(8, 4, make_object<textEntityTypePreCode>("cpp")));
          m->caption_ = fte("caption here", std::move(es));
          auto a = make_object<photoSize>(); a->type_ = "x"; a->width_ = 80; a->height_ = 60; a->photo_ = mkfile(302, 55555, true, "/files/p302.jpg"); m->photo_->sizes_.push_back(std::move(a)); ct = std::move(m); }
        else if (kind == "docent") { auto m = make_object<messageDocument>(); m->caption_ = fte("doc caption", [] { std::vector<object_ptr<textEntity>> v; v.push_back(ent(0, 3, make_object<textEntityTypeUnderline>())); return v; }()); m->document_ = make_object<document>(); m->document_->file_name_ = "d.pdf"; m->document_->document_ = mkfile(331, 1, true, "/files/d.pdf"); ct = std::move(m); }
        else if (kind == "voiceent") { auto m = make_object<messageVoiceNote>(); m->caption_ = fte("voice cap", bolds(0, 5)); m->voice_note_ = make_object<voiceNote>(); m->voice_note_->duration_ = 3; ct = std::move(m); }
        else if (kind == "videoent") { auto m = make_object<messageVideo>(); m->caption_ = fte("video cap", bolds(6, 3)); m->video_ = make_object<video>(); ct = std::move(m); }
        else if (kind == "animent") { auto m = make_object<messageAnimation>(); m->caption_ = fte("gif cap", [] { std::vector<object_ptr<textEntity>> v; v.push_back(ent(0, 3, make_object<textEntityTypeSpoiler>())); return v; }()); m->animation_ = make_object<animation>(); ct = std::move(m); }
        else if (kind == "audioent") { auto m = make_object<messageAudio>(); m->caption_ = fte("audio cap", bolds(0, 5)); m->audio_ = make_object<audio>(); m->audio_->title_ = "Song"; ct = std::move(m); }
        else if (kind == "photospoiler") { auto m = make_object<messagePhoto>(); m->has_spoiler_ = true; m->caption_ = ft("sp"); m->photo_ = make_object<photo>(); auto a = make_object<photoSize>(); a->width_ = 8; a->height_ = 6; a->photo_ = mkfile(302, 1, true, "/files/p302.jpg"); m->photo_->sizes_.push_back(std::move(a)); ct = std::move(m); }
        else if (kind == "videospoiler") { auto m = make_object<messageVideo>(); m->has_spoiler_ = true; m->caption_ = fte("v", bolds(0, 1)); m->video_ = make_object<video>(); ct = std::move(m); }
        else if (kind == "animspoiler") { auto m = make_object<messageAnimation>(); m->has_spoiler_ = true; m->caption_ = ft(""); m->animation_ = make_object<animation>(); ct = std::move(m); }
        else ct = make_object<messageDice>();
  return ct;
}


// The content of the pending message TDLib makes of what the engine sends: the same kind, the file named by the input (a local
// path, or an id the fake has), the captions and sizes given.
static object_ptr<file> sent_file(const InputFile *in, int64_t size) {
  static std::atomic<int> next{8000};
  int id = next++;
  std::string path;
  if (in && in->get_id() == inputFileId::ID) id = static_cast<const inputFileId *>(in)->id_;
  if (in && in->get_id() == inputFileLocal::ID) path = static_cast<const inputFileLocal *>(in)->path_;
  return make_object<file>(id, size, size, make_object<localFile>(path.empty() ? "/files/dl" + std::to_string(id) : path, false, false, false, true, size, size, size), nullptr);
}
static object_ptr<formattedText> copy_ft(const formattedText *t) { return t ? ft(t->text_) : ft(""); }
static object_ptr<MessageContent> sent_content(InputMessageContent &in) {
  switch (in.get_id()) {
    case inputMessageText::ID: return txt(static_cast<inputMessageText &>(in).text_->text_);
    case inputMessagePhoto::ID: {
      auto &i = static_cast<inputMessagePhoto &>(in);
      auto m = make_object<messagePhoto>(); m->caption_ = copy_ft(i.caption_.get()); m->photo_ = make_object<photo>();
      auto a = make_object<photoSize>(); a->type_ = "x"; a->width_ = i.photo_->width_; a->height_ = i.photo_->height_; a->photo_ = sent_file(i.photo_->photo_.get(), 5000);
      m->photo_->sizes_.push_back(std::move(a)); return m;
    }
    case inputMessageVideo::ID: {
      auto &i = static_cast<inputMessageVideo &>(in);
      auto m = make_object<messageVideo>(); m->caption_ = copy_ft(i.caption_.get()); m->video_ = make_object<video>();
      m->video_->duration_ = i.video_->duration_; m->video_->width_ = i.video_->width_; m->video_->height_ = i.video_->height_; m->video_->video_ = sent_file(i.video_->video_.get(), 9000); return m;
    }
    case inputMessageDocument::ID: {
      auto &i = static_cast<inputMessageDocument &>(in);
      auto m = make_object<messageDocument>(); m->caption_ = copy_ft(i.caption_.get()); m->document_ = make_object<document>(); m->document_->document_ = sent_file(i.document_->document_.get(), 7000);
      if (m->document_->document_->local_) { auto &p = m->document_->document_->local_->path_; m->document_->file_name_ = p.substr(p.find_last_of('/') + 1); }
      return m;
    }
    case inputMessageAudio::ID: {
      auto &i = static_cast<inputMessageAudio &>(in);
      auto m = make_object<messageAudio>(); m->caption_ = copy_ft(i.caption_.get()); m->audio_ = make_object<audio>(); m->audio_->title_ = i.audio_->title_; m->audio_->performer_ = i.audio_->performer_;
      m->audio_->duration_ = i.audio_->duration_; m->audio_->audio_ = sent_file(i.audio_->audio_.get(), 3000); return m;
    }
    case inputMessageVoiceNote::ID: {
      auto &i = static_cast<inputMessageVoiceNote &>(in);
      auto m = make_object<messageVoiceNote>(); m->caption_ = copy_ft(i.caption_.get()); m->voice_note_ = make_object<voiceNote>();
      m->voice_note_->duration_ = i.voice_note_->duration_; m->voice_note_->waveform_ = i.voice_note_->waveform_; m->voice_note_->voice_ = sent_file(i.voice_note_->voice_note_.get(), 800); return m;
    }
    case inputMessageSticker::ID: {
      auto &i = static_cast<inputMessageSticker &>(in);
      auto m = make_object<messageSticker>(); m->sticker_ = make_object<sticker>(); m->sticker_->emoji_ = i.emoji_; m->sticker_->width_ = i.sticker_->width_; m->sticker_->height_ = i.sticker_->height_;
      m->sticker_->format_ = make_object<stickerFormatWebp>(); m->sticker_->sticker_ = sent_file(i.sticker_->sticker_.get(), 20000); return m;
    }
    case inputMessageLocation::ID: {
      auto &i = static_cast<inputMessageLocation &>(in);
      auto m = make_object<messageLocation>(); m->location_ = make_object<location>(i.location_->latitude_, i.location_->longitude_, i.location_->horizontal_accuracy_); return m;
    }
    case inputMessageLiveLocation::ID: {
      auto &i = static_cast<inputMessageLiveLocation &>(in);
      auto m = make_object<messageLiveLocation>(); auto &l = *i.location_;
      m->location_ = make_object<liveLocation>(make_object<location>(l.location_->latitude_, l.location_->longitude_, l.location_->horizontal_accuracy_), l.live_period_, l.heading_, l.proximity_alert_radius_);
      m->expires_in_ = l.live_period_; return m;
    }
    case inputMessageContact::ID: {
      const auto &k = *static_cast<inputMessageContact &>(in).contact_;
      auto m = make_object<messageContact>(); m->contact_ = make_object<contact>(k.phone_number_, k.first_name_, k.last_name_, "", k.user_id_); return m;
    }
    case inputMessagePoll::ID: {
      auto &i = static_cast<inputMessagePoll &>(in);
      auto m = make_object<messagePoll>(); m->poll_ = make_object<poll>(); m->poll_->id_ = 7777; m->poll_->question_ = copy_ft(i.question_.get()); m->poll_->allows_multiple_answers_ = i.allows_multiple_answers_;
      for (auto &o : i.options_) { auto op = make_object<pollOption>(); op->id_ = std::to_string(m->poll_->options_.size()); op->text_ = copy_ft(o->text_.get()); m->poll_->options_.push_back(std::move(op)); }
      return m;
    }
    default: return make_object<messageDice>();
  }
}

static object_ptr<NotificationGroupType> gtype(char t) {
  if (t == 'm') return make_object<notificationGroupTypeMessages>();
  if (t == 'n') return make_object<notificationGroupTypeMentions>();
  if (t == 's') return make_object<notificationGroupTypeSecretChat>();
  return make_object<notificationGroupTypeCalls>();
}
static int notif_id = 100;
static object_ptr<notification> mknotif(int64_t chatid, int date, bool silent, bool show, const std::string &kind, const std::string &rest, bool other) {
  auto n = make_object<notification>(); n->id_ = ++notif_id; n->date_ = date; n->is_silent_ = silent;
  if (other) { n->type_ = make_object<notificationTypeNewSecretChat>(); return n; }
  bool o = false;
  auto m = msg(1000 + notif_id, 12, false, date, build_content(kind, rest, o)); m->chat_id_ = chatid;
  auto t = make_object<notificationTypeNewMessage>(); t->message_ = std::move(m); t->show_preview_ = show; n->type_ = std::move(t);
  return n;
}

// The requests that a group may answer before the cases of send.
static bool group_first(int32_t id) {
  static const std::set<int32_t> ids = {td_api::getChat::ID, td_api::getMessage::ID, td_api::viewMessages::ID, td_api::downloadFile::ID,
                                        td_api::sendMessage::ID, td_api::createPrivateChat::ID, td_api::getChatHistory::ID,
                                        td_api::getMe::ID, td_api::toggleChatIsPinned::ID, td_api::addChatToList::ID, td_api::setTdlibParameters::ID, td_api::setAuthenticationPhoneNumber::ID, td_api::checkAuthenticationCode::ID};
  return ids.count(id) != 0;
}

namespace td {

class ClientManager::Impl {
 public:
  std::mutex m;
  std::condition_variable cv;
  std::deque<Response> q;
  ClientId next = 0;
  int loads_main = 0, loads_archive = 0;
  std::map<std::pair<int64_t,int64_t>, std::string> edits;
  object_ptr<message> last_sent;
  int history_calls = 0;
  struct Stored { int64_t sender; bool out; std::string kind, rest; bool edited; };
  std::map<std::pair<int64_t,int64_t>, Stored> store;
  std::set<std::pair<int64_t,int64_t>> opened;  // messages the `opened` command marked: TDLib's answers say listened / viewed
  void start_stdin();

  void push(ClientId c, RequestId r, td_api::object_ptr<td_api::Object> o) {
    std::lock_guard<std::mutex> l(m);
    q.push_back({c, r, std::move(o)});
    cv.notify_one();
  }
  void auth(ClientId c, td_api::object_ptr<td_api::AuthorizationState> s) {
    push(c, 0, make_object<td_api::updateAuthorizationState>(std::move(s)));
  }
  void conn(ClientId c, td_api::object_ptr<td_api::ConnectionState> s) {
    push(c, 0, make_object<td_api::updateConnectionState>(std::move(s)));
  }
};

ClientManager::ClientManager() : impl_(std::make_unique<Impl>()) { if (getenv("FAKE_STDIN")) impl_->start_stdin(); }
ClientManager::~ClientManager() = default;
ClientManager::ClientId ClientManager::create_client_id() { impl_->loads_main = impl_->loads_archive = 0; return ++impl_->next; }
// The synchronous requests: parseMarkdown gives the text back as it is, with the entities it was given (the real one also turns
// **bold** and the like into entities; the fake has no markup). Anything else gets no answer, as setLogVerbosityLevel here.
td_api::object_ptr<td_api::Object> ClientManager::execute(td_api::object_ptr<td_api::Function> &&f) {
  if (f && f->get_id() == td_api::parseMarkdown::ID) return std::move(static_cast<td_api::parseMarkdown &>(*f).text_);
  return nullptr;
}

// FAKE_HOLD=1: nothing is delivered to the engine until the stdin command `go` (the harness connects its client first, so that the
// start-up's events reach it in the same order every run).
static std::atomic<bool> hold{getenv("FAKE_HOLD") != nullptr};

ClientManager::Response ClientManager::receive(double timeout) {
  auto &I = *impl_;
  std::unique_lock<std::mutex> l(I.m);
  if (hold) {
    I.cv.wait_for(l, std::chrono::milliseconds(static_cast<int>(std::min(timeout, 0.5) * 1000)), [&] { return !hold.load(); });
    if (hold) return {0, 0, nullptr};
  }
  I.cv.wait_for(l, std::chrono::milliseconds(static_cast<int>(std::min(timeout, 0.5) * 1000)),
                [&] { return !I.q.empty(); });
  if (I.q.empty()) return {0, 0, nullptr};
  Response r = std::move(I.q.front());
  I.q.pop_front();
  return r;
}

void ClientManager::send(ClientId c, RequestId r, td_api::object_ptr<td_api::Function> &&f) {
  auto &I = *impl_;
  // Every request the engine sends, as td_api prints it; setTdlibParameters without its key and hash (they differ per run).
  if (f->get_id() == td_api::setTdlibParameters::ID) {
    auto &p = static_cast<td_api::setTdlibParameters &>(*f);
    trace_line("setTdlibParameters use_test_dc=" + std::to_string(p.use_test_dc_) + " database_directory=" + p.database_directory_ +
               " files_directory=" + p.files_directory_ + " use_message_database=" + std::to_string(p.use_message_database_) +
               " use_file_database=" + std::to_string(p.use_file_database_) + " use_chat_info_database=" + std::to_string(p.use_chat_info_database_) +
               " api_id=" + std::to_string(p.api_id_) + " system_language_code=" + p.system_language_code_ + " device_model=" + p.device_model_ +
               " system_version=" + p.system_version_ + " application_version=" + p.application_version_, false);
  } else {
    trace_line(request_line(*f), false);
  }
  auto ok = [&] { I.push(c, r, make_object<td_api::ok>()); };
  auto err = [&](int code, const char *m) { I.push(c, r, make_object<td_api::error>(code, m)); };
  auto group = [&] {
    fake::Ctx ctx;
    ctx.reply = [ip = &I, c, r](object_ptr<Object> o) { ip->push(c, r, std::move(o)); };
    ctx.update = [ip = &I, c](object_ptr<Object> o) { ip->push(c, 0, std::move(o)); };
    if (!fake::dispatch_request(*f, ctx)) err(400, "fake: unsupported request");
  };
  // These are the groups' to see first (a group answers only what is its own, false passes the request on to the cases below).
  if (group_first(f->get_id())) {
    fake::Ctx ctx;
    ctx.reply = [ip = &I, c, r](object_ptr<Object> o) { ip->push(c, r, std::move(o)); };
    ctx.update = [ip = &I, c](object_ptr<Object> o) { ip->push(c, 0, std::move(o)); };
    if (fake::dispatch_request(*f, ctx)) return;
  }
  switch (f->get_id()) {
    case td_api::getOption::ID:
      if (static_cast<td_api::getOption &>(*f).name_ != "version") return group();  // any other option is a group's
      I.auth(c, make_object<td_api::authorizationStateWaitTdlibParameters>());
      I.conn(c, make_object<td_api::connectionStateWaitingForNetwork>());
      I.push(c, r, make_object<td_api::optionValueString>("fake"));
      break;
    case td_api::setTdlibParameters::ID: {
      auto &p = static_cast<td_api::setTdlibParameters &>(*f);
      fprintf(stderr, "FAKE setTdlibParameters db=%s files=%s api_id=%d\n", p.database_directory_.c_str(),
              p.files_directory_.c_str(), p.api_id_);
      ok();
      I.conn(c, make_object<td_api::connectionStateConnecting>());
      I.conn(c, make_object<td_api::connectionStateReady>());
      if (getenv("FAKE_READY")) I.auth(c, make_object<td_api::authorizationStateReady>());
      else I.auth(c, make_object<td_api::authorizationStateWaitPhoneNumber>());
      break;
    }
    case td_api::requestQrCodeAuthentication::ID:
      ok();
      I.auth(c, make_object<td_api::authorizationStateWaitOtherDeviceConfirmation>("tg://login?token=abc"));
      break;
    case td_api::setAuthenticationPhoneNumber::ID: {
      auto &p = static_cast<td_api::setAuthenticationPhoneNumber &>(*f);
      fprintf(stderr, "FAKE phone=%s\n", p.phone_number_.c_str());
      if (p.phone_number_ == "0") return err(400, "PHONE_NUMBER_INVALID");
      ok();
      I.auth(c, make_object<td_api::authorizationStateWaitCode>(make_object<td_api::authenticationCodeInfo>(
                    p.phone_number_, make_object<td_api::authenticationCodeTypeSms>(5), nullptr, 60)));
      break;
    }
    case td_api::checkAuthenticationCode::ID: {
      auto &p = static_cast<td_api::checkAuthenticationCode &>(*f);
      if (p.code_ == "12345") {
        ok();
        I.auth(c, make_object<td_api::authorizationStateReady>());
      } else if (p.code_ == "99999") {
        ok();
        I.auth(c, make_object<td_api::authorizationStateWaitPassword>("pet", false, false, ""));
      } else {
        err(400, "PHONE_CODE_INVALID");
      }
      break;
    }
    case td_api::checkAuthenticationPassword::ID: {
      auto &p = static_cast<td_api::checkAuthenticationPassword &>(*f);
      if (p.password_ == "pw") {
        ok();
        I.auth(c, make_object<td_api::authorizationStateReady>());
      } else {
        err(400, "PASSWORD_HASH_INVALID");
      }
      break;
    }
    case td_api::getMe::ID: {
      auto u = make_object<td_api::user>();
      u->id_ = 123456789012345LL;
      u->first_name_ = "Ann";
      u->last_name_ = "B";
      I.push(c, r, std::move(u));
      break;
    }
    case td_api::setOption::ID: {
      auto &p = static_cast<td_api::setOption &>(*f);
      fprintf(stderr, "FAKE setOption %s=%d\n", p.name_.c_str(), p.value_ && p.value_->get_id() == optionValueBoolean::ID ? (int)static_cast<optionValueBoolean &>(*p.value_).value_ : p.value_ && p.value_->get_id() == optionValueInteger::ID ? (int)static_cast<optionValueInteger &>(*p.value_).value_ : -1);
      ok();
      break;
    }
    case td_api::logOut::ID:
      ok();
      I.auth(c, make_object<td_api::authorizationStateLoggingOut>());
      I.auth(c, make_object<td_api::authorizationStateClosing>());
      I.auth(c, make_object<td_api::authorizationStateClosed>());
      break;
    case td_api::close::ID:
      ok();
      if (getenv("FAKE_NO_CLOSE")) break;
      I.auth(c, make_object<td_api::authorizationStateClosing>());
      I.auth(c, make_object<td_api::authorizationStateClosed>());
      break;
    case td_api::loadChats::ID: {
      auto &p = static_cast<td_api::loadChats &>(*f);
      bool main = p.chat_list_->get_id() == td_api::chatListMain::ID;
      fprintf(stderr, "FAKE loadChats %s %d\n", main ? "main" : "archive", p.limit_);
      int &n = main ? I.loads_main : I.loads_archive;
      ++n;
      if (p.limit_ == 20) {  // the second start: the same chats come again, identical
        for (auto &u : scenario_updates()) I.push(c, 0, std::move(u));
        I.push(c, 0, make_object<updateScopeNotificationSettings>(make_object<notificationSettingsScopeChannelChats>(), [] { auto x = make_object<scopeNotificationSettings>(); x->mute_for_ = 400 * 86400; return x; }()));
        auto v = scenario();
        for (auto &s : v) if (s.main) I.push(c, 0, make_object<updateNewChat>(make_chat(s)));
        ok();
        break;
      }
      if (n == 1) {
        if (main) {
          for (auto &u : scenario_updates()) I.push(c, 0, std::move(u));
          I.push(c, 0, make_object<updateScopeNotificationSettings>(make_object<notificationSettingsScopeChannelChats>(), [] { auto x = make_object<scopeNotificationSettings>(); x->mute_for_ = 400 * 86400; return x; }()));
        }
        auto v = scenario();
        for (auto &s : v) if (s.main == main) I.push(c, 0, make_object<updateNewChat>(make_chat(s)));
        ok();
      } else {
        err(404, "Not Found");
      }
      break;
    }
    case td_api::downloadFile::ID: {
      auto &p = static_cast<td_api::downloadFile &>(*f);
      fprintf(stderr, "FAKE downloadFile %d\n", p.file_id_);
      if (p.synchronous_) {
        fprintf(stderr, "FAKE downloadFile %d priority=%d offset=%lld limit=%lld sync=1\n", p.file_id_, p.priority_, (long long)p.offset_, (long long)p.limit_);
        Impl *ip = &I; int fid = p.file_id_;
        std::thread([ip, c, r, fid] {
          std::this_thread::sleep_for(std::chrono::milliseconds(getenv("FAKE_DL_DELAY") ? atoi(getenv("FAKE_DL_DELAY")) : 200));
          if (fid == 999) { ip->push(c, r, make_object<error>(400, "Download failed")); return; }
          if (fid != 998) { std::lock_guard<std::mutex> l(dmu); downloaded.insert(fid); }
          ip->push(c, r, mkfile(fid, 100, false, ""));
        }).detach();
        break;
      }
      auto mk = [&](bool done) { return make_object<file>(p.file_id_, 100, 100, make_object<localFile>(done ? "/files/photo" + std::to_string(p.file_id_) + ".jpg" : "", true, false, !done, done, 0, 0, 0), nullptr); };
      I.push(c, r, mk(false));
      { std::lock_guard<std::mutex> l(dmu); downloaded.insert(p.file_id_); }
      I.push(c, 0, make_object<updateFile>(mk(true)));
      break;
    }
    case td_api::getChat::ID:
    case td_api::createPrivateChat::ID: {  // asked for a positive id; the scenario's ids all are
      const int64_t chat_id = f->get_id() == td_api::getChat::ID ? static_cast<td_api::getChat &>(*f).chat_id_ : static_cast<td_api::createPrivateChat &>(*f).user_id_;
      fprintf(stderr, "FAKE getChat %lld\n", (long long)chat_id);
      auto v = scenario();
      for (auto &sp : v) if (sp.id == chat_id) { I.push(c, r, make_chat(sp)); return; }
      err(400, "Chat not found");
      break;
    }
    case td_api::openChat::ID:
      fprintf(stderr, "FAKE openChat %lld\n", (long long)static_cast<td_api::openChat &>(*f).chat_id_);
      I.history_calls = 0;
      ok();
      break;
    case td_api::closeChat::ID:
      fprintf(stderr, "FAKE closeChat %lld\n", (long long)static_cast<td_api::closeChat &>(*f).chat_id_);
      ok();
      break;
    case td_api::getChatHistory::ID: {
      auto &p = static_cast<td_api::getChatHistory &>(*f);
      if (p.from_message_id_ == 0) I.history_calls = 0;
      static const int chunks[] = {1, 20, 30};
      int chunk = p.from_message_id_ == 0 || I.history_calls > 0 || getenv("FAKE_CHUNKS") ? (I.history_calls < 3 ? chunks[I.history_calls] : 100) : 100;
      if (getenv("FAKE_CHUNKS") == nullptr && I.history_calls == 0 && p.from_message_id_ != 0) chunk = 100;
      I.history_calls++;
      fprintf(stderr, "FAKE getChatHistory chat=%lld from=%lld offset=%d limit=%d\n", (long long)p.chat_id_, (long long)p.from_message_id_, p.offset_, p.limit_);
      std::vector<object_ptr<message>> out;
      if (p.chat_id_ == 2 && p.offset_ < 0) {
        // As TDLib's get_history with a negative offset (the history is 10..1000, all "loaded"): limit == -offset is
        // raised by one and its oldest message dropped again, so the answer is the k messages above from, newest
        // first; near the end from itself and one older one can come back. from >= the newest is TDLib's
        // CHECK(!have_a_gap) abort (when the message is not loaded; here always).
        if (p.from_message_id_ == 777) return err(400, "Message not found");   // a TDLib error for the drive
        const int k = -p.offset_, last = getenv("FAKE_LAST2") ? atoi(getenv("FAKE_LAST2")) : 1000;
        if (p.from_message_id_ >= last) { fprintf(stderr, "FAKE ABORT: negative offset with from=%lld >= last=%d\n", (long long)p.from_message_id_, last); fflush(stderr); abort(); }
        const bool bumped = p.limit_ == k;
        int lim = bumped ? p.limit_ + 1 : p.limit_;
        const int n = 100, count = std::max<int>(0, std::min<int>(n, (p.from_message_id_ - 1) / 10));  // ids below from
        if (count + k > n - 1) lim = n - 1 - count + 2;
        const int s = std::min(count + k, n - 1);
        std::vector<int> ids;
        for (int i = s; i >= 0 && (int)ids.size() < lim; --i) ids.push_back((i + 1) * 10);
        if (bumped && (int)ids.size() == lim) ids.pop_back();
        const int cap = getenv("FAKE_NEWER_CHUNK") ? atoi(getenv("FAKE_NEWER_CHUNK")) : 100;  // a short answer: the part nearest from
        if ((int)ids.size() > cap) ids.erase(ids.begin(), ids.end() - cap);
        for (int id : ids) { auto m2 = msg(id, 12, false, 100 + id, txt("m" + std::to_string(id))); m2->chat_id_ = 2; out.push_back(std::move(m2)); }
      } else if (p.chat_id_ == 2) {
        for (int id = 1000; id >= 10 && (int)out.size() < std::min(p.limit_, chunk); id -= 10) {
          if (p.from_message_id_ != 0 && id >= p.from_message_id_) continue;   // as on the phone: from itself is not returned
          auto m2 = msg(id, 12, false, 100 + id, txt("m" + std::to_string(id)));
          m2->chat_id_ = 2;
          out.push_back(std::move(m2));
        }
      }
      I.push(c, r, make_object<messages>((int)out.size(), std::move(out)));
      break;
    }
    case td_api::getMessage::ID: {
      auto &p = static_cast<td_api::getMessage &>(*f);
      fprintf(stderr, "FAKE getMessage %lld %lld\n", (long long)p.chat_id_, (long long)p.message_id_);
      if (p.chat_id_ == 999 || p.message_id_ == 424242) return err(404, "Message not found");
      {
        std::lock_guard<std::mutex> l(I.m);
        auto st = I.store.find({p.chat_id_, p.message_id_});
        if (st != I.store.end()) {
          bool o2 = st->second.out;
          auto m2 = msg(p.message_id_, st->second.sender, o2, 6000, build_content(st->second.kind, st->second.rest, o2));
          if (I.opened.count({p.chat_id_, p.message_id_}) && m2->content_->get_id() == messageVoiceNote::ID) static_cast<messageVoiceNote &>(*m2->content_).is_listened_ = true;
          m2->chat_id_ = p.chat_id_; if (st->second.edited) m2->edit_date_ = 7000;
          I.q.push_back({c, r, std::move(m2)}); I.cv.notify_one();
          break;
        }
      }
      std::string t = "m" + std::to_string(p.message_id_);
      { std::lock_guard<std::mutex> l(I.m); auto it = I.edits.find({p.chat_id_, p.message_id_}); if (it != I.edits.end()) t = it->second; }
      auto m2 = msg(p.message_id_, 12, false, 100, txt(t));
      m2->chat_id_ = p.chat_id_; m2->edit_date_ = 7000;
      I.push(c, r, std::move(m2));
      break;
    }
    case td_api::viewMessages::ID: {
      auto &p = static_cast<td_api::viewMessages &>(*f);
      fprintf(stderr, "FAKE viewMessages chat=%lld ids=%zu first=%lld force=%d\n", (long long)p.chat_id_, p.message_ids_.size(), p.message_ids_.empty() ? 0LL : (long long)p.message_ids_[0], (int)p.force_read_);
      ok();
      break;
    }
    case td_api::sendChatAction::ID: {
      auto &p = static_cast<td_api::sendChatAction &>(*f);
      fprintf(stderr, "FAKE sendChatAction chat=%lld %s\n", (long long)p.chat_id_, p.action_->get_id() == chatActionTyping::ID ? "typing" : "cancel");
      ok();
      break;
    }
    case td_api::toggleChatIsPinned::ID: {
      auto &p = static_cast<td_api::toggleChatIsPinned &>(*f);
      fprintf(stderr, "FAKE toggleChatIsPinned chat=%lld %d\n", (long long)p.chat_id_, (int)p.is_pinned_);
      ok();
      break;
    }
    case td_api::addChatToList::ID: {
      auto &p = static_cast<td_api::addChatToList &>(*f);
      fprintf(stderr, "FAKE addChatToList chat=%lld %s\n", (long long)p.chat_id_, p.chat_list_->get_id() == chatListArchive::ID ? "archive" : "main");
      ok();
      break;
    }
    case td_api::toggleChatIsMarkedAsUnread::ID: {
      auto &p = static_cast<td_api::toggleChatIsMarkedAsUnread &>(*f);
      fprintf(stderr, "FAKE toggleChatIsMarkedAsUnread chat=%lld %d\n", (long long)p.chat_id_, (int)p.is_marked_as_unread_);
      if (p.chat_id_ == 4) return err(400, "CHAT_UNREAD_FAILED");
      ok();
      break;
    }
    case td_api::setChatNotificationSettings::ID: {
      auto &p = static_cast<td_api::setChatNotificationSettings &>(*f);
      fprintf(stderr, "FAKE setChatNotificationSettings chat=%lld use_default=%d mute_for=%d show_preview=%d\n", (long long)p.chat_id_, (int)p.notification_settings_->use_default_mute_for_, p.notification_settings_->mute_for_, (int)p.notification_settings_->show_preview_);
      ok();
      break;
    }
    case td_api::sendMessage::ID: {
      auto &p = static_cast<td_api::sendMessage &>(*f);
      int64_t reply = 0;
      if (p.reply_to_ && p.reply_to_->get_id() == inputMessageReplyToMessage::ID) reply = static_cast<td_api::inputMessageReplyToMessage &>(*p.reply_to_).message_id_;
      if (p.input_message_content_->get_id() == inputMessageText::ID) {
        auto &in = static_cast<td_api::inputMessageText &>(*p.input_message_content_);
        std::string ents;
        for (auto &e : in.text_->entities_) { ents += std::to_string(e->offset_) + ":" + std::to_string(e->length_) + ":" + (e->type_->get_id() == textEntityTypeMentionName::ID ? std::to_string(static_cast<textEntityTypeMentionName &>(*e->type_).user_id_) : "?") + ","; }
        fprintf(stderr, "FAKE sendMessage chat=%lld text=%s reply=%lld clear_draft=%d entities=%s\n", (long long)p.chat_id_, in.text_->text_.c_str(), (long long)reply, (int)in.clear_draft_, ents.c_str());
      }
      auto mk = [&] { auto m2 = msg(7000, 99, true, 8000, sent_content(*p.input_message_content_)); m2->chat_id_ = p.chat_id_; m2->sending_state_ = make_object<messageSendingStatePending>(); if (reply) { auto rr = make_object<messageReplyToMessage>(); rr->chat_id_ = p.chat_id_; rr->message_id_ = reply; m2->reply_to_ = std::move(rr); } return m2; };
      { std::lock_guard<std::mutex> l(I.m); I.last_sent = mk(); }
      I.push(c, 0, make_object<updateNewMessage>(mk()));
      I.push(c, r, mk());
      break;
    }
    case td_api::setNetworkType::ID: {
      auto &p = static_cast<td_api::setNetworkType &>(*f);
      bool none = p.type_->get_id() == networkTypeNone::ID;
      fprintf(stderr, "FAKE setNetworkType %s\n", none ? "none" : p.type_->get_id() == networkTypeMobile::ID ? "mobile" : "wifi");
      ok();
      if (none) { I.conn(c, make_object<connectionStateWaitingForNetwork>()); break; }
      I.conn(c, make_object<connectionStateConnecting>());
      if (getenv("FAKE_NEVER_READY")) break;
      Impl *ip = &I;
      std::thread([ip, c] {
        auto ms = [](const char *name, int dflt) { return std::chrono::milliseconds(getenv(name) ? atoi(getenv(name)) : dflt); };
        std::this_thread::sleep_for(ms("FAKE_READY_DELAY", 200));
        ip->conn(c, make_object<connectionStateReady>());
        int tail = getenv("FAKE_TAIL") ? atoi(getenv("FAKE_TAIL")) : 2;
        for (int i = 0; i < tail; i++) {
          std::this_thread::sleep_for(ms("FAKE_TAIL_MS", 150));
          ip->push(c, 0, make_object<updateChatTitle>(1, "tail" + std::to_string(i)));
        }
      }).detach();
      break;
    }
    case td_api::deleteMessages::ID: {
      auto &p = static_cast<td_api::deleteMessages &>(*f);
      fprintf(stderr, "FAKE deleteMessages chat=%lld ids=%zu first=%lld revoke=%d\n", (long long)p.chat_id_, p.message_ids_.size(), (long long)p.message_ids_[0], (int)p.revoke_);
      if (p.chat_id_ == 4) return err(400, "MESSAGE_DELETE_FORBIDDEN");
      ok();
      I.push(c, 0, make_object<updateDeleteMessages>(p.chat_id_, std::vector<int64_t>(p.message_ids_), true, false));
      break;
    }
    case td_api::editMessageText::ID:
    case td_api::editMessageCaption::ID: {
      int64_t chatid, mid; std::string text; bool caption = f->get_id() == td_api::editMessageCaption::ID;
      if (caption) { auto &p = static_cast<td_api::editMessageCaption &>(*f); chatid = p.chat_id_; mid = p.message_id_; text = p.caption_->text_; }
      else { auto &p = static_cast<td_api::editMessageText &>(*f); chatid = p.chat_id_; mid = p.message_id_; text = static_cast<td_api::inputMessageText &>(*p.input_message_content_).text_->text_; }
      fprintf(stderr, "FAKE %s chat=%lld id=%lld text=%s\n", caption ? "editMessageCaption" : "editMessageText", (long long)chatid, (long long)mid, text.c_str());
      if (chatid == 4) return err(400, "MESSAGE_EDIT_FORBIDDEN");
      object_ptr<MessageContent> content = txt(text);
      {
        std::lock_guard<std::mutex> l(I.m);
        auto st = I.store.find({chatid, mid});
        if (st != I.store.end()) { st->second.rest = text; st->second.edited = true; bool o2 = false; content = build_content(st->second.kind, text, o2); }
        else I.edits[{chatid, mid}] = text;
      }
      I.push(c, r, msg(mid, 99, true, 6000, txt(text)));
      I.push(c, 0, make_object<updateMessageContent>(chatid, mid, std::move(content)));
      I.push(c, 0, make_object<updateMessageEdited>(chatid, mid, 7000, nullptr));
      break;
    }
    default:
      group();
  }
}

void ClientManager::Impl::start_stdin() {
  std::thread([this] {
    std::string line;
    while (std::getline(std::cin, line)) {
      std::istringstream in(line);
      std::string cmd; in >> cmd;
      ClientId c = next;
      if (cmd == "go") {
        std::lock_guard<std::mutex> l(m);
        hold = false;
        cv.notify_all();
      } else if (cmd == "replay") {
        for (auto &u : scenario_updates()) push(c, 0, std::move(u));
        auto v = scenario();
        for (auto &s : v) if (s.main) push(c, 0, make_object<updateNewChat>(make_chat(s)));
      } else if (cmd == "remove") {
        int64_t id; in >> id;
        push(c, 0, make_object<updateChatRemovedFromList>(id, make_object<chatListMain>()));
        push(c, 0, make_object<updateChatRemovedFromList>(id, make_object<chatListArchive>()));
      } else if (cmd == "burst") {
        int n; in >> n;
        for (int i = 0; i < n; i++) push(c, 0, make_object<updateChatTitle>(i % 3 + 1, "t" + std::to_string(i)));
      } else if (cmd == "many") {  // N new private chats in the main list
        int n; in >> n;
        for (int i = 0; i < n; i++) {
          ChatSpec s{1000 + i, 0, "C" + std::to_string(i), true, false, false, 0, false, true, 0, 0, msg(1, 11, false, 100 + i, txt("m")), 0};
          push(c, 0, make_object<updateNewChat>(make_chat(s)));
        }
      } else if (cmd == "readout") {
        int64_t id, m; in >> id >> m;
        push(c, 0, make_object<updateChatReadOutbox>(id, m));
      } else if (cmd == "readin") {  // readin <chat> <message> <unread>
        int64_t id, m; int unread; in >> id >> m >> unread;
        push(c, 0, make_object<updateChatReadInbox>(id, m, unread));
      } else if (cmd == "scope") {
        int s, mute; in >> s >> mute;
        object_ptr<NotificationSettingsScope> sc;
        if (s == 0) sc = make_object<notificationSettingsScopePrivateChats>(); else if (s == 1) sc = make_object<notificationSettingsScopeGroupChats>(); else sc = make_object<notificationSettingsScopeChannelChats>();
        auto x = make_object<scopeNotificationSettings>(); x->mute_for_ = mute;
        push(c, 0, make_object<updateScopeNotificationSettings>(std::move(sc), std::move(x)));
      } else if (cmd == "lastmsg") {  // lastmsg <chat> <kind> : a last message of a kind, from user 12 (incoming) 
        int64_t id; std::string kind; in >> id >> kind;
        std::string rest; std::getline(in, rest); if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
        for (size_t i = 0; i + 1 < rest.size(); i++) if (rest[i] == '\\' && (rest[i+1] == 'n' || rest[i+1] == 't')) { rest.replace(i, 2, rest[i+1] == 'n' ? "\n" : "\t"); }
        bool out = false;
        object_ptr<MessageContent> ct = build_content(kind, rest, out);
        auto m = msg(100, 12, out, 5000, std::move(ct));
        m->chat_id_ = id;
        std::vector<object_ptr<chatPosition>> pos;
        pos.push_back(make_object<chatPosition>(make_object<chatListMain>(), 1, false, nullptr));
        push(c, 0, make_object<updateChatLastMessage>(id, std::move(m), std::move(pos)));
      } else if (cmd == "newmsg") {  // newmsg <chat> <id> <sender> <out> <replyto> <kind> [rest]
        int64_t chatid, id, sender, reply; int out; std::string kind;
        in >> chatid >> id >> sender >> out >> reply >> kind;
        std::string rest; std::getline(in, rest); if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
        bool o2 = out != 0;
        bool fwd = kind.rfind("fwd:", 0) == 0; if (fwd) kind = kind.substr(4);
        bool from = kind.rfind("fwdfrom:", 0) == 0; if (from) kind = kind.substr(8);
        { std::lock_guard<std::mutex> l(m); store[{chatid, id}] = {sender, out != 0, kind, rest, false}; }
        auto ct = build_content(kind, rest, o2);
        auto m = msg(id, sender, o2, 6000, std::move(ct));
        m->chat_id_ = chatid;
        if (fwd || from) m->forward_info_ = make_object<messageForwardInfo>();
        if (from) m->forward_info_->origin_ = make_object<messageOriginHiddenUser>("Zo\xc3\xab \"Z\"");
        if (reply) { auto r = make_object<messageReplyToMessage>(); r->chat_id_ = chatid; r->message_id_ = reply; m->reply_to_ = std::move(r); }
        push(c, 0, make_object<updateNewMessage>(std::move(m)));
      } else if (cmd == "delete") {  // delete <chat> <permanent> <ids...>
        int64_t chatid; int perm; in >> chatid >> perm; std::vector<int64_t> ids; int64_t x; while (in >> x) ids.push_back(x);
        push(c, 0, make_object<updateDeleteMessages>(chatid, std::move(ids), perm != 0, perm == 0));
      } else if (cmd == "opened") {
        int64_t chatid, id; in >> chatid >> id;
        { std::lock_guard<std::mutex> l(m); opened.insert({chatid, id}); }
        push(c, 0, make_object<updateMessageContentOpened>(chatid, id));
      } else if (cmd == "edit") {  // edit <chat> <id> <text>: the stored text changes; both updates come
        int64_t chatid, id; in >> chatid >> id; std::string t; std::getline(in, t); if (!t.empty() && t[0] == ' ') t.erase(0, 1);
        { std::lock_guard<std::mutex> l(m); edits[{chatid, id}] = t; auto st = store.find({chatid, id}); if (st != store.end()) { st->second.rest = t; st->second.edited = true; st->second.kind = "text"; } }
        push(c, 0, make_object<updateMessageContent>(chatid, id, txt(t)));
        push(c, 0, make_object<updateMessageEdited>(chatid, id, 7000, nullptr));
      } else if (cmd == "sendok" || cmd == "sendfail") {  // the pending message 7000 of the last msg.send
        object_ptr<message> m2;
        { std::lock_guard<std::mutex> l(m); m2 = std::move(last_sent); }
        if (!m2) continue;
        int64_t old = m2->id_;
        // A failed message gets a new id too (TDLib's fail_send_message).
        m2->id_ = old + 1;
        m2->sending_state_ = nullptr;
        if (cmd == "sendfail") { m2->sending_state_ = make_object<messageSendingStateFailed>(); }
        if (cmd == "sendok") push(c, 0, make_object<updateMessageSendSucceeded>(std::move(m2), old));
        else push(c, 0, make_object<updateMessageSendFailed>(std::move(m2), old, make_object<error>(400, "boom")));
      } else if (cmd == "nolast") {
        int64_t chatid; in >> chatid;
        push(c, 0, make_object<updateChatLastMessage>(chatid, nullptr, std::vector<object_ptr<chatPosition>>()));
      } else if (cmd == "burstmsgs") {
        int64_t chatid; int n; in >> chatid >> n;
        for (int i = 0; i < n; i++) { auto m2 = msg(10000 + i, 12, false, 9000 + i, txt("b" + std::to_string(i))); m2->chat_id_ = chatid; push(c, 0, make_object<updateNewMessage>(std::move(m2))); }
      } else if (cmd == "ownstatus" || cmd == "otherstatus") {
        int64_t uid = 123456789012345LL; std::string what; int secs = 600;
        if (cmd == "otherstatus") in >> uid;
        in >> what; if (what == "online") in >> secs;
        object_ptr<UserStatus> st;
        if (what == "online") { auto o = make_object<userStatusOnline>(); o->expires_ = (int)time(nullptr) + secs; st = std::move(o); }
        else st = make_object<userStatusOffline>(1000);
        push(c, 0, make_object<updateUserStatus>(uid, std::move(st)));
      } else if (cmd == "download") {
        int fid; in >> fid; { std::lock_guard<std::mutex> l(dmu); downloaded.insert(fid); }
      } else if (cmd == "notif" || cmd == "notifother") {  // notif <chat> <type> <total> <sound> <silent> <date> <show_preview> <kind> [rest]
        int64_t chatid; char t; int total, silent, date, show; int64_t sound; std::string kind;
        in >> chatid >> t >> total >> sound >> silent >> date >> show >> kind;
        std::string rest; std::getline(in, rest); if (!rest.empty() && rest[0] == ' ') rest.erase(0, 1);
        auto u = make_object<updateNotificationGroup>();
        u->notification_group_id_ = 7; u->type_ = gtype(t); u->chat_id_ = chatid; u->notification_settings_chat_id_ = chatid;
        u->notification_sound_id_ = sound; u->total_count_ = total;
        u->added_notifications_.push_back(mknotif(chatid, date, silent != 0, show != 0, kind, rest, cmd == "notifother"));
        push(c, 0, std::move(u));
      } else if (cmd == "notifclear") {  // notifclear <chat> <type> [total]
        int64_t chatid; char t; int total = 0; in >> chatid >> t >> total;
        auto u = make_object<updateNotificationGroup>();
        u->notification_group_id_ = 7; u->type_ = gtype(t); u->chat_id_ = chatid; u->notification_settings_chat_id_ = chatid; u->total_count_ = total;
        u->removed_notification_ids_ = {101};
        push(c, 0, std::move(u));
      } else if (cmd == "active") {  // active chat:type:total:date ...
        auto u = make_object<updateActiveNotifications>();
        std::string spec;
        while (in >> spec) {
          int64_t chatid; char t; int total, date;
          sscanf(spec.c_str(), "%lld:%c:%d:%d", (long long *)&chatid, &t, &total, &date);
          auto g = make_object<notificationGroup>(); g->id_ = 8; g->type_ = gtype(t); g->chat_id_ = chatid; g->total_count_ = total;
          if (t == 'm' || t == 'n') g->notifications_.push_back(mknotif(chatid, date, false, true, "text", "act", false));
          u->groups_.push_back(std::move(g));
        }
        push(c, 0, std::move(u));
      } else if (cmd == "action") {  // called from this thread: only when the engine is idle
        std::string a; int64_t chatid; in >> a >> chatid;
        notifier_action(a, chatid);
      } else if (cmd == "network") {  // network <available> <wifi>: from this thread, when the engine is idle
        int a, w; in >> a >> w; mode_network(a != 0, w != 0);
      } else if (cmd == "screen") {  // screen <on>: from this thread, when the engine is idle
        int on; in >> on; mode_screen(on != 0);
      } else if (cmd == "invoke") {  // invoke <action> <uri> <data>; "-" for none
        std::string a, u, d; in >> a >> u >> d; if (u == "-") u.clear(); if (d == "-") d.clear();
        hub_invoked(a, "application/vnd.zsavajji.tengram.chat", u, d);
      } else if (cmd == "idtest") {
        int64_t chatid; in >> chatid; std::string id = hub_item_id(chatid); int64_t back = 0;
        bool ok = hub_chat_from("x " + id + " y", back);
        fprintf(stderr, "FAKE id %lld %s -> %d %lld\n", (long long)chatid, id.c_str(), (int)ok, (long long)back);
      } else if (cmd == "chataction") {  // chataction <chat> <sender> typing|voice|cancel|upload
        int64_t chatid, sender; std::string what; in >> chatid >> sender >> what;
        auto u = make_object<updateChatAction>(); u->chat_id_ = chatid; u->sender_id_ = make_object<messageSenderUser>(sender);
        if (what == "typing") u->action_ = make_object<chatActionTyping>();
        else if (what == "voice") u->action_ = make_object<chatActionRecordingVoiceNote>();
        else if (what == "cancel") u->action_ = make_object<chatActionCancel>();
        else u->action_ = make_object<chatActionUploadingVideo>();
        push(c, 0, std::move(u));
      } else if (cmd == "chatnew") {  // chatnew <id> <type 0 private|1 group> <title>: a chat in the main list
        int64_t chatid; int type; std::string title; in >> chatid >> type >> title;
        { std::lock_guard<std::mutex> l(injmu); injected.emplace_back(chatid, type, title); }
        ChatSpec sp{chatid, type, title, true, false, false, 0, false, true, 0, 0, nullptr, 0};
        push(c, 0, make_object<updateNewChat>(make_chat(sp)));
      } else if (cmd == "userupd") {  // userupd <id> online <secs> | offline <was> | bot | none
        int64_t uid; std::string what; in >> uid >> what;
        auto u = make_object<user>(); u->id_ = uid; u->first_name_ = "U" + std::to_string(uid);
        if (what == "online") { int secs; in >> secs; auto o = make_object<userStatusOnline>(); o->expires_ = (int)time(nullptr) + secs; u->status_ = std::move(o); }
        else if (what == "offline") { int was; in >> was; auto o = make_object<userStatusOffline>(); o->was_online_ = was; u->status_ = std::move(o); }
        if (what == "bot") u->type_ = make_object<userTypeBot>(); else u->type_ = make_object<userTypeRegular>();
        push(c, 0, make_object<updateUser>(std::move(u)));
      } else if (cmd == "fix") {  // fix <lat> <lon> [accuracy [heading]]: the phone's GPS gives a position
        double lat, lon, acc = 0, head = 0; in >> lat >> lon;
        bool has_acc = static_cast<bool>(in >> acc), has_head = static_cast<bool>(in >> head);
        fake_geo_fix(lat, lon, acc, head, has_acc, has_head);
      } else if (cmd == "geoerror") {  // geoerror <code> [message]: the geolocation service reports an error
        int code; in >> code; std::string text; std::getline(in, text); if (!text.empty() && text[0] == ' ') text.erase(0, 1);
        fake_geo_error(code, text);
      } else if (cmd == "quit") {
        break;
      } else {
        fake::Ctx ctx;
        ctx.reply = [](object_ptr<Object>) {};
        ctx.update = [this, c](object_ptr<Object> o) { push(c, 0, std::move(o)); };
        if (!fake::dispatch_command(cmd, in, ctx)) fprintf(stderr, "FAKE unknown command %s\n", cmd.c_str());
      }
    }
  }).detach();
}

}  // namespace td

namespace fake {
namespace {
std::vector<Group *> &groups() { static std::vector<Group *> g; return g; }
}
Group::Group(bool (*rq)(td_api::Function &, Ctx &), bool (*cm)(const std::string &, std::istringstream &, Ctx &), bool first) : request(rq), command(cm) { groups().insert(first ? groups().begin() : groups().end(), this); }
bool dispatch_request(td_api::Function &f, Ctx &ctx) {
  for (Group *g : groups()) if (g->request && g->request(f, ctx)) return true;
  return false;
}
bool dispatch_command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  for (Group *g : groups()) if (g->command && g->command(cmd, in, ctx)) return true;
  return false;
}
object_ptr<td_api::formattedText> text(const std::string &t) { return ::ft(t); }
object_ptr<td_api::file> file(int id, int64_t size, bool done, const std::string &path) { return ::mkfile(id, size, done, path); }
void mark_downloaded(int id) { std::lock_guard<std::mutex> l(::dmu); ::downloaded.insert(id); }
bool is_downloaded(int id) { std::lock_guard<std::mutex> l(::dmu); return ::downloaded.count(id) != 0; }
object_ptr<td_api::message> message(int64_t chat, int64_t id, int64_t sender, bool out, const std::string &kind, const std::string &rest) {
  bool o = out;
  auto m = ::msg(id, sender, out, 6000, ::build_content(kind, rest, o));
  m->chat_id_ = chat;
  return m;
}
void add_chat(int64_t id, int type, const std::string &title) {
  std::lock_guard<std::mutex> l(::injmu);
  ::injected.emplace_back(id, type, title);
}
object_ptr<td_api::chat> chat(int64_t id) {
  auto v = ::scenario();
  for (auto &sp : v) if (sp.id == id) return ::make_chat(sp);
  return nullptr;
}
}  // namespace fake

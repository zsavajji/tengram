// The fake TDLib's answers to the chat and message requests: what is sent and forwarded in the chats 5000 to 5999, a
// sandbox group of messages of every kind (5020: the `smsg` command makes them), a channel with its discussion group and a comment
// thread (5010, 5011), the search of a chat's messages, the reactions, the polls, the downloads of the sandbox's files and the upload
// progress. Chats 5098 and 5099 are the ones every request fails for.
#include "fake_a.h"

#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>
#include <sstream>

namespace {
using namespace fakea;
using fake::Ctx;
using namespace td_api;

constexpr int64_t kMe = 123456789012345LL;
constexpr size_t kChunk = 4;  // messages in one answer of getMessageThreadHistory
constexpr int64_t kSandbox = 5020, kChannel = 5010, kDiscussion = 5011, kRoot = 1100;

std::mutex mu;
std::condition_variable cv;
int next_sent = 9000, next_album = 9200, next_fwd = 9500, album_group = 777000;

struct Spec {
  std::string kind, text;
  bool out = false;
  int64_t sender = 12;
};
std::map<int64_t, Spec> sandbox;                                  // the sandbox's messages by id
std::map<int64_t, std::map<std::string, std::pair<int, bool>>> reactions;  // message -> emoji -> count, ours
std::map<int64_t, std::set<int>> chosen;                          // poll message -> our options
std::map<int, std::string> real;                                  // file -> its path, a file the drive made (destruct, once)
std::set<std::int32_t> uploading;                                 // files `upnew` made, until `upfile` completes them
Ctx held_download;                                                // the download of file 5797, answered by `dlrelease`
bool download_held = false;

object_ptr<file> sandbox_file(int id, int64_t size, bool done = false, const std::string &path = "") { return fake::file(id, size, done, path); }

object_ptr<thumbnail> thumb_of(object_ptr<ThumbnailFormat> format, int id) {
  return make_object<thumbnail>(std::move(format), 320, 240, sandbox_file(id, 700));
}

void add_size(photo &p, const char *type, int w, int h, int id, int64_t size, bool done = false, const std::string &path = "") {
  p.sizes_.push_back(make_object<photoSize>(type, sandbox_file(id, size, done, path), w, h, std::vector<int32_t>()));
}

object_ptr<MessageContent> sandbox_content(const Spec &s) {
  const std::string &k = s.kind;
  if (k == "expired") return make_object<messageExpiredPhoto>();
  if (k == "photo" || k == "photodl" || k == "destruct" || k == "once") {  // destruct and once: the text is the photo's path
    const bool timed = k == "destruct" || k == "once";
    auto c = make_object<messagePhoto>();
    c->caption_ = fake::text(timed ? "" : s.text);
    c->photo_ = make_object<photo>();
    if (k == "photodl") {
      add_size(*c->photo_, "x", 500, 420, 5761, 40000, true, "/files/p5761.jpg");
      add_size(*c->photo_, "y", 1280, 960, 5762, 120000, true, "/files/p5762.jpg");
    } else {
      if (k == "once") c->photo_->minithumbnail_ = make_object<minithumbnail>(40, 30, "tiny");
      const int base = k == "destruct" ? 5750 : k == "once" ? 5770 : 5700;
      if (timed) real[base + 2] = s.text;
      add_size(*c->photo_, "s", 90, 60, base, 900);
      add_size(*c->photo_, "x", 500, 420, base + 1, 40000);
      add_size(*c->photo_, "y", 1280, 960, base + 2, 120000, false, timed ? s.text : "");
    }
    return c;
  }
  if (k == "video") {
    auto c = make_object<messageVideo>();
    c->caption_ = fake::text(s.text);
    c->video_ = make_object<video>();
    c->video_->duration_ = 12;
    c->video_->width_ = 640;
    c->video_->height_ = 480;
    c->video_->video_ = sandbox_file(5711, 9000);
    c->video_->thumbnail_ = thumb_of(make_object<thumbnailFormatJpeg>(), 5712);
    return c;
  }
  if (k == "anim") {
    auto c = make_object<messageAnimation>();
    c->caption_ = fake::text(s.text);
    c->animation_ = make_object<animation>();
    c->animation_->duration_ = 3;
    c->animation_->animation_ = sandbox_file(5720, 700);
    c->animation_->thumbnail_ = thumb_of(make_object<thumbnailFormatPng>(), 5722);
    return c;
  }
  if (k == "doc" || k == "docfail" || k == "docshort" || k == "docslow") {
    auto c = make_object<messageDocument>();
    c->caption_ = fake::text(s.text);
    c->document_ = make_object<document>();
    c->document_->file_name_ = k == "doc" ? "notes.pdf" : "a" + k.substr(3) + ".bin";
    c->document_->document_ = sandbox_file(k == "doc" ? 5730 : k == "docfail" ? 5799 : k == "docshort" ? 5798 : 5797, 3000);
    return c;
  }
  if (k == "audio") {
    auto c = make_object<messageAudio>();
    c->caption_ = fake::text(s.text);
    c->audio_ = make_object<audio>();
    c->audio_->title_ = "Song";
    c->audio_->file_name_ = "song.mp3";
    c->audio_->audio_ = sandbox_file(5740, 3000000);
    return c;
  }
  if (k == "poll") {
    auto c = make_object<messagePoll>();
    c->poll_ = make_object<poll>();
    c->poll_->id_ = 5107;
    c->poll_->question_ = fake::text("Lunch?");
    c->poll_->allows_revoting_ = true;
    int i = 0;
    for (const char *o : {"Pizza", "Pasta", "Soup"}) {
      auto op = make_object<pollOption>();
      op->id_ = std::to_string(i);
      op->text_ = fake::text(o);
      op->is_chosen_ = false;
      c->poll_->options_.push_back(std::move(op));
      ++i;
    }
    return c;
  }
  auto c = make_object<messageText>();
  c->text_ = fake::text(s.text);
  return c;
}

object_ptr<message> sandbox_message(int64_t id) {
  auto it = sandbox.find(id);
  if (it == sandbox.end()) return nullptr;
  const Spec &s = it->second;
  auto m = fake::message(kSandbox, id, s.sender, s.out, "text", s.text);
  m->date_ = 2000 + static_cast<int32_t>(id);
  m->can_be_saved_ = true;
  m->content_ = sandbox_content(s);
  if (s.kind == "destruct") m->self_destruct_type_ = make_object<messageSelfDestructTypeTimer>(10);
  if (s.kind == "once") m->self_destruct_type_ = make_object<messageSelfDestructTypeImmediately>();
  if (s.kind == "poll") {
    auto &poll_content = static_cast<messagePoll &>(*m->content_);
    for (int i : chosen[id]) poll_content.poll_->options_[i]->is_chosen_ = true;
    poll_content.poll_->total_voter_count_ = chosen[id].empty() ? 0 : 1;
  }
  if (s.kind == "reply" || s.kind == "replyq" || s.kind == "replyerr") {  // a reply to a message of another chat
    auto r = make_object<messageReplyToMessage>();
    r->chat_id_ = 5021;
    r->message_id_ = 7;
    if (s.kind == "replyq") {
      r->quote_ = make_object<textQuote>(fake::text("quoted part"), std::vector<object_ptr<RichText>>(), 0, true);
      r->origin_ = make_object<messageOriginUser>(12);
    }
    m->reply_to_ = std::move(r);
  }
  auto rs = reactions.find(id);
  if (rs != reactions.end() && !rs->second.empty()) {
    auto info = make_object<messageInteractionInfo>();
    info->reactions_ = make_object<messageReactions>();
    info->reactions_->can_get_added_reactions_ = id == 101;  // only this message's reactors can be listed
    for (auto &kv : rs->second) {
      auto r = make_object<messageReaction>();
      auto type = make_object<reactionTypeEmoji>();
      type->emoji_ = kv.first;
      r->type_ = std::move(type);
      if (kv.first == "custom") r->type_ = make_object<reactionTypeCustomEmoji>();
      r->total_count_ = kv.second.first;
      r->is_chosen_ = kv.second.second;
      info->reactions_->reactions_.push_back(std::move(r));
    }
    m->interaction_info_ = std::move(info);
  }
  return m;
}

object_ptr<MessageTopic> clone_topic(const MessageTopic *t) {
  if (t && t->get_id() == messageTopicForum::ID) return make_object<messageTopicForum>(static_cast<const messageTopicForum &>(*t).forum_topic_id_);
  if (t && t->get_id() == messageTopicThread::ID) return make_object<messageTopicThread>(static_cast<const messageTopicThread &>(*t).message_thread_id_);
  return nullptr;
}

// The comment thread of the channel's post 50: root 1100 and comments 1101 to 1109 in the discussion group

std::vector<int64_t> comment_ids() {
  std::vector<int64_t> ids;
  for (int64_t id = kRoot + 1; id <= kRoot + 9; ++id) ids.push_back(id);
  return ids;
}

object_ptr<message> comment(int64_t id) {
  auto m = fake::message(kDiscussion, id, id % 2 ? 12 : 13, false, "text", id == kRoot ? "the post" : "comment " + std::to_string(id));
  m->date_ = 3000 + static_cast<int32_t>(id);
  m->topic_id_ = make_object<messageTopicThread>(kRoot);
  return m;
}

object_ptr<messageReplyInfo> reply_info(int count, int64_t last) {
  return make_object<messageReplyInfo>(count, std::vector<object_ptr<MessageSender>>(), 0, 0, last);
}

void answer_thread(const getMessageThread &p, Ctx &ctx) {
  if (p.chat_id_ == kChannel) {
    if (p.message_id_ == 50) {
      return ctx.reply(make_object<messageThreadInfo>(kDiscussion, kRoot, reply_info(9, kRoot + 9), 0, std::vector<object_ptr<message>>(), nullptr));
    }
    if (p.message_id_ == 52) return ctx.reply(make_object<messageThreadInfo>(kDiscussion, 1200, nullptr, 0, std::vector<object_ptr<message>>(), nullptr));
    return ctx.error(400, "Message thread not found");
  }
  if (p.chat_id_ != kDiscussion || (p.message_id_ != kRoot && p.message_id_ != 1200)) return ctx.error(400, "Message thread not found");
  std::vector<object_ptr<message>> v;
  if (p.message_id_ == kRoot) {
    v.push_back(comment(kRoot));
    auto post = fake::message(kChannel, 50, 12, false, "text", "the post");  // the channel's copy: not the group's
    v.push_back(std::move(post));
  }
  ctx.reply(make_object<messageThreadInfo>(kDiscussion, p.message_id_, reply_info(p.message_id_ == kRoot ? 9 : 0, p.message_id_ == kRoot ? kRoot + 9 : 0), 0,
                                          std::move(v), p.message_id_ == kRoot ? fakea::draft_of(kDiscussion, 0, kRoot) : nullptr));
}

void answer_thread_history(const getMessageThreadHistory &p, Ctx &ctx) {
  if (p.chat_id_ != kDiscussion || (p.message_id_ != kRoot && p.message_id_ != 1200)) return ctx.error(400, "Message thread not found");
  std::vector<object_ptr<message>> out;
  if (p.message_id_ == kRoot) {
    for (int64_t id : slice(comment_ids(), p.from_message_id_, p.offset_, p.limit_, kChunk)) out.push_back(comment(id));
  }
  const int n = static_cast<int>(out.size());
  ctx.reply(make_object<messages>(n, std::move(out)));
}


object_ptr<message> found_message(int64_t chat, int64_t id, const MessageTopic *topic) {
  if (chat == kSandbox) {
    if (auto m = sandbox_message(id)) return m;
  }
  const int forum_topic = topic && topic->get_id() == messageTopicForum::ID ? static_cast<const messageTopicForum &>(*topic).forum_topic_id_ : 0;
  return topic_message(chat, id, forum_topic, 12, false, "found " + std::to_string(id));
}

void answer_search(const searchChatMessages &p, Ctx &ctx) {
  if (p.chat_id_ == 5099) return ctx.error(400, "CHAT_NOT_FOUND");
  const int topic = p.topic_id_ && p.topic_id_->get_id() == messageTopicForum::ID ? static_cast<const messageTopicForum &>(*p.topic_id_).forum_topic_id_ : 0;
  std::vector<int64_t> ids;
  int64_t next = 0;
  const int kind = p.filter_ ? p.filter_->get_id() : 0;
  if (kind == searchMessagesFilterPinned::ID) {
    if (p.chat_id_ == kSandbox) {  // two to a page, the second page starting with the first one's last message
      if (p.from_message_id_ == 0) {
        ids = {107, 105};
        next = 105;
      } else {
        ids = {105, 101};
      }
    } else if (p.chat_id_ == 5000 && topic == 2) {
      ids = {2060};
    }
  } else if (kind == searchMessagesFilterUnreadMention::ID) {
    if (p.chat_id_ == kSandbox) ids = {103, 101};
    if (p.chat_id_ == 5000 && topic == 2) ids = {2060, 2050};
  } else if (kind == searchMessagesFilterUnreadReaction::ID) {
    if (p.chat_id_ == kSandbox) ids = {106, 102};
    if (p.chat_id_ == 5000 && topic == 2) ids = {2040};
  } else if (p.query_ == "page") {  // a search that never ends
    const int64_t from = p.from_message_id_ ? p.from_message_id_ : 301;
    ids = {from - 1, from - 2};
    next = from - 2;
  } else if (p.query_ == "sand" && p.chat_id_ == kSandbox) {
    ids = {101};
  } else if (p.query_ == "topic" && topic) {
    ids = {topic * 1000 + 30};
  } else if (p.query_ == "thread") {
    ids = {kRoot + 4};
  }
  std::vector<object_ptr<message>> out;
  for (int64_t id : ids) {
    auto m = found_message(p.chat_id_, id, p.topic_id_.get());
    m->contains_unread_mention_ = kind == searchMessagesFilterUnreadMention::ID;
    out.push_back(std::move(m));
  }
  const int n = static_cast<int>(out.size());
  ctx.reply(make_object<foundChatMessages>(n, std::move(out), next));
}


object_ptr<MessageContent> sent_content(const InputMessageContent &in) {
  static int file_id = 9800;
  auto path_of = [](const InputFile *f) { return f && f->get_id() == inputFileLocal::ID ? static_cast<const inputFileLocal *>(f)->path_ : std::string(); };
  auto sent_file = [&](const InputFile *f, int64_t size) {
    return make_object<file>(file_id++, size, size, make_object<localFile>(path_of(f), false, false, false, true, size, size, size), nullptr);
  };
  auto caption = [](const formattedText *t) { return fake::text(t ? t->text_ : ""); };
  switch (in.get_id()) {
    case inputMessageText::ID: {
      auto &i = static_cast<const inputMessageText &>(in);
      auto m = make_object<messageText>();
      m->text_ = fake::text(i.text_->text_);
      return m;
    }
    case inputMessagePhoto::ID: {
      auto &i = static_cast<const inputMessagePhoto &>(in);
      auto m = make_object<messagePhoto>();
      m->caption_ = caption(i.caption_.get());
      m->photo_ = make_object<photo>();
      m->photo_->sizes_.push_back(make_object<photoSize>("x", sent_file(i.photo_->photo_.get(), 5000), i.photo_->width_, i.photo_->height_, std::vector<int32_t>()));
      return m;
    }
    case inputMessageVideo::ID: {
      auto &i = static_cast<const inputMessageVideo &>(in);
      auto m = make_object<messageVideo>();
      m->caption_ = caption(i.caption_.get());
      m->video_ = make_object<video>();
      m->video_->duration_ = i.video_->duration_;
      m->video_->width_ = i.video_->width_;
      m->video_->height_ = i.video_->height_;
      m->video_->video_ = sent_file(i.video_->video_.get(), 9000);
      return m;
    }
    case inputMessageAudio::ID: {
      auto &i = static_cast<const inputMessageAudio &>(in);
      auto m = make_object<messageAudio>();
      m->caption_ = caption(i.caption_.get());
      m->audio_ = make_object<audio>();
      m->audio_->title_ = i.audio_->title_;
      m->audio_->duration_ = i.audio_->duration_;
      const std::string path = path_of(i.audio_->audio_.get());
      m->audio_->file_name_ = path.substr(path.find_last_of('/') + 1);
      m->audio_->audio_ = sent_file(i.audio_->audio_.get(), 3000);
      return m;
    }
    case inputMessageDocument::ID: {
      auto &i = static_cast<const inputMessageDocument &>(in);
      auto m = make_object<messageDocument>();
      m->caption_ = caption(i.caption_.get());
      m->document_ = make_object<document>();
      const std::string path = path_of(i.document_->document_.get());
      m->document_->file_name_ = path.substr(path.find_last_of('/') + 1);
      m->document_->document_ = sent_file(i.document_->document_.get(), 7000);
      return m;
    }
    default:
      return make_object<messageDice>();
  }
}

object_ptr<message> outgoing(int64_t chat, int64_t id, const MessageTopic *topic, object_ptr<MessageContent> content) {
  auto m = make_object<message>();
  m->id_ = id;
  m->chat_id_ = chat;
  m->sender_id_ = make_object<messageSenderUser>(kMe);
  m->is_outgoing_ = true;
  m->date_ = 8000 + static_cast<int32_t>(id % 1000);
  m->sending_state_ = make_object<messageSendingStatePending>();
  m->topic_id_ = clone_topic(topic);
  m->content_ = std::move(content);
  return m;
}

void answer_send(const sendMessage &p, Ctx &ctx) {
  if (p.chat_id_ == 5098) return ctx.error(400, "CHAT_WRITE_FORBIDDEN");
  const int64_t id = next_sent++;
  auto make = [&] {
    auto m = outgoing(p.chat_id_, id, p.topic_id_.get(), sent_content(*p.input_message_content_));
    if (p.reply_to_ && p.reply_to_->get_id() == inputMessageReplyToMessage::ID) {
      auto r = make_object<messageReplyToMessage>();
      r->chat_id_ = p.chat_id_;
      r->message_id_ = static_cast<const inputMessageReplyToMessage &>(*p.reply_to_).message_id_;
      m->reply_to_ = std::move(r);
    }
    const InputMessageContent &in = *p.input_message_content_;
    if ((in.get_id() == inputMessagePhoto::ID && static_cast<const inputMessagePhoto &>(in).self_destruct_type_) ||
        (in.get_id() == inputMessageVideo::ID && static_cast<const inputMessageVideo &>(in).self_destruct_type_)) {
      m->self_destruct_type_ = make_object<messageSelfDestructTypeImmediately>();
    }
    return m;
  };
  ctx.update(make_object<updateNewMessage>(make()));
  ctx.reply(make());
}

// TDLib's rules for an album: photos and videos may mix, documents only with documents, audio only with audio.
void answer_album(const sendMessageAlbum &p, Ctx &ctx) {
  if (p.chat_id_ == 5098) return ctx.error(400, "CHAT_WRITE_FORBIDDEN");
  std::set<int> kinds;
  for (const auto &c : p.input_message_contents_) {
    const int k = c->get_id();
    kinds.insert(k == inputMessageVideo::ID ? static_cast<int>(inputMessagePhoto::ID) : k);
  }
  if (kinds.size() > 1) return ctx.error(400, "Can't mix files of different types in an album");
  std::vector<object_ptr<message>> out;
  const int64_t group = album_group++;
  for (const auto &c : p.input_message_contents_) {
    auto m = outgoing(p.chat_id_, next_album++, p.topic_id_.get(), sent_content(*c));
    m->media_album_id_ = group;
    out.push_back(std::move(m));
  }
  const int n = static_cast<int>(out.size());
  ctx.reply(make_object<messages>(n, std::move(out)));
}

void answer_forward(const forwardMessages &p, Ctx &ctx) {
  if (p.chat_id_ == 5098) return ctx.error(400, "CHAT_WRITE_FORBIDDEN");
  std::vector<object_ptr<message>> out;
  for (int64_t id : p.message_ids_) {
    if (id == 31338) return ctx.error(400, "MESSAGE_FORWARD_FORBIDDEN");
    if (id == 31337) {  // TDLib leaves out what it can't forward
      out.push_back(nullptr);
      continue;
    }
    auto m = outgoing(p.chat_id_, next_fwd++, p.topic_id_.get(), make_object<messageText>(fake::text("forwarded " + std::to_string(p.from_chat_id_) + "/" + std::to_string(id)), nullptr, nullptr));
    if (!p.send_copy_) m->forward_info_ = make_object<messageForwardInfo>();
    out.push_back(std::move(m));
  }
  const int n = static_cast<int>(out.size());
  ctx.reply(make_object<messages>(n, std::move(out)));
}


object_ptr<availableReaction> reaction(const char *emoji, bool premium) {
  auto type = make_object<reactionTypeEmoji>();
  type->emoji_ = emoji;
  return make_object<availableReaction>(std::move(type), premium);
}

void answer_reactions(const getMessageAvailableReactions &p, Ctx &ctx) {
  if (p.message_id_ == 9999) return ctx.error(400, "Message not found");
  auto r = make_object<availableReactions>();
  if (p.chat_id_ == 5021) return ctx.reply(std::move(r));  // a chat that allows none
  r->top_reactions_.push_back(reaction("\xF0\x9F\x91\x8D", false));
  r->top_reactions_.push_back(reaction("\xE2\x9D\xA4", false));
  r->top_reactions_.push_back(reaction("\xF0\x9F\x92\x8E", true));  // needs Premium: left out
  r->recent_reactions_.push_back(reaction("\xE2\x9D\xA4", false));  // already in the top: once
  r->recent_reactions_.push_back(reaction("\xF0\x9F\x98\x82", false));
  auto custom = make_object<availableReaction>();
  custom->type_ = make_object<reactionTypeCustomEmoji>();
  r->recent_reactions_.push_back(std::move(custom));  // a custom emoji: left out
  r->recent_reactions_.push_back(nullptr);
  r->popular_reactions_.push_back(reaction("\xF0\x9F\x94\xA5", false));
  r->popular_reactions_.push_back(reaction("\xF0\x9F\x98\x82", false));
  ctx.reply(std::move(r));
}

// Who reacted, two pages: one of ours, a user twice, a custom emoji and a chat.
void answer_reactors(const getMessageAddedReactions &p, Ctx &ctx) {
  if (p.message_id_ == 9999) return ctx.error(400, "Message not found");
  auto r = make_object<addedReactions>();
  r->total_count_ = 5;
  const auto add = [&r](const char *emoji, object_ptr<MessageSender> from, bool out) {
    object_ptr<ReactionType> type;
    if (emoji) {
      auto e = make_object<reactionTypeEmoji>();
      e->emoji_ = emoji;
      type = std::move(e);
    } else {
      type = make_object<reactionTypeCustomEmoji>();
    }
    r->reactions_.push_back(make_object<addedReaction>(std::move(type), std::move(from), out, 2000));
  };
  if (p.offset_.empty()) {
    add("\xF0\x9F\x91\x8D", make_object<messageSenderUser>(12), false);
    add("\xE2\x9D\xA4", make_object<messageSenderUser>(123456789012345), true);
    r->next_offset_ = "page2";
  } else {
    add("\xE2\x9D\xA4", make_object<messageSenderUser>(12), false);
    add(nullptr, make_object<messageSenderUser>(11), false);
    add("\xF0\x9F\x94\xA5", make_object<messageSenderChat>(5021), false);
  }
  ctx.reply(std::move(r));
}

void react(int64_t chat, int64_t id, const ReactionType &type, bool add, Ctx &ctx) {
  if (id == 9999) return ctx.error(400, "The reaction isn't available for the message");
  if (chat == kSandbox && sandbox.count(id) && type.get_id() == reactionTypeEmoji::ID) {
    auto &mine_reactions = reactions[id];
    const std::string emoji = static_cast<const reactionTypeEmoji &>(type).emoji_;
    if (add) {
      mine_reactions.clear();  // an account that may react once: the old reaction goes
      mine_reactions[emoji] = {2, true};
    } else {
      mine_reactions.erase(emoji);
    }
    ctx.ok();
    auto m = sandbox_message(id);
    ctx.update(make_object<updateMessageInteractionInfo>(chat, id, std::move(m->interaction_info_)));
    return;
  }
  ctx.ok();
}

void answer_poll(const setPollAnswer &p, Ctx &ctx) {
  auto it = sandbox.find(p.message_id_);
  if (p.chat_id_ != kSandbox || it == sandbox.end() || it->second.kind != "poll") return ctx.error(400, "Message poll not found");
  std::set<int> options;
  for (int o : p.option_ids_) {
    if (o < 0 || o > 2) return ctx.error(400, "OPTION_INVALID");
    options.insert(o);
  }
  chosen[p.message_id_] = options;
  ctx.ok();
  ctx.update(make_object<updateMessageContent>(kSandbox, p.message_id_, std::move(sandbox_message(p.message_id_)->content_)));
}

// A synchronous download of one of the sandbox's files: the progress TDLib reports, then the file.
void answer_download(const downloadFile &p, Ctx &ctx) {
  const int id = p.file_id_;
  if (id == 5799) return ctx.error(400, "Download failed");
  if (id == 5798) return ctx.reply(make_object<file>(id, 3000, 3000, make_object<localFile>("", true, false, false, false, 0, 0, 100), nullptr));
  if (id == 5797) {  // answered by `dlrelease`, as a download that was cancelled
    held_download = ctx;
    download_held = true;
    cv.notify_all();
    return;
  }
  ctx.update(make_object<updateFile>(make_object<file>(id, 3000, 3000, make_object<localFile>("", true, false, true, false, 0, 0, 1500), nullptr)));
  fake::mark_downloaded(id);
  ctx.reply(fake::file(id, 3000, true, real.count(id) ? real[id] : ""));
}

bool request(td_api::Function &f, Ctx &ctx) {
  std::lock_guard<std::mutex> l(mu);
  switch (f.get_id()) {
    case getMessageThread::ID:
      answer_thread(static_cast<getMessageThread &>(f), ctx);
      return true;
    case getMessageThreadHistory::ID:
      answer_thread_history(static_cast<getMessageThreadHistory &>(f), ctx);
      return true;
    case searchChatMessages::ID:
      answer_search(static_cast<searchChatMessages &>(f), ctx);
      return true;
    case sendMessage::ID:
      if (!mine(static_cast<sendMessage &>(f).chat_id_)) return false;
      answer_send(static_cast<sendMessage &>(f), ctx);
      return true;
    case sendMessageAlbum::ID:
      answer_album(static_cast<sendMessageAlbum &>(f), ctx);
      return true;
    case forwardMessages::ID:
      answer_forward(static_cast<forwardMessages &>(f), ctx);
      return true;
    case getMessageAvailableReactions::ID:
      answer_reactions(static_cast<getMessageAvailableReactions &>(f), ctx);
      return true;
    case getMessageAddedReactions::ID:
      answer_reactors(static_cast<getMessageAddedReactions &>(f), ctx);
      return true;
    case getMessageProperties::ID: {  // msg.info: 2004 and 4001 have a read date, 101 viewers, 2006 fails, others neither
      const int64_t id = static_cast<getMessageProperties &>(f).message_id_;
      if (id == 2006) {
        ctx.error(400, "Message not found");
        return true;
      }
      auto p = make_object<messageProperties>();
      p->can_get_read_date_ = id == 2004 || id == 2007 || id == 4001;
      p->can_get_viewers_ = id == 101;
      ctx.reply(std::move(p));
      return true;
    }
    case getMessageReadDate::ID: {
      const int64_t id = static_cast<getMessageReadDate &>(f).message_id_;
      if (id == 2004) {
        ctx.reply(make_object<messageReadDateRead>(5555));
      } else if (id == 2007) {
        ctx.reply(make_object<messageReadDateUnread>());
      } else {
        ctx.reply(make_object<messageReadDateUserPrivacyRestricted>());
      }
      return true;
    }
    case getMessageViewers::ID: {
      auto v = make_object<messageViewers>();
      v->viewers_.push_back(make_object<messageViewer>(12, 5600));
      v->viewers_.push_back(make_object<messageViewer>(11, 5500));
      ctx.reply(std::move(v));
      return true;
    }
    case addMessageReaction::ID: {
      auto &p = static_cast<addMessageReaction &>(f);
      react(p.chat_id_, p.message_id_, *p.reaction_type_, true, ctx);
      return true;
    }
    case removeMessageReaction::ID: {
      auto &p = static_cast<removeMessageReaction &>(f);
      react(p.chat_id_, p.message_id_, *p.reaction_type_, false, ctx);
      return true;
    }
    case setPollAnswer::ID:
      answer_poll(static_cast<setPollAnswer &>(f), ctx);
      return true;
    case openMessageContent::ID:
      if (auto s = sandbox.find(static_cast<openMessageContent &>(f).message_id_); s != sandbox.end() && s->second.kind == "once") {
        std::remove(s->second.text.c_str());  // as TDLib: the file goes, the message stays as an expired one
        s->second.kind = "expired";
        ctx.update(make_object<updateMessageContent>(kSandbox, s->first, make_object<messageExpiredPhoto>()));
      }
      ctx.ok();
      ctx.update(make_object<updateMessageContentOpened>(static_cast<openMessageContent &>(f).chat_id_, static_cast<openMessageContent &>(f).message_id_));
      return true;
    case cancelDownloadFile::ID:
      ctx.ok();
      return true;
    case getRepliedMessage::ID: {  // the message a sandbox reply answers: sandbox message 101
      auto &p = static_cast<getRepliedMessage &>(f);
      if (p.chat_id_ != kSandbox) return false;
      if (p.message_id_ == 122) {
        ctx.error(404, "Message not found");
      } else {
        auto m = sandbox_message(101);
        m->chat_id_ = 5021;
        m->id_ = 7;
        ctx.reply(std::move(m));
      }
      return true;
    }
    case getMessage::ID: {  // the sandbox's messages and the comment thread's
      auto &p = static_cast<getMessage &>(f);
      if (!mine(p.chat_id_) || forum_chat(p.chat_id_)) return false;
      object_ptr<message> m;
      if (p.chat_id_ == kSandbox) m = sandbox_message(p.message_id_);
      if (p.chat_id_ == kDiscussion && p.message_id_ >= kRoot && p.message_id_ <= kRoot + 9) m = comment(p.message_id_);
      if (m) {
        ctx.reply(std::move(m));
      } else {
        ctx.error(404, "Message not found");
      }
      return true;
    }
    case downloadFile::ID: {
      auto &p = static_cast<downloadFile &>(f);
      if (!p.synchronous_ || p.file_id_ < 5700 || p.file_id_ > 5799) return false;
      answer_download(p, ctx);
      return true;
    }
    default:
      return false;
  }
}


object_ptr<message> upload_message(int64_t chat, int64_t id, int file_id, int64_t size) {
  auto m = make_object<message>();
  m->id_ = id;
  m->chat_id_ = chat;
  m->sender_id_ = make_object<messageSenderUser>(kMe);
  m->is_outgoing_ = true;
  m->date_ = 8100;
  m->sending_state_ = make_object<messageSendingStatePending>();
  auto c = make_object<messagePhoto>();
  c->caption_ = fake::text("");
  c->photo_ = make_object<photo>();
  auto sized = make_object<file>(file_id, size, size, make_object<localFile>("/files/up" + std::to_string(file_id) + ".jpg", false, false, false, true, size, size, size),
                                 make_object<remoteFile>("", "", true, false, 0));
  c->photo_->sizes_.push_back(make_object<photoSize>("x", std::move(sized), 800, 600, std::vector<int32_t>()));
  m->content_ = std::move(c);
  return m;
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  static const std::set<std::string> ours = {"smsg", "upnew", "upfile", "upok", "dlrelease", "tmsg"};
  if (!ours.count(cmd)) return false;
  std::unique_lock<std::mutex> l(mu);
  if (cmd == "smsg") {  // smsg <id> <kind> [text]: a message in the sandbox
    int64_t id = 0;
    Spec s;
    in >> id >> s.kind;
    std::getline(in, s.text);
    if (!s.text.empty() && s.text[0] == ' ') s.text.erase(0, 1);
    if (s.kind.rfind("out", 0) == 0) {  // out<kind>: our own
      s.out = true;
      s.sender = kMe;
      s.kind = s.kind.substr(3);
    }
    sandbox[id] = s;
    ctx.update(make_object<updateNewMessage>(sandbox_message(id)));
  } else if (cmd == "tmsg") {  // tmsg <id>: a new comment in the discussion group's thread
    int64_t id = 0;
    in >> id;
    ctx.update(make_object<updateNewMessage>(comment(id)));
  } else if (cmd == "upnew") {  // upnew <chat> <id> <file> <size>: our message with a file that is going up
    int64_t chat = 0, id = 0, size = 0;
    int file_id = 0;
    in >> chat >> id >> file_id >> size;
    ctx.update(make_object<updateNewMessage>(upload_message(chat, id, file_id, size)));
  } else if (cmd == "upfile") {  // upfile <file> <uploaded> <size> <done 0|1> [<uploaded again>]: the upload's progress, twice in a row with the last
    int file_id = 0, done = 0;
    int64_t uploaded = 0, again = -1, size = 0;
    in >> file_id >> uploaded >> size >> done;
    in >> again;
    for (int64_t n : {uploaded, again}) {
      if (n < 0) continue;
      ctx.update(make_object<updateFile>(make_object<file>(file_id, size, size,
                                                            make_object<localFile>("/files/up" + std::to_string(file_id) + ".jpg", false, false, false, true, size, size, size),
                                                            make_object<remoteFile>("", "", !done, done != 0, n))));
    }
  } else if (cmd == "upok") {  // upok <chat> <old id> <new id> <file>: TDLib sent it
    int64_t chat = 0, old_id = 0, id = 0;
    int file_id = 0;
    in >> chat >> old_id >> id >> file_id;
    auto m = upload_message(chat, id, file_id, 1000);
    m->sending_state_ = nullptr;
    ctx.update(make_object<updateMessageSendSucceeded>(std::move(m), old_id));
  } else if (cmd == "dlrelease") {  // the download of file 5797 ends: it was cancelled
    if (!cv.wait_for(l, std::chrono::seconds(10), [] { return download_held; })) {
      fprintf(stderr, "FAKE dlrelease: no download was held\n");
      return true;
    }
    download_held = false;
    held_download.error(500, "Request aborted");
  }
  return true;
}

fake::Group g{request, command};
}  // namespace

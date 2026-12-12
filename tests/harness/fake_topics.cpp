// The fake TDLib's forum topics, the drafts of chats, topics and threads (setChatDraftMessage), and the messages
// the `tnew` command makes in a forum. Chat 5000 is a forum with six topics held in a store that the commands below change;
// 5001 has an endless list of topics, 5002 a list that fails, 5003 one that ends before its total, 5004 is a forum nobody lists.
#include "fake_a.h"

#include <condition_variable>
#include <cstdlib>
#include <ctime>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <thread>
#include <tuple>

namespace {
using namespace fakea;
using fake::Ctx;
using namespace td_api;

constexpr size_t kPage = 3;   // topics in one answer of getForumTopics
constexpr size_t kChunk = 4;  // messages in one answer of getForumTopicHistory

struct Topic {
  int id = 0;
  std::string name;
  int color = 0;  // 0: no icon
  bool general = false, closed = false, hidden = false, pinned = false;
  int64_t order = 0;
  int unread = 0, mentions = 0, reactions = 0;
  int64_t read_inbox = 0;
  int64_t last_id = 0;  // 0: no last message
  bool last_out = false;
  std::string last_text;
  int mute = -1;  // -1: no notification settings, 0: the defaults, else mute_for in seconds
  int64_t emoji = 0;  // the custom emoji that is the icon, 0: none
};

struct Stored {
  int topic;
  int64_t sender;
  bool out;
  std::string text;
  bool edited;
};

struct Draft {
  std::string text;
  int64_t reply;
};

std::mutex mu;
std::condition_variable cv;
std::map<int, Topic> store;  // chat 5000's topics
std::map<std::pair<int64_t, int64_t>, Stored> stored;
std::map<std::tuple<int64_t, int, int64_t>, Draft> drafts;
std::set<std::pair<int64_t, int>> hold, fail_topic, fail_history;
std::map<std::pair<int64_t, int>, Ctx> held;

Topic make(int id, const char *name, int color, int64_t order) {
  Topic t;
  t.id = id;
  t.name = name;
  t.color = color;
  t.order = order;
  return t;
}

void fill() {
  Topic g = make(1, "General", 7322096, 7000000000000000001LL);
  g.general = true;
  g.unread = 2;
  g.read_inbox = 1010;
  g.last_id = 1020;
  g.last_text = "t1 m1020";
  Topic d = make(2, "Design", 13338331, 8000000000000000002LL);
  d.pinned = true;
  d.unread = 3;
  d.mentions = 1;
  d.reactions = 2;
  d.read_inbox = 2040;
  d.last_id = 2070;
  d.last_text = "t2 m2070";
  d.mute = 400 * 86400;
  Topic b = make(3, "Bugs", 16766590, 300000000003LL);
  b.closed = true;
  b.reactions = 1;
  b.read_inbox = 3030;
  b.last_id = 3030;
  b.last_out = true;
  b.last_text = "t3 m3030";
  b.mute = 3600;
  Topic o = make(4, "Off-topic", 16478047, 200000000004LL);
  o.hidden = true;
  o.unread = 1;
  o.last_id = 4010;
  o.last_text = "t4 m4010";
  o.mute = 0;
  Topic r = make(5, "Release", 0, 100000000005LL);
  Topic i = make(6, "Ideas", 9367192, 50000000006LL);
  i.unread = 5;
  i.mentions = 2;
  i.last_id = 6010;
  i.last_text = "t6 m6010";
  for (const Topic &t : {g, d, b, o, r, i}) store[t.id] = t;
}
const bool filled = (fill(), true);

// The topic the way chats other than 5000 have them: made from the id, for 1 to 1100.
Topic generated(int64_t chat, int id) {
  Topic t = make(id, "", 1000 + id, 9000000000000000000LL - id);
  t.name = "T" + std::to_string(chat) + "-" + std::to_string(id);
  t.unread = id % 4;
  return t;
}

bool find_topic(int64_t chat, int id, Topic &out) {
  if (chat == 5000) {
    auto it = store.find(id);
    if (it == store.end()) return false;
    out = it->second;
    return true;
  }
  if (id < 1 || id > 1100) return false;
  out = generated(chat, id);
  return true;
}

int mute_secs(int mute) {
  const char *t0 = getenv("FAKE_MUTE_T0");  // as the chats' 3600: what is left of the first start's hour, so no re-fetch differs
  if (mute == 3600 && t0) return static_cast<int>(std::max<long>(1, atol(t0) + 3600 - static_cast<long>(time(nullptr))));
  return mute;
}

object_ptr<chatNotificationSettings> settings_of(const Topic &t) {
  if (t.mute < 0) return nullptr;
  return make_object<chatNotificationSettings>(t.mute == 0, mute_secs(t.mute), true, 0, true, false, true, false, true, 0, true, false, true, false,
                                               true, false);
}

object_ptr<message> last_message(int64_t chat, const Topic &t) {
  if (!t.last_id) return nullptr;
  return topic_message(chat, t.last_id, t.general ? 0 : t.id, 12, t.last_out, t.last_text);
}

object_ptr<forumTopicInfo> info_of(int64_t chat, const Topic &t) {
  auto i = make_object<forumTopicInfo>();
  i->chat_id_ = chat;
  i->forum_topic_id_ = t.id;
  i->name_ = t.name;
  if (t.color || t.emoji) i->icon_ = make_object<forumTopicIcon>(t.color, t.emoji);
  i->creation_date_ = 1700000000 + t.id;
  i->creator_id_ = make_object<messageSenderUser>(12);
  i->is_general_ = t.general;
  i->is_closed_ = t.closed;
  i->is_hidden_ = t.hidden;
  return i;
}

object_ptr<forumTopic> topic_of(int64_t chat, const Topic &t) {
  return make_object<forumTopic>(info_of(chat, t), last_message(chat, t), t.order, t.pinned, t.unread, t.read_inbox, 0, t.mentions, t.reactions, 0,
                                 settings_of(t), nullptr);
}

object_ptr<updateForumTopic> update_of(int64_t chat, const Topic &t) {
  return make_object<updateForumTopic>(chat, t.id, t.pinned, t.read_inbox, 0, t.mentions, t.reactions, 0, settings_of(t), nullptr);
}

// TDLib tells its client of every topic it answers with, just before the answer.
void echo(int64_t chat, const Topic &t, Ctx &ctx) {
  ctx.update(make_object<updateForumTopicInfo>(info_of(chat, t)));
  ctx.update(update_of(chat, t));
}

// The draft as TDLib has it; also, with its date, what getChat, getForumTopic and getMessageThread give.
object_ptr<draftMessage> draft_object(const Draft &d) {
  object_ptr<InputMessageReplyTo> reply;
  if (d.reply) reply = make_object<inputMessageReplyToMessage>(d.reply, nullptr, 0, "");
  return make_object<draftMessage>(std::move(reply), 5555, make_object<draftMessageContentText>(fake::text(d.text), nullptr), 0, nullptr);
}

void answer_topic(int64_t chat, int id, Ctx &ctx) {
  Topic t;
  if (fail_topic.count({chat, id})) return ctx.error(400, "TOPIC_ID_INVALID");
  if (!find_topic(chat, id, t)) return ctx.error(404, "Not Found");
  echo(chat, t, ctx);
  auto ft = topic_of(chat, t);
  auto d = drafts.find({chat, id, 0});
  if (d != drafts.end()) ft->draft_message_ = draft_object(d->second);
  ctx.reply(std::move(ft));
}

// The topics a chat lists, in the order of their `order`, newest first.
std::vector<Topic> listed(int64_t chat) {
  std::vector<Topic> v;
  if (chat == 5000) {
    for (auto &kv : store) v.push_back(kv.second);
  } else if (chat == 5003) {
    v = {generated(chat, 31), generated(chat, 32)};
  }
  std::sort(v.begin(), v.end(), [](const Topic &a, const Topic &b) { return a.order > b.order; });
  return v;
}

void answer_topics(const getForumTopics &p, Ctx &ctx) {
  const int64_t chat = p.chat_id_;
  if (chat == 5002) return ctx.error(500, "Internal Server Error");
  if (!forum_chat(chat)) return ctx.error(400, "Chat is not a forum");
  std::vector<Topic> page;
  int total = 0;
  if (chat == 5001) {  // one more topic a call, and always more to come
    page.push_back(generated(chat, p.offset_forum_topic_id_ ? p.offset_forum_topic_id_ + 1 : 101));
    total = 1000;
  } else {
    std::vector<Topic> all = listed(chat);
    total = chat == 5003 ? 5 : static_cast<int>(all.size());
    size_t from = 0;
    if (p.offset_forum_topic_id_) {
      from = all.size();
      for (size_t i = 0; i < all.size(); ++i) {
        if (all[i].id == p.offset_forum_topic_id_) from = i + 1;
      }
      if (chat == 5003) from = all.size();  // the second call of the list that ends short brings nothing
    }
    for (size_t i = from; i < all.size() && page.size() < kPage; ++i) page.push_back(all[i]);
  }
  std::vector<object_ptr<forumTopic>> out;
  for (const Topic &t : page) {
    echo(chat, t, ctx);
    out.push_back(topic_of(chat, t));
  }
  if (chat == 5003 && !p.offset_forum_topic_id_) {  // a topic that came without its info
    out.push_back(make_object<forumTopic>());
  }
  const std::vector<Topic> all = listed(chat);
  const bool more = chat == 5001 || (chat == 5003 ? !p.offset_forum_topic_id_ : !page.empty() && page.back().id != all.back().id);
  const int next = more ? page.back().id : 0;
  ctx.reply(make_object<forumTopics>(total, std::move(out), more ? 1700000000 : 0, more ? page.back().last_id : 0, next));
}

// Every id of the topic's messages: the ones a topic has to begin with, and the `tnew` ones.
std::vector<int64_t> topic_ids(int64_t chat, int topic) {
  static const std::map<int, int> count = {{1, 2}, {2, 7}, {3, 3}, {4, 1}, {6, 1}};
  std::set<int64_t> ids;
  if (chat == 5000 && count.count(topic)) {
    for (int i = 1; i <= count.at(topic); ++i) ids.insert(topic * 1000 + 10 * i);
  }
  for (auto &kv : stored) {
    if (kv.first.first == chat && (kv.second.topic ? kv.second.topic : 1) == topic) ids.insert(kv.first.second);
  }
  return std::vector<int64_t>(ids.begin(), ids.end());
}

object_ptr<message> history_message(int64_t chat, int64_t id, int topic) {
  auto it = stored.find({chat, id});
  if (it != stored.end()) {
    auto m = topic_message(chat, id, it->second.topic, it->second.sender, it->second.out, it->second.text);
    if (it->second.edited) m->edit_date_ = 7000;
    return m;
  }
  auto m = topic_message(chat, id, topic == 1 ? 0 : topic, 12, id / 10 % 3 == 0, "t" + std::to_string(topic) + " m" + std::to_string(id));
  if (id == 3030) {  // a reply to a message of another chat
    auto r = make_object<messageReplyToMessage>();
    r->chat_id_ = 5020;
    r->message_id_ = 101;
    m->reply_to_ = std::move(r);
  }
  return m;
}

void answer_history(const getForumTopicHistory &p, Ctx &ctx) {
  Topic t;
  if (!forum_chat(p.chat_id_)) return ctx.error(400, "Chat is not a forum");
  if (!find_topic(p.chat_id_, p.forum_topic_id_, t)) return ctx.error(400, "Message thread not found");
  if (fail_history.count({p.chat_id_, p.forum_topic_id_})) return ctx.error(400, "HISTORY_FAILED");
  std::vector<object_ptr<message>> out;
  for (int64_t id : slice(topic_ids(p.chat_id_, p.forum_topic_id_), p.from_message_id_, p.offset_, p.limit_, kChunk)) {
    out.push_back(history_message(p.chat_id_, id, p.forum_topic_id_));
  }
  const int n = static_cast<int>(out.size());
  ctx.reply(make_object<messages>(n, std::move(out)));
}

void set_draft(const setChatDraftMessage &p, Ctx &ctx) {
  if (p.chat_id_ == 5098) return ctx.error(400, "CHAT_WRITE_FORBIDDEN");
  int topic = 0;
  int64_t thread = 0;
  if (p.topic_id_ && p.topic_id_->get_id() == messageTopicForum::ID) topic = static_cast<const messageTopicForum &>(*p.topic_id_).forum_topic_id_;
  if (p.topic_id_ && p.topic_id_->get_id() == messageTopicThread::ID) thread = static_cast<const messageTopicThread &>(*p.topic_id_).message_thread_id_;
  const auto key = std::make_tuple(p.chat_id_, topic, thread);
  if (p.draft_message_ && p.draft_message_->content_ && p.draft_message_->content_->get_id() == draftMessageContentText::ID) {
    Draft d;
    d.text = static_cast<const draftMessageContentText &>(*p.draft_message_->content_).text_->text_;
    d.reply = 0;
    if (p.draft_message_->reply_to_ && p.draft_message_->reply_to_->get_id() == inputMessageReplyToMessage::ID) {
      d.reply = static_cast<const inputMessageReplyToMessage &>(*p.draft_message_->reply_to_).message_id_;
    }
    drafts[key] = d;
  } else {
    drafts.erase(key);
  }
  ctx.ok();
  if (topic) {
    Topic t;
    if (find_topic(p.chat_id_, topic, t)) {
      auto u = update_of(p.chat_id_, t);
      auto d = drafts.find(key);
      if (d != drafts.end()) u->draft_message_ = draft_object(d->second);
      ctx.update(std::move(u));
    }
  } else if (!thread) {
    auto d = drafts.find(key);
    ctx.update(make_object<updateChatDraftMessage>(p.chat_id_, d == drafts.end() ? nullptr : draft_object(d->second),
                                                   std::vector<object_ptr<chatPosition>>()));
  }
}

int topic_of_message(int64_t chat, int64_t id) {
  auto it = stored.find({chat, id});
  return it != stored.end() ? (it->second.topic ? it->second.topic : 1) : static_cast<int>(id / 1000);
}

// The custom emoji of the topics' icons: 7770001 a WebP with a thumbnail (file 9201), 7770002 a TGS to paint (9202), 7770003 a WebM
// with no still picture (9203; their files' downloads are answered by fake_folders.cpp's group, which is asked first). Any other id is one Telegram does not know: it is left out of the answer.
int64_t emoji_delay_ms = 0;  // `edelay`: getCustomEmojiStickers is answered this long after it is asked

object_ptr<sticker> emoji_sticker(int64_t id) {
  if (id < 7770001 || id > 7770003) return nullptr;
  auto s = make_object<sticker>();
  s->id_ = id;
  s->emoji_ = "\xF0\x9F\x98\x80";
  s->full_type_ = make_object<stickerFullTypeCustomEmoji>(id, id == 7770002);
  s->sticker_ = fake::file(static_cast<int>(9200 + id - 7770000), 20000, false);
  if (id == 7770001) {
    s->format_ = make_object<stickerFormatWebp>();
    s->thumbnail_ = make_object<thumbnail>(make_object<thumbnailFormatWebp>(), 100, 100, fake::file(9201, 5000, false));
  } else {
    s->format_ = id == 7770002 ? object_ptr<StickerFormat>(make_object<stickerFormatTgs>()) : object_ptr<StickerFormat>(make_object<stickerFormatWebm>());
  }
  return s;
}

bool request(td_api::Function &f, Ctx &ctx) {
  std::lock_guard<std::mutex> l(mu);
  switch (f.get_id()) {
    case getCustomEmojiStickers::ID: {
      std::vector<object_ptr<sticker>> v;
      for (int64_t id : static_cast<getCustomEmojiStickers &>(f).custom_emoji_ids_) {
        if (auto s = emoji_sticker(id)) v.push_back(std::move(s));
      }
      auto answer = make_object<stickers>(std::move(v));
      if (emoji_delay_ms <= 0) return ctx.reply(std::move(answer)), true;
      // In the order they were asked, at least 100 ms apart, so that what the engine does after each is in a fixed order.
      static auto last = std::chrono::steady_clock::now();
      last = std::max(std::chrono::steady_clock::now() + std::chrono::milliseconds(emoji_delay_ms), last + std::chrono::milliseconds(100));
      std::thread([ctx, due = last, a = std::move(answer)]() mutable {
        std::this_thread::sleep_until(due);
        ctx.reply(std::move(a));
      }).detach();
      return true;
    }
    case getForumTopic::ID: {
      auto &p = static_cast<getForumTopic &>(f);
      const std::pair<int64_t, int> key{p.chat_id_, p.forum_topic_id_};
      if (!forum_chat(p.chat_id_)) {
        ctx.error(400, "Chat is not a forum");
      } else if (hold.erase(key)) {  // answered by `trelease`
        held.emplace(key, ctx);
        cv.notify_all();
      } else {
        answer_topic(p.chat_id_, p.forum_topic_id_, ctx);
      }
      return true;
    }
    case getForumTopics::ID:
      answer_topics(static_cast<getForumTopics &>(f), ctx);
      return true;
    case getForumTopicHistory::ID:
      answer_history(static_cast<getForumTopicHistory &>(f), ctx);
      return true;
    case setChatDraftMessage::ID:
      set_draft(static_cast<setChatDraftMessage &>(f), ctx);
      return true;
    case getChat::ID: {  // with its draft, when it has one
      const int64_t chat = static_cast<getChat &>(f).chat_id_;
      auto d = drafts.find({chat, 0, 0});
      auto c = fake::chat(chat);
      if (!mine(chat) || d == drafts.end() || !c) return false;
      c->draft_message_ = draft_object(d->second);
      ctx.reply(std::move(c));
      return true;
    }
    case getMessage::ID: {  // a message `tnew` or `tedit` made
      auto &p = static_cast<getMessage &>(f);
      if (!forum_chat(p.chat_id_)) return false;
      if (!stored.count({p.chat_id_, p.message_id_})) {
        ctx.error(404, "Message not found");
      } else {
        ctx.reply(history_message(p.chat_id_, p.message_id_, 0));
      }
      return true;
    }
    case viewMessages::ID: {  // reading a topic: its unread count goes to 0
      auto &p = static_cast<viewMessages &>(f);
      if (!p.source_ || p.source_->get_id() != messageSourceForumTopicHistory::ID || p.message_ids_.empty()) return false;
      if (p.chat_id_ == 5000) {
        auto it = store.find(topic_of_message(p.chat_id_, p.message_ids_[0]));
        if (it != store.end()) {
          it->second.unread = 0;
          it->second.read_inbox = std::max(it->second.read_inbox, p.message_ids_[0]);
        }
      }
      ctx.ok();
      return true;
    }
    default:
      return false;
  }
}

// The commands: every one starts with the forum chat and mostly the topic.
bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  static const std::set<std::string> ours = {"forum", "tadd", "tren", "tclose", "tpin", "tcount", "tmute", "tdraft", "tgone", "tfail", "hfail",
                                             "tnew", "tedit", "thold", "trelease", "tnull", "tdel", "ticon", "edelay"};
  if (!ours.count(cmd)) return false;
  if (cmd == "edelay") {  // edelay <ms>
    std::lock_guard<std::mutex> l(mu);
    in >> emoji_delay_ms;
    fprintf(stderr, "FAKE topics ack edelay\n");
    return true;
  }
  int64_t chat = 0;
  in >> chat;
  if (cmd == "ticon") {  // ticon <chat> <topic> <emoji id>: the topic's icon is that custom emoji (0: none)
    int topic = 0;
    int64_t emoji = 0;
    in >> topic >> emoji;
    {
      std::lock_guard<std::mutex> l(mu);
      if (store.count(topic)) store[topic].emoji = emoji;
    }
    fprintf(stderr, "FAKE topics ack ticon\n");
    return true;
  }
  if (cmd == "tdel") {  // tdel <chat> <ids...>: messages Telegram deleted
    std::vector<int64_t> ids;
    for (int64_t id; in >> id;) ids.push_back(id);
    {
      std::lock_guard<std::mutex> l(mu);
      for (int64_t id : ids) stored.erase({chat, id});
    }
    ctx.update(make_object<updateDeleteMessages>(chat, std::move(ids), true, false));
    return true;
  }
  if (cmd == "tnull") {  // an updateForumTopicInfo that has no info
    ctx.update(make_object<updateForumTopicInfo>());
    return true;
  }
  if (cmd == "forum") {  // forum <chat>: a supergroup that is a forum
    auto g = make_object<supergroup>();
    g->id_ = chat;
    g->is_forum_ = true;
    ctx.update(make_object<updateSupergroup>(std::move(g)));
    return true;
  }
  std::unique_lock<std::mutex> l(mu);
  if (cmd == "tnew" || cmd == "tedit") {  // tnew <chat> <id> <topic> <sender> <out> <text> | tedit <chat> <id> <topic> <text>
    int64_t id = 0, sender = 12;
    int topic = 0, out = 0;
    in >> id >> topic;
    if (cmd == "tnew") in >> sender >> out;
    std::string text;
    std::getline(in, text);
    if (!text.empty() && text[0] == ' ') text.erase(0, 1);
    if (cmd == "tnew") {
      stored[{chat, id}] = {topic, sender, out != 0, text, false};
      auto it = store.find(topic ? topic : 1);
      if (chat == 5000 && it != store.end()) {
        it->second.last_id = id;
        it->second.last_out = out != 0;
        it->second.last_text = text;
        if (!out) it->second.unread++;
      }
      ctx.update(make_object<updateNewMessage>(history_message(chat, id, topic)));
    } else {
      auto &m = stored[{chat, id}];
      m = {topic, m.sender ? m.sender : 12, m.out, text, true};
      auto it = store.find(topic ? topic : 1);
      if (chat == 5000 && it != store.end() && it->second.last_id == id) it->second.last_text = text;
      ctx.update(make_object<updateMessageContent>(chat, id, make_object<messageText>(fake::text(text), nullptr, nullptr)));
      ctx.update(make_object<updateMessageEdited>(chat, id, 7000, nullptr));
    }
    return true;
  }
  int id = 0;
  in >> id;
  const std::pair<int64_t, int> key{chat, id};
  if (cmd == "thold") {  // thold <chat> <topic>: the next getForumTopic of it waits for trelease
    hold.insert(key);
  } else if (cmd == "trelease") {  // answers it, once it is here
    if (!cv.wait_for(l, std::chrono::seconds(10), [&] { return held.count(key) != 0; })) {
      fprintf(stderr, "FAKE trelease %lld %d: no request was held\n", static_cast<long long>(chat), id);
      return true;
    }
    Ctx h = held.at(key);
    held.erase(key);
    answer_topic(chat, id, h);
  } else if (cmd == "tfail") {  // tfail <chat> <topic> <0|1>: getForumTopic of it fails
    int on = 0;
    in >> on;
    if (on) fail_topic.insert(key); else fail_topic.erase(key);
  } else if (cmd == "hfail") {  // the same for its history
    int on = 0;
    in >> on;
    if (on) fail_history.insert(key); else fail_history.erase(key);
  } else if (cmd == "tgone") {  // tgone <chat> <topic>: Telegram has no such topic any more, and says so
    Topic t;
    if (!find_topic(chat, id, t)) return true;
    store.erase(id);
    ctx.update(update_of(chat, t));
  } else if (cmd == "tadd") {  // tadd <chat> <topic> <name>: a new topic
    Topic t = make(id, "", 5000 + id, 400000000000LL + id);
    std::getline(in, t.name);
    if (!t.name.empty() && t.name[0] == ' ') t.name.erase(0, 1);
    if (chat == 5000) store[id] = t;
    ctx.update(make_object<updateForumTopicInfo>(info_of(chat, t)));
  } else {
    auto it = store.find(id);
    if (it == store.end()) return true;
    Topic &t = it->second;
    bool info = false;  // the topic's info changed (else the rest of it)
    if (cmd == "tren") {
      std::getline(in, t.name);
      if (!t.name.empty() && t.name[0] == ' ') t.name.erase(0, 1);
      info = true;
    } else if (cmd == "tclose") {
      int on = 0;
      in >> on;
      t.closed = on != 0;
      info = true;
    } else if (cmd == "tpin") {
      int on = 0;
      in >> on;
      t.pinned = on != 0;
    } else if (cmd == "tcount") {
      in >> t.unread >> t.mentions >> t.reactions >> t.read_inbox;
    } else if (cmd == "tmute") {  // tmute <chat> <topic> <seconds>: -1 no settings, 0 the defaults
      in >> t.mute;
    } else if (cmd == "tdraft") {  // tdraft <chat> <topic> <text>: "" removes it
      Draft d;
      std::getline(in, d.text);
      if (!d.text.empty() && d.text[0] == ' ') d.text.erase(0, 1);
      d.reply = 0;
      if (d.text.empty()) drafts.erase({chat, id, 0}); else drafts[{chat, id, 0}] = d;
    }
    if (info) {
      ctx.update(make_object<updateForumTopicInfo>(info_of(chat, t)));
    } else {
      auto u = update_of(chat, t);
      auto d = drafts.find({chat, id, 0});
      if (d != drafts.end()) u->draft_message_ = draft_object(d->second);
      ctx.update(std::move(u));
    }
  }
  return true;
}

fake::Group g{request, command};
}  // namespace

namespace fakea {
object_ptr<td_api::draftMessage> draft_of(int64_t chat, int topic, int64_t thread) {
  std::lock_guard<std::mutex> l(mu);
  auto d = drafts.find({chat, topic, thread});
  return d == drafts.end() ? nullptr : draft_object(d->second);
}
}  // namespace fakea

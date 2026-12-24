// The fake TDLib's bots (ids 7700 to 7799): keyboards, callback answers, login URLs, commands and Start; inline mode is
// fake_bots_inline.cpp's.
// Users 7701 Kbot (@kb_bot, not inline), 7702 Gif (@gif, inline) and 7703 Near (@near_bot, inline, wants the user's
// position, blocked by us), with their private chats; a basic group -7710 "Bot club" and a supergroup S(7720) "Bot super"
// that have the bots' commands. This group answers before the others (fake_people answers a user it doesn't know with an
// error). The stdin commands:
//   bboot                       the users, and chats 7701, -7710 and S(7720) in the main list
//   bmsg <chat> <id> <sender> <markup> <via> <text...>   a new message, the chat's newest; markup - ik ik2 iv rk force;
//                               via 0 for none
//   bedit <chat> <id> <markup>  the bot changes the message's keyboard (updateMessageEdited)
//   bkb <chat> <id>             the chat's keyboard is now that message's, 0 none (updateChatReplyMarkup)
//   bfull user|basic|super      a new full info of 7701, -7710 or S(7720), as its update
//   bextra                      Nameless (7704, a bot with no username) and the channel S(7730) "Bot channel", in the main list
//   bclear <chat>               Clear chat: the stored messages go, and updateChatLastMessage has no last message
//   bsvc <chat> <id> <sender> <kind>   a new service message, the chat's newest: users1 (Gif shared), users3, chat (Bot club),
//                               chat2 (a chat nobody has, with its own title), chat3 (the same, no title), write
//   back                        nothing, only the ack
// Every command ends with the line "FAKE bots ack <cmd>" on stderr, which the drive waits for before it goes on.
// Answers: getCallbackQueryAnswer by the button's data (yes, alert, url; err is BOT_RESPONSE_TIMEOUT; the password
// button takes "pw"), getLoginUrlInfo by the button's id (31 opens at once, 32 asks), getLoginUrl, sendBotStartMessage,
// deleteChatReplyMarkup, shareUsersWithBot (at most 3; with only_check only an odd user id is accepted, none for button 24), shareChatWithBot
// (not chat 999; with only_check not the supergroup, no chat for button 23), getRecentInlineBots (Gif, Nameless, Kbot).
#include "fake.h"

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

constexpr int64_t kMe = 123456789012345LL;
constexpr int64_t kBasic = -7710, kSuper = -1000000000000LL - 7720, kChannel = -1000000000000LL - 7730;
constexpr int64_t kNameless = 7704;

struct Bot {
  int64_t id;
  const char *first, *username;
  bool is_inline, location, blocked;
  const char *placeholder, *desc;
};
const Bot kBots[] = {
    {7701, "Kbot", "kb_bot", false, false, false, "", "I press buttons"},
    {7702, "Gif", "gif", true, false, false, "Search GIFs", "GIFs for you"},
    {7703, "Near", "near_bot", true, true, true, "Places", "Places near you"},
};
const Bot *bot_of(int64_t id) {
  for (const Bot &b : kBots) {
    if (b.id == id) return &b;
  }
  return nullptr;
}
bool mine(int64_t chat) { return bot_of(chat) || chat == kBasic || chat == kSuper || chat == kChannel; }

struct Msg {
  int64_t sender = 0, via = 0;
  std::string markup, text, service;  // service: bsvc's kind, then text is unused
};
std::mutex mu;
std::map<std::pair<int64_t, int64_t>, Msg> store;
std::map<int64_t, int64_t> keyboard_of;  // chat -> its reply markup message
std::map<std::string, int> rounds;       // bfull's of user, basic and super: their full infos change

P<T::user> mkuser(const Bot &b) {
  auto u = mk<T::user>();
  u->id_ = b.id;
  u->first_name_ = b.first;
  u->usernames_ = mk<T::usernames>(std::vector<std::string>{b.username}, std::vector<std::string>(), b.username, std::vector<std::string>(), "");
  auto t = mk<T::userTypeBot>();
  t->is_inline_ = b.is_inline;
  t->inline_query_placeholder_ = b.placeholder;
  t->need_location_ = b.location;
  u->type_ = std::move(t);
  return u;
}

P<T::botCommand> command(const char *c, const char *d) { return mk<T::botCommand>(c, d, false); }

P<T::userFullInfo> full_info(const Bot &b) {
  auto x = mk<T::userFullInfo>();
  x->bot_info_ = mk<T::botInfo>();
  const int n = b.id == 7701 ? rounds["user"] : 0;
  x->bot_info_->description_ = std::string(b.desc) + (n ? " (" + std::to_string(n) + ")" : "");
  if (b.id == 7701) {
    x->bot_info_->commands_.push_back(command("start", "Start it"));
    x->bot_info_->commands_.push_back(command("help", "Help me"));
  } else if (b.id == 7702) {
    x->bot_info_->short_description_ = "Short gif text";  // the only one with a short description: contact.info says it, not the description
    x->bot_info_->commands_.push_back(command("gif", "Find a GIF"));
  }
  if (b.blocked) x->block_list_ = mk<T::blockListMain>();
  return x;
}

// The basic group has Kbot's commands, one more after its bfull; the supergroup Kbot's and Gif's, and Near with none,
// after its first bfull Gif has left, after its second no bot has any.
std::vector<P<T::botCommands>> group_commands(bool super) {
  std::vector<P<T::botCommands>> v;
  if (super && rounds["super"] >= 2) return v;
  std::vector<P<T::botCommand>> kb;
  if (!super) kb.push_back(command("start", "Start it"));
  kb.push_back(command("help", "Help me"));
  if (!super && rounds["basic"]) kb.push_back(command("settings", "Settings"));
  v.push_back(mk<T::botCommands>(7701, std::move(kb)));
  if (super && !rounds["super"]) {
    std::vector<P<T::botCommand>> gif;
    gif.push_back(command("gif", "Find a GIF"));
    v.push_back(mk<T::botCommands>(7702, std::move(gif)));
  }
  if (super) v.push_back(mk<T::botCommands>(7703, std::vector<P<T::botCommand>>()));
  return v;
}

P<T::inlineKeyboardButton> ib(const std::string &text, P<T::InlineKeyboardButtonType> type, P<T::ButtonStyle> style = nullptr) {
  return mk<T::inlineKeyboardButton>(text, 0, style ? std::move(style) : mk<T::buttonStyleDefault>(), std::move(type));
}
P<T::InlineKeyboardButtonType> sw(const std::string &query, P<T::TargetChat> target) {
  return mk<T::inlineKeyboardButtonTypeSwitchInline>(query, std::move(target));
}
P<T::TargetChat> link(P<T::InternalLinkType> l) { return mk<T::targetChatInternalLink>(std::move(l)); }

// A message's inline keyboard (ik; ik2 the same after the bot renamed its first button; iv one switch-inline button), its
// reply keyboard (rk) or a forced reply (force); null for "-".
P<T::ReplyMarkup> markup(const std::string &name) {
  using Row = std::vector<P<T::inlineKeyboardButton>>;
  if (name == "ik" || name == "ik2") {
    std::vector<Row> rows(6);
    rows[0].push_back(ib(name == "ik2" ? "Yes!" : "Yes", mk<T::inlineKeyboardButtonTypeCallback>("yes"), mk<T::buttonStylePrimary>()));
    rows[0].push_back(ib("Alert", mk<T::inlineKeyboardButtonTypeCallback>("alert"), mk<T::buttonStyleDanger>()));
    rows[0].push_back(ib("App", mk<T::inlineKeyboardButtonTypeWebApp>("https://app.example.org/")));
    rows[1].push_back(ib("Site", mk<T::inlineKeyboardButtonTypeUrl>("https://example.org/")));
    rows[1].push_back(ib("Login", mk<T::inlineKeyboardButtonTypeLoginUrl>("https://login.example.org/", 31, "")));
    rows[1].push_back(ib("Confirm", mk<T::inlineKeyboardButtonTypeLoginUrl>("https://site.example.org/", 32, "")));
    rows[2].push_back(ib("Pay", mk<T::inlineKeyboardButtonTypeBuy>()));
    rows[2].push_back(ib("Play", mk<T::inlineKeyboardButtonTypeCallbackGame>()));
    rows[3].push_back(ib("Maker", mk<T::inlineKeyboardButtonTypeUser>(6001), mk<T::buttonStyleSuccess>()));
    rows[3].push_back(ib("Copy", mk<T::inlineKeyboardButtonTypeCopyText>("the code")));
    rows[3].push_back(ib("Secret", mk<T::inlineKeyboardButtonTypeCallbackWithPassword>("pw")));
    rows[3].push_back(ib("Off", mk<T::inlineKeyboardButtonTypeDisabled>()));
    rows[4].push_back(ib("Here", sw("cats", mk<T::targetChatCurrent>())));
    rows[4].push_back(ib("Pick", sw("dogs", mk<T::targetChatChosen>(mk<T::targetChatTypes>(true, false, true, false)))));
    rows[4].push_back(ib("There", sw("x", link(mk<T::internalLinkTypePublicChat>("supergrp", "", false, "")))));
    rows[4].push_back(ib("Odd", sw("y", link(mk<T::internalLinkTypePublicChat>("nobody_here", "", false, "")))));
    rows[4].push_back(ib("Inv", sw("z", link(mk<T::internalLinkTypeChatInvite>("https://t.me/+abc")))));
    rows[5].push_back(ib("Open", mk<T::inlineKeyboardButtonTypeCallback>("url"), mk<T::buttonStyleLink>()));
    rows[5].push_back(ib("Fail", mk<T::inlineKeyboardButtonTypeCallback>("err")));
    return mk<T::replyMarkupInlineKeyboard>(std::move(rows), false);
  }
  if (name == "iv") {
    std::vector<Row> rows(1);
    rows[0].push_back(ib("Again", sw("more", mk<T::targetChatCurrent>())));
    return mk<T::replyMarkupInlineKeyboard>(std::move(rows), false);
  }
  if (name == "rk") {
    auto b = [](const char *text, P<T::KeyboardButtonType> type) { return mk<T::keyboardButton>(text, 0, mk<T::buttonStyleDefault>(), std::move(type)); };
    auto users = [](int32_t id, int32_t most) { auto t = mk<T::keyboardButtonTypeRequestUsers>(); t->id_ = id; t->max_quantity_ = most; return t; };
    auto chat = [](int32_t id, bool channel) { auto t = mk<T::keyboardButtonTypeRequestChat>(); t->id_ = id; t->chat_is_channel_ = channel; return t; };
    std::vector<std::vector<P<T::keyboardButton>>> rows(4);
    rows[0].push_back(b("Hello", mk<T::keyboardButtonTypeText>()));
    rows[0].push_back(b("Send phone", mk<T::keyboardButtonTypeRequestPhoneNumber>()));
    rows[0].push_back(b("Where", mk<T::keyboardButtonTypeRequestLocation>()));
    rows[1].push_back(b("Quiz", mk<T::keyboardButtonTypeRequestPoll>(false, true)));
    rows[1].push_back(b("Poll", mk<T::keyboardButtonTypeRequestPoll>(false, false)));
    rows[1].push_back(b("Regular", mk<T::keyboardButtonTypeRequestPoll>(true, false)));
    rows[1].push_back(b("App", mk<T::keyboardButtonTypeWebApp>("https://app.example.org/")));
    rows[2].push_back(b("Friends", users(21, 3)));
    rows[2].push_back(b("A group", chat(22, false)));
    rows[2].push_back(b("A channel", chat(23, true)));
    rows[2].push_back(b("Anyone", users(24, 0)));
    rows[3].push_back(b("Make bot", mk<T::keyboardButtonTypeRequestManagedBot>(25, "", "")));
    return mk<T::replyMarkupShowKeyboard>(std::move(rows), false, true, true, false, false, "Pick one");
  }
  if (name == "force") return mk<T::replyMarkupForceReply>(false, "Your name?");
  return nullptr;
}

P<T::MessageContent> service(const std::string &kind) {
  auto user = [](int64_t id, const char *first) { return mk<T::sharedUser>(id, first, "", "", nullptr); };
  if (kind == "users1" || kind == "users3") {
    std::vector<P<T::sharedUser>> users;
    users.push_back(user(7702, "Gif"));
    if (kind == "users3") {
      users.push_back(user(6001, "A"));
      users.push_back(user(6002, "B"));
    }
    return mk<T::messageUsersShared>(std::move(users), 21);
  }
  if (kind == "chat") return mk<T::messageChatShared>(mk<T::sharedChat>(kBasic, "Old title", "", nullptr), 22);
  if (kind == "chat2") return mk<T::messageChatShared>(mk<T::sharedChat>(8888, "Elsewhere", "", nullptr), 22);
  if (kind == "chat3") return mk<T::messageChatShared>(mk<T::sharedChat>(8889, "", "", nullptr), 22);
  return mk<T::messageBotWriteAccessAllowed>(mk<T::botWriteAccessAllowReasonAcceptedRequest>());
}

P<T::message> build(int64_t chat, int64_t id, const Msg &m) {
  auto x = fake::message(chat, id, m.sender, m.sender == kMe, "text", m.text);
  x->via_bot_user_id_ = m.via;
  x->reply_markup_ = markup(m.markup);
  if (!m.service.empty()) x->content_ = service(m.service);
  return x;
}

P<T::chat> mkchat(int64_t id) {
  auto c = mk<T::chat>();
  c->id_ = id;
  if (id == kBasic) {
    c->type_ = mk<T::chatTypeBasicGroup>(7710);
    c->title_ = "Bot club";
  } else if (id == kSuper) {
    c->type_ = mk<T::chatTypeSupergroup>(7720, false);
    c->title_ = "Bot super";
  } else if (id == kChannel) {
    c->type_ = mk<T::chatTypeSupergroup>(7730, true);
    c->title_ = "Bot channel";
  } else {
    c->type_ = mk<T::chatTypePrivate>(id);
    c->title_ = bot_of(id)->first;
  }
  if (id == 7701 || id == kBasic || id == kSuper || id == kChannel) {
    c->chat_lists_.push_back(mk<T::chatListMain>());
    c->positions_.push_back(mk<T::chatPosition>(mk<T::chatListMain>(), 1500, false, nullptr));
  }
  c->notification_settings_ = mk<T::chatNotificationSettings>(true, 0, true, 0, true, false, true, false, true, 0, true, false, true, false, true, false);
  std::lock_guard<std::mutex> l(mu);
  for (auto it = store.rbegin(); it != store.rend(); ++it) {
    if (it->first.first == id) {
      c->last_message_ = build(id, it->first.second, it->second);
      break;
    }
  }
  c->reply_markup_message_id_ = keyboard_of[id];
  return c;
}

// What TDLib does with a message being sent: updateNewMessage, then the answer, both pending under id 7000.
void pending(Ctx &ctx, int64_t chat, const std::string &text) {
  auto one = [&] {
    auto m = fake::message(chat, 7000, kMe, true, "out", text);
    m->sending_state_ = mk<T::messageSendingStatePending>();
    return m;
  };
  ctx.update(mk<T::updateNewMessage>(one()));
  ctx.reply(one());
}

bool request(T::Function &f, Ctx &ctx) {
  switch (f.get_id()) {
    case T::getChat::ID:
    case T::createPrivateChat::ID: {
      const int64_t id = f.get_id() == T::getChat::ID ? static_cast<T::getChat &>(f).chat_id_ : static_cast<T::createPrivateChat &>(f).user_id_;
      if (!mine(id)) return false;
      ctx.reply(mkchat(id));
      return true;
    }
    case T::getUser::ID: {
      const Bot *b = bot_of(static_cast<T::getUser &>(f).user_id_);
      if (!b) return false;
      ctx.reply(mkuser(*b));
      return true;
    }
    case T::getUserFullInfo::ID: {
      const Bot *b = bot_of(static_cast<T::getUserFullInfo &>(f).user_id_);
      if (!b) return false;
      std::lock_guard<std::mutex> l(mu);
      ctx.reply(full_info(*b));
      return true;
    }
    case T::getBasicGroupFullInfo::ID: {
      if (static_cast<T::getBasicGroupFullInfo &>(f).basic_group_id_ != 7710) return false;
      auto x = mk<T::basicGroupFullInfo>();
      std::lock_guard<std::mutex> l(mu);
      x->bot_commands_ = group_commands(false);
      ctx.reply(std::move(x));
      return true;
    }
    case T::getSupergroupFullInfo::ID: {
      if (static_cast<T::getSupergroupFullInfo &>(f).supergroup_id_ != 7720) return false;
      auto x = mk<T::supergroupFullInfo>();
      std::lock_guard<std::mutex> l(mu);
      x->bot_commands_ = group_commands(true);
      ctx.reply(std::move(x));
      return true;
    }
    case T::getMessage::ID: {
      auto &p = static_cast<T::getMessage &>(f);
      if (!mine(p.chat_id_)) return false;
      std::lock_guard<std::mutex> l(mu);
      auto it = store.find({p.chat_id_, p.message_id_});
      if (it == store.end()) return ctx.error(404, "Message not found"), true;
      ctx.reply(build(p.chat_id_, p.message_id_, it->second));
      return true;
    }
    case T::getChatHistory::ID: {  // every stored message older than from, newest first
      auto &p = static_cast<T::getChatHistory &>(f);
      if (!mine(p.chat_id_)) return false;
      std::vector<P<T::message>> page;
      std::lock_guard<std::mutex> l(mu);
      for (auto it = store.rbegin(); it != store.rend() && (int)page.size() < p.limit_; ++it) {
        if (it->first.first == p.chat_id_ && (p.from_message_id_ == 0 || it->first.second < p.from_message_id_)) page.push_back(build(p.chat_id_, it->first.second, it->second));
      }
      ctx.reply(mk<T::messages>((int32_t)page.size(), std::move(page)));
      return true;
    }
    case T::searchPublicChat::ID: {
      const std::string &name = static_cast<T::searchPublicChat &>(f).username_;
      for (const Bot &b : kBots) {
        if (name == b.username) return ctx.reply(mkchat(b.id)), true;
      }
      return false;
    }
    case T::getInternalLinkType::ID: {
      const std::string &url = static_cast<T::getInternalLinkType &>(f).link_;
      const size_t at = url.find("kb_bot?start=");
      if (at == std::string::npos) return false;
      const std::string param = url.substr(at + 13);
      ctx.reply(mk<T::internalLinkTypeBotStart>("kb_bot", param, param == "now"));
      return true;
    }
    case T::getCallbackQueryAnswer::ID: {
      auto &p = static_cast<T::getCallbackQueryAnswer &>(f);
      if (p.payload_->get_id() == T::callbackQueryPayloadDataWithPassword::ID) {
        if (static_cast<T::callbackQueryPayloadDataWithPassword &>(*p.payload_).password_ != "pw") return ctx.error(400, "PASSWORD_HASH_INVALID"), true;
        return ctx.reply(mk<T::callbackQueryAnswer>("Unlocked", false, "")), true;
      }
      const std::string data = static_cast<T::callbackQueryPayloadData &>(*p.payload_).data_;
      if (data == "err") return ctx.error(400, "BOT_RESPONSE_TIMEOUT"), true;
      if (data == "alert") return ctx.reply(mk<T::callbackQueryAnswer>("Careful", true, "")), true;
      if (data == "url") return ctx.reply(mk<T::callbackQueryAnswer>("", false, "https://t.me/kb_bot?start=fromcb")), true;
      ctx.reply(mk<T::callbackQueryAnswer>("You said " + data, false, ""));
      return true;
    }
    case T::getLoginUrlInfo::ID: {
      auto &p = static_cast<T::getLoginUrlInfo &>(f);
      if (p.button_id_ == 31) return ctx.reply(mk<T::loginUrlInfoOpen>("https://login.example.org/ok", true)), true;
      ctx.reply(mk<T::loginUrlInfoRequestConfirmation>("https://site.example.org/auth", "site.example.org", 7701, true));
      return true;
    }
    case T::getLoginUrl::ID: {
      auto &p = static_cast<T::getLoginUrl &>(f);
      ctx.reply(mk<T::httpUrl>("https://site.example.org/auth?button=" + std::to_string(p.button_id_) + "&write=" + (p.allow_write_access_ ? "1" : "0")));
      return true;
    }
    case T::sendBotStartMessage::ID: {
      auto &p = static_cast<T::sendBotStartMessage &>(f);
      pending(ctx, p.chat_id_, "/start");
      return true;
    }
    case T::deleteChatReplyMarkup::ID: {
      auto &p = static_cast<T::deleteChatReplyMarkup &>(f);
      bool gone = false;
      {
        std::lock_guard<std::mutex> l(mu);
        if (keyboard_of[p.chat_id_] == p.message_id_) keyboard_of[p.chat_id_] = 0, gone = true;
      }
      ctx.ok();
      if (gone) ctx.update(mk<T::updateChatReplyMarkup>(p.chat_id_, nullptr));
      return true;
    }
    case T::shareUsersWithBot::ID: {
      auto &p = static_cast<T::shareUsersWithBot &>(f);
      if (p.shared_user_ids_.size() > 3) return ctx.error(400, "Too many users specified"), true;
      if (p.only_check_ && (p.button_id_ == 24 || p.shared_user_ids_[0] % 2 == 0)) return ctx.error(400, "User can't be shared"), true;
      ctx.ok();
      return true;
    }
    case T::shareChatWithBot::ID: {
      auto &p = static_cast<T::shareChatWithBot &>(f);
      if (p.shared_chat_id_ == 999) return ctx.error(400, "Chat not found"), true;
      if (p.only_check_ && (p.button_id_ == 23 || p.shared_chat_id_ == kSuper)) return ctx.error(400, "Chat can't be shared"), true;
      ctx.ok();
      return true;
    }
    case T::getRecentInlineBots::ID:
      ctx.reply(mk<T::users>(3, std::vector<int64_t>{7702, kNameless, 7701}));
      return true;
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  if (cmd == "bboot") {
    for (const Bot &b : kBots) ctx.update(mk<T::updateUser>(mkuser(b)));
    for (int64_t id : {int64_t{7701}, kBasic, kSuper}) ctx.update(mk<T::updateNewChat>(mkchat(id)));
  } else if (cmd == "bmsg") {
    int64_t chat, id;
    Msg m;
    in >> chat >> id >> m.sender >> m.markup >> m.via;
    std::getline(in, m.text);
    if (!m.text.empty()) m.text.erase(0, 1);
    {
      std::lock_guard<std::mutex> l(mu);
      store[{chat, id}] = m;
    }
    ctx.update(mk<T::updateNewMessage>(build(chat, id, m)));
    std::vector<P<T::chatPosition>> positions;  // as TDLib: the chat's newest message, and its place in the main list
    if (chat == 7701 || chat == kBasic || chat == kSuper) positions.push_back(mk<T::chatPosition>(mk<T::chatListMain>(), 1500, false, nullptr));
    ctx.update(mk<T::updateChatLastMessage>(chat, build(chat, id, m), std::move(positions)));
  } else if (cmd == "bextra") {
    auto u = mk<T::user>();
    u->id_ = kNameless;
    u->first_name_ = "Nameless";
    u->type_ = mk<T::userTypeBot>();
    ctx.update(mk<T::updateUser>(std::move(u)));
    ctx.update(mk<T::updateNewChat>(mkchat(kChannel)));
  } else if (cmd == "bclear") {
    int64_t chat;
    in >> chat;
    {
      std::lock_guard<std::mutex> l(mu);
      for (auto it = store.begin(); it != store.end();) it = it->first.first == chat ? store.erase(it) : std::next(it);
    }
    ctx.update(mk<T::updateChatLastMessage>(chat, nullptr, std::vector<P<T::chatPosition>>()));
  } else if (cmd == "bsvc") {
    int64_t chat, id;
    Msg m;
    in >> chat >> id >> m.sender >> m.service;
    {
      std::lock_guard<std::mutex> l(mu);
      store[{chat, id}] = m;
    }
    ctx.update(mk<T::updateNewMessage>(build(chat, id, m)));
    std::vector<P<T::chatPosition>> positions;
    positions.push_back(mk<T::chatPosition>(mk<T::chatListMain>(), 1500, false, nullptr));
    ctx.update(mk<T::updateChatLastMessage>(chat, build(chat, id, m), std::move(positions)));
  } else if (cmd == "bedit") {
    int64_t chat, id;
    std::string name;
    in >> chat >> id >> name;
    {
      std::lock_guard<std::mutex> l(mu);
      store[{chat, id}].markup = name;
    }
    ctx.update(mk<T::updateMessageEdited>(chat, id, 7000, markup(name)));
  } else if (cmd == "bkb") {
    int64_t chat, id;
    in >> chat >> id;
    P<T::message> m;
    {
      std::lock_guard<std::mutex> l(mu);
      keyboard_of[chat] = id;
      auto it = store.find({chat, id});
      if (it != store.end()) m = build(chat, id, it->second);
    }
    ctx.update(mk<T::updateChatReplyMarkup>(chat, std::move(m)));
  } else if (cmd == "bfull") {
    std::string what;
    in >> what;
    std::lock_guard<std::mutex> l(mu);
    ++rounds[what];
    if (what == "user") {
      ctx.update(mk<T::updateUserFullInfo>(7701, full_info(*bot_of(7701))));
    } else if (what == "basic") {
      auto x = mk<T::basicGroupFullInfo>();
      x->bot_commands_ = group_commands(false);
      ctx.update(mk<T::updateBasicGroupFullInfo>(7710, std::move(x)));
    } else {
      auto x = mk<T::supergroupFullInfo>();
      x->bot_commands_ = group_commands(true);
      ctx.update(mk<T::updateSupergroupFullInfo>(7720, std::move(x)));
    }
  } else if (cmd != "back") {
    return false;
  }
  fprintf(stderr, "FAKE bots ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command, true};

}  // namespace

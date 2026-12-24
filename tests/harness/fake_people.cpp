// The fake TDLib's people, groups, links and search (ids 6000 to 6999).
// A small world: users 6001 to 6012 (and 6666 to 6668, whose calls fail) with their private chats, basic groups -6100.., supergroups
// -1000000006200.., channels -1000000006300.., public chats that are in no list -1000000006500.., secret chats -2000000006400...
// A request whose chat or user is not one of these is not this group's. State changes (blocked users, the chats a request made or
// joined, the recently found chats) come only from requests, and the stdin commands are:
//   pboot                           tells the engine of the users and of the chats that are in the main list
//   pfail <Request> <n> <code> <message...>   the n-th next request of that type is answered with this error (once)
//   pack                            nothing, only the ack
// Every command ends with the line "FAKE people ack" on stderr, which the drive waits for before it goes on.
#include "fake.h"
#include "trace.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <map>
#include <mutex>
#include <set>
#include <thread>

namespace {

namespace T = td::td_api;
using fake::Ctx;
template <class X> using P = T::object_ptr<X>;
template <class X, class... A> P<X> mk(A &&...a) { return T::make_object<X>(std::forward<A>(a)...); }
using Ids = std::vector<int64_t>;

constexpr int64_t kMe = 123456789012345LL;
constexpr int64_t S(int64_t n) { return -1000000000000LL - n; }    // a supergroup's or channel's chat id
constexpr int64_t SEC(int64_t n) { return -2000000000000LL - n; }  // a secret chat's

std::mutex mu;

struct U {
  int64_t id;
  const char *first, *last, *phone, *name;  // name: the username
  int small, big;                           // the profile photo's files (0: none); big 6211 is here already
  int accent;
  bool bot, contact, main;
  const char *bio;
};
const U kUsers[] = {
    {6001, "Dora", "Dunn", "391110001", "dora_d", 6101, 6201, 3, false, true, true, "Dora's bio"},
    {6002, "bob", "Bell", "391110002", "", 0, 0, 9, false, true, true, ""},
    {6003, "Cleo", "Cruz", "391110003", "", 0, 0, 5, false, true, true, "cleo"},
    {6004, "Botty", "", "", "botty_bot", 0, 0, 1, true, false, false, "I am a bot"},
    {6005, "Zed", "", "391110005", "", 6105, 6205, 10, false, true, true, ""},
    {6006, "Eve", "", "", "", 0, 0, 12, false, true, false, ""},
    {6007, "eve", "", "", "", 6107, 6207, 0, false, true, false, ""},
    {6008, "Frank", "Fox", "391110008", "", 0, 0, 2, false, false, false, ""},
    {6009, "Gail", "", "", "", 0, 0, 4, false, true, true, "Hidden number"},
    {6010, "Hugo", "", "391110010", "", 6110, 999, 6, false, true, false, ""},
    {6011, "Iris", "", "391110011", "", 6111, 6211, 0, false, true, false, ""},
    {6012, "Jack", "", "391110012", "", 6112, 998, 0, false, true, false, ""},
    {6666, "Kim", "Kane", "", "", 0, 0, 0, false, false, false, ""},
    {6667, "Lena", "", "", "", 0, 0, 0, false, false, false, ""},
    {6668, "Milo", "", "", "", 0, 0, 0, false, false, false, ""},
    {kMe, "Ann", "B", "390000000", "", 0, 0, 0, false, false, true, "About me"},
};
const U *user_of(int64_t id) {
  for (const U &u : kUsers) {
    if (u.id == id) return &u;
  }
  return nullptr;
}
std::string name_of(const U &u) { return std::string(u.first) + (*u.last ? " " : "") + u.last; }

P<T::user> mkuser(const U &u) {
  auto x = mk<T::user>();
  x->id_ = u.id;
  x->first_name_ = u.first;
  x->last_name_ = u.last;
  x->phone_number_ = u.phone;
  x->accent_color_id_ = u.accent;
  x->is_contact_ = u.contact;
  if (*u.name) x->usernames_ = mk<T::usernames>(std::vector<std::string>{u.name}, std::vector<std::string>(), u.name, std::vector<std::string>(), "");
  if (u.small) x->profile_photo_ = mk<T::profilePhoto>(u.small * 10, fake::file(u.small, 200, false), fake::file(u.big, 5000, u.big == 6211, u.big == 6211 ? "/files/big6211.jpg" : ""), nullptr, false, false);
  if (u.bot) x->type_ = mk<T::userTypeBot>(); else x->type_ = mk<T::userTypeRegular>();
  return x;
}

enum K { Priv, Basic, Super, Chan, Secret };
struct C {
  int64_t id;
  K k;
  std::string title;
  int64_t g = 0, user = 0;        // the group's (supergroup's, secret chat's) own id; the person of a secret chat
  int photo = 0;                  // the small photo file (done); the big one is the next id (not done)
  bool main = false, only_self = false, all = false, invite = false, srv = false, noperm = false;
  std::string uname;
  int members = 0;
  int64_t linked = 0;
  int last = 0;                   // the id of the last message (0: none)
};
std::vector<C> chats = {
    {.id = -6100, .k = Basic, .title = "Family", .g = 6100, .photo = 6300, .main = true, .only_self = true, .invite = true, .members = 4, .last = 601},
    {.id = -6101, .k = Basic, .title = "Broken basic", .g = 6101, .main = true, .only_self = true, .last = 611},
    {.id = -6102, .k = Basic, .title = "Old club", .g = 6102},
    {.id = -6103, .k = Basic, .title = "Delete me basic", .g = 6103, .main = true, .only_self = true, .members = 2, .last = 631},
    {.id = -6105, .k = Basic, .title = "Tab\tsep", .g = 6105},
    {.id = -6104, .k = Basic, .title = "", .g = 6104, .main = true, .only_self = true, .noperm = true, .last = 641},
    {.id = S(6200), .k = Super, .title = "Supergroup", .g = 6200, .main = true, .only_self = true, .uname = "supergrp", .members = 5000, .last = 621},
    {.id = S(6201), .k = Super, .title = "Admins only", .g = 6201, .main = true, .only_self = true, .members = 80, .last = 622},
    {.id = S(6202), .k = Super, .title = "Info error", .g = 6202, .main = true, .only_self = true, .invite = true, .members = 3, .last = 623},
    {.id = S(6203), .k = Super, .title = "Members error", .g = 6203, .main = true, .only_self = true, .members = 3, .last = 624},
    {.id = S(6204), .k = Super, .title = "Nobody clears", .g = 6204, .main = true, .members = 9, .last = 625},
    {.id = S(6205), .k = Super, .title = "Delete me super", .g = 6205, .main = true, .only_self = true, .members = 9, .last = 626},
    {.id = S(6206), .k = Super, .title = "Crowd", .g = 6206, .members = 202},
    {.id = S(6207), .k = Super, .title = "Slow history", .g = 6207, .main = true, .only_self = true, .last = 627},
    {.id = S(6300), .k = Chan, .title = "News/Wire: live", .g = 6300, .photo = 6310, .main = true, .uname = "newswire", .members = 12345, .linked = S(6200), .last = 701},
    {.id = S(6301), .k = Chan, .title = "Quiet", .g = 6301, .main = true, .members = 7, .last = 702},
    {.id = S(6302), .k = Chan, .title = "Orphan", .g = 6302, .main = true, .members = 8, .linked = S(6998), .last = 703},
    {.id = S(6303), .k = Chan, .title = "Info broken", .g = 6303, .main = true, .members = 9, .last = 704},
    {.id = S(6304), .k = Chan, .title = "Leave me", .g = 6304, .main = true, .members = 10, .last = 705},
    {.id = S(6306), .k = Chan, .title = "Rapelogic", .g = 6306, .srv = true, .uname = "rapelogic", .members = 1668},
    {.id = S(6500), .k = Super, .title = "Family public", .g = 6500, .photo = 6320, .uname = "famgroup", .members = 321},
    {.id = S(6501), .k = Chan, .title = "Public channel", .g = 6501, .uname = "pubchan", .members = 99},
    {.id = S(6502), .k = Super, .title = "Count unknown", .g = 6502, .uname = "nocount"},
    {.id = SEC(6400), .k = Secret, .title = "Dora Dunn", .g = 6400, .user = 6001, .main = true, .all = true, .last = 651},
    {.id = SEC(6401), .k = Secret, .title = "bob Bell", .g = 6401, .user = 6002, .main = true, .only_self = true, .last = 652},
};
int next_group = 6900, next_secret = 6402;

bool find_chat(int64_t id, C &out) {
  std::lock_guard<std::mutex> l(mu);
  if (id > 0) {
    const U *u = user_of(id);
    if (!u) return false;
    out = C{.id = id, .k = Priv, .title = id == kMe ? "Saved Messages" : name_of(*u), .g = id, .user = id, .main = u->main, .only_self = true, .all = true,
            .uname = u->name, .last = u->main ? (int)(id % 1000) + 800 : 0};
    return true;
  }
  for (const C &c : chats) {
    if (c.id == id) {
      out = c;
      return true;
    }
  }
  return false;
}

int64_t sender_of(const C &c) { return c.k == Priv ? c.user : 6001; }

P<T::chat> mkchat(const C &c) {
  auto x = mk<T::chat>();
  x->id_ = c.id;
  switch (c.k) {
    case Priv: x->type_ = mk<T::chatTypePrivate>(c.user); break;
    case Basic: x->type_ = mk<T::chatTypeBasicGroup>(c.g); break;
    case Super: x->type_ = mk<T::chatTypeSupergroup>(c.g, false); break;
    case Chan: x->type_ = mk<T::chatTypeSupergroup>(c.g, true); break;
    case Secret: x->type_ = mk<T::chatTypeSecret>((int32_t)c.g, c.user); break;
  }
  x->title_ = c.title;
  if (c.photo) {
    x->photo_ = mk<T::chatPhotoInfo>(fake::file(c.photo, 100, true, "/files/cp" + std::to_string(c.photo) + ".jpg"), fake::file(c.photo + 1, 5000, false), nullptr, false, false);
  }
  if (!c.noperm) {
    x->permissions_ = mk<T::chatPermissions>();
    x->permissions_->can_invite_users_ = c.invite;
  }
  x->can_be_deleted_only_for_self_ = c.only_self;
  x->can_be_deleted_for_all_users_ = c.all;
  if (c.main) {
    x->chat_lists_.push_back(mk<T::chatListMain>());
    x->positions_.push_back(mk<T::chatPosition>(mk<T::chatListMain>(), 1000 + c.last, false, nullptr));
  }
  if (c.last) {
    x->last_message_ = fake::message(c.id, c.last, sender_of(c), false, "text", "last of " + c.title);
  }
  x->notification_settings_ = mk<T::chatNotificationSettings>(true, 0, true, 0, true, false, true, false, true, 0, true, false, true, false, true, false);
  return x;
}

void set_main(int64_t id, bool on) {
  std::lock_guard<std::mutex> l(mu);
  for (C &c : chats) {
    if (c.id == id) c.main = on;
  }
}
void add(const C &c) {
  std::lock_guard<std::mutex> l(mu);
  chats.push_back(c);
}

std::string lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}
// Every chat TDLib could list, in a fixed order: the people's chats first.
std::vector<C> world() {
  std::vector<C> v;
  for (const U &u : kUsers) {
    C c;
    find_chat(u.id, c);
    v.push_back(c);
  }
  std::lock_guard<std::mutex> l(mu);
  v.insert(v.end(), chats.begin(), chats.end());
  return v;
}
bool kind_ok(const C &c, const T::SearchChatTypeFilter *f) {
  if (!f) return true;
  if (f->get_id() == T::searchChatTypeFilterChannel::ID) return c.k == Chan;
  const U *u = c.k == Priv ? user_of(c.user) : nullptr;
  return f->get_id() == T::searchChatTypeFilterBot::ID ? u && u->bot : true;
}
bool matches(const C &c, const std::string &query) {
  const std::string q = lower(query[0] == '@' ? query.substr(1) : query);
  return lower(c.title).find(q) != std::string::npos || lower(c.uname).find(q) != std::string::npos;
}

struct Fail {
  int nth, code;
  std::string message;
};
std::map<std::string, Fail> fails;
std::set<int64_t> blocked = {6002};
Ids recent = {S(6200), 6002, 6001, S(6300), 6004, S(6999)};

const std::map<int32_t, std::string> kNames = {
#define OWN(X) {T::X::ID, #X}
    OWN(getUser), OWN(getUserFullInfo), OWN(getBasicGroup), OWN(getBasicGroupFullInfo), OWN(getSupergroup), OWN(getSupergroupFullInfo),
    OWN(getSupergroupMembers), OWN(getChatAdministrators), OWN(getContacts), OWN(getGroupsInCommon), OWN(deleteChat), OWN(deleteChatHistory),
    OWN(leaveChat), OWN(createNewBasicGroupChat), OWN(createNewSecretChat), OWN(addChatMember), OWN(banChatMember), OWN(setChatMemberStatus),
    OWN(setChatMessageAutoDeleteTime), OWN(setMessageSenderBlockList), OWN(checkChatInviteLink), OWN(joinChatByInviteLink), OWN(joinChat),
    OWN(getInternalLinkType), OWN(getMessageLinkInfo), OWN(searchPublicChat), OWN(searchPublicChats), OWN(searchChats), OWN(searchChatsOnServer),
    OWN(searchContacts), OWN(searchMessages), OWN(searchRecentlyFoundChats), OWN(addRecentlyFoundChat), OWN(clearRecentlyFoundChats),
    OWN(getTopChats), OWN(readChatList), OWN(setPinnedChats), OWN(getChat), OWN(createPrivateChat), OWN(getChatHistory),
#undef OWN
};

bool failed(const std::string &name, Ctx &ctx) {
  std::lock_guard<std::mutex> l(mu);
  auto it = fails.find(name);
  if (it == fails.end() || --it->second.nth > 0) return false;
  ctx.error(it->second.code, it->second.message);
  fails.erase(it);
  return true;
}

bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }
P<T::chats> chat_list(const Ids &ids) { return mk<T::chats>((int32_t)ids.size(), Ids(ids)); }
P<T::chatMember> member(P<T::MessageSender> who, P<T::ChatMemberStatus> st) { return mk<T::chatMember>(std::move(who), "", 0, 0, std::move(st)); }
P<T::chatMember> member(int64_t user, P<T::ChatMemberStatus> st) { return member(mk<T::messageSenderUser>(user), std::move(st)); }
P<T::ChatMemberStatus> plain() { return mk<T::chatMemberStatusMember>(0); }
P<T::ChatMemberStatus> admin() { return mk<T::chatMemberStatusAdministrator>(false, mk<T::chatAdministratorRights>()); }

Ids top_of(const T::TopChatCategory &c) {
  if (c.get_id() == T::topChatCategoryChannels::ID) return {S(6300), S(6306)};
  if (c.get_id() == T::topChatCategoryBots::ID) return {6004};
  // The inline bots of fake_bots.cpp: Near (7703) is new, Gif (7702) is in getRecentInlineBots too, Nameless (7704) has no username.
  if (c.get_id() == T::topChatCategoryInlineBots::ID) return {7703, 7702, 7704};
  return {6001, 6004, 6003, 6666, SEC(6400)};
}

// One message of a history, by a one-line spec "<id> <sender> <out> <kind> <rest...>".
P<T::message> hist_message(int64_t chat, const std::string &spec) {
  std::istringstream in(spec);
  int64_t id, sender;
  int out;
  std::string kind, rest;
  in >> id >> sender >> out >> kind;
  std::getline(in, rest, '\0');
  if (!rest.empty()) rest.erase(0, 1);
  auto m = fake::message(chat, id, sender, out != 0, kind, rest);
  if (sender < 0) m->sender_id_ = mk<T::messageSenderChat>(sender);
  if (kind == "video0") {  // a video with no caption
    auto v = mk<T::messageVideo>();
    v->caption_ = fake::text("");
    v->video_ = mk<T::video>();
    m->content_ = std::move(v);
  }
  return m;
}
std::vector<std::string> hist_of(int64_t chat) {  // newest first
  if (chat == -6100) {
    return {"60 6001 1 out my last\nline two", "50 6001 0 photo", "40 6002 0 photocap", "30 6003 0 add", "25 -1000000006300 0 text from the channel",
            "20 6999 0 text who am I", "15 6001 0 poll", "10 6003 0 voice", "9 6003 0 video0", "8 6002 0 audio", "7 6003 0 vnote", "6 6002 0 anim", "5 6002 0 contact", "4 6002 0 sticker", "3 6002 0 doc", "2 6002 0 loc"};
  }
  if (chat == 6001) return {"3 6001 1 out and you", "2 6001 0 text hello Dora", "1 6001 0 text first"};
  if (chat == 6003) return {"1 6003 0 text only one"};
  if (chat == -6104) return {"1 6001 0 text nameless"};
  if (chat == -6105) return {"1 6001 0 text tab"};
  if (chat == S(6200)) return {"30 6002 0 text c", "20 6001 0 text b", "10 6002 0 text a"};
  if (chat == S(6300)) return {"20 -1000000006300 0 photo the view", "10 -1000000006300 0 text a post"};
  if (chat == S(6207)) return {"2 6001 0 text slow two", "1 6001 0 text slow one"};
  return {};
}

bool request(T::Function &f, Ctx &ctx) {
  auto name = kNames.find(f.get_id());
  if (name == kNames.end()) return false;
  switch (f.get_id()) {
    case T::getChat::ID:
    case T::createPrivateChat::ID: {
      const int64_t id = f.get_id() == T::getChat::ID ? static_cast<T::getChat &>(f).chat_id_ : static_cast<T::createPrivateChat &>(f).user_id_;
      C c;
      if (!find_chat(id, c)) return false;
      if (failed(name->second, ctx)) return true;
      ctx.reply(mkchat(c));
      return true;
    }
    case T::getChatHistory::ID: {
      auto &p = static_cast<T::getChatHistory &>(f);
      const auto all = hist_of(p.chat_id_);
      if (all.empty()) return false;
      if (failed(name->second, ctx)) return true;
      std::vector<P<T::message>> page;
      for (const std::string &spec : all) {
        auto m = hist_message(p.chat_id_, spec);
        // TDLib may give `from` itself, and fewer than were asked for: here at most 2
        if (p.from_message_id_ == 0 || m->id_ < p.from_message_id_ || (p.chat_id_ == S(6200) && m->id_ == p.from_message_id_)) {
          if (page.size() < 2) page.push_back(std::move(m));
        }
      }
      auto answer = mk<T::messages>((int32_t)page.size(), std::move(page));
      if (p.chat_id_ == S(6207)) {  // the answer comes late: the drive's connection may be gone by then
        Ctx later = ctx;
        std::thread([later, a = std::make_shared<P<T::messages>>(std::move(answer))] {
          std::this_thread::sleep_for(std::chrono::milliseconds(600));
          later.reply(std::move(*a));
          fprintf(stderr, "FAKE people slow history answered\n");
        }).detach();
      } else {
        ctx.reply(std::move(answer));
      }
      return true;
    }
    default:
      break;
  }
  if (failed(name->second, ctx)) return true;
  switch (f.get_id()) {
    case T::getUser::ID: {
      const U *u = user_of(static_cast<T::getUser &>(f).user_id_);
      if (!u || u->id == 6666) return ctx.error(400, "User not found"), true;
      ctx.reply(mkuser(*u));
      return true;
    }
    case T::getUserFullInfo::ID: {
      const int64_t id = static_cast<T::getUserFullInfo &>(f).user_id_;
      const U *u = user_of(id);
      if (!u || id == 6667) return ctx.error(400, "USER_FULL_INFO_FAILED"), true;
      auto x = mk<T::userFullInfo>();
      if (u->bot) {  // as TDLib: a bot has no bio, its short description and description are in bot_info
        x->bot_info_ = mk<T::botInfo>();
        x->bot_info_->short_description_ = u->bio;
        x->bot_info_->description_ = "Botty long description";
      } else if (*u->bio) {
        x->bio_ = fake::text(u->bio);
      }
      {
        std::lock_guard<std::mutex> l(mu);
        if (blocked.count(id)) x->block_list_ = mk<T::blockListMain>();
      }
      ctx.reply(std::move(x));
      return true;
    }
    case T::getGroupsInCommon::ID: {
      const int64_t id = static_cast<T::getGroupsInCommon &>(f).user_id_;
      if (id == 6668) return ctx.error(400, "GROUPS_FAILED"), true;
      ctx.reply(chat_list(id == 6003 ? Ids() : Ids{-6100, S(6200)}));
      return true;
    }
    case T::getBasicGroup::ID: {
      const int64_t id = static_cast<T::getBasicGroup &>(f).basic_group_id_;
      C c;
      if (!find_chat(-id, c) || c.k != Basic || id == 6101) return ctx.error(400, "Group not found"), true;
      ctx.reply(mk<T::basicGroup>(id, c.members, nullptr, true, 0));
      return true;
    }
    case T::getBasicGroupFullInfo::ID: {
      const int64_t id = static_cast<T::getBasicGroupFullInfo &>(f).basic_group_id_;
      if (id == 6101) return ctx.error(400, "BASIC_FULL_FAILED"), true;
      auto x = mk<T::basicGroupFullInfo>();
      x->description_ = id == 6100 ? "Family chat" : "";
      x->members_.push_back(member(kMe, mk<T::chatMemberStatusCreator>(false, true)));
      x->members_.push_back(member(6001, admin()));
      x->members_.push_back(member(6002, plain()));
      x->members_.push_back(member(mk<T::messageSenderChat>(S(6300)), plain()));  // a chat as a member: left out
      x->members_.push_back(member(6003, plain()));
      x->members_.push_back(member(6012, nullptr));  // no status
      x->members_.push_back(mk<T::chatMember>());      // no member
      x->members_.push_back(nullptr);
      ctx.reply(std::move(x));
      return true;
    }
    case T::getSupergroup::ID: {
      const int64_t id = static_cast<T::getSupergroup &>(f).supergroup_id_;
      C c;
      if (!find_chat(S(id), c) || id == 6502) return ctx.error(400, "Supergroup not found"), true;
      auto x = mk<T::supergroup>();
      x->id_ = id;
      x->member_count_ = c.members;
      if (!c.uname.empty()) x->usernames_ = mk<T::usernames>(std::vector<std::string>{c.uname}, std::vector<std::string>(), c.uname, std::vector<std::string>(), "");
      x->is_channel_ = c.k == Chan;
      ctx.reply(std::move(x));
      return true;
    }
    case T::getSupergroupFullInfo::ID: {
      const int64_t id = static_cast<T::getSupergroupFullInfo &>(f).supergroup_id_;
      C c;
      if (!find_chat(S(id), c) || id == 6202 || id == 6303) return ctx.error(400, "SUPERGROUP_FULL_FAILED"), true;
      auto x = mk<T::supergroupFullInfo>();
      x->description_ = c.k == Chan ? "About " + c.title : "Group about " + c.title;
      x->member_count_ = c.members;
      x->linked_chat_id_ = c.linked;
      x->can_get_members_ = id != 6201;
      ctx.reply(std::move(x));
      return true;
    }
    case T::getSupergroupMembers::ID: {
      auto &p = static_cast<T::getSupergroupMembers &>(f);
      if (p.supergroup_id_ == 6203) return ctx.error(403, "CHAT_ADMIN_REQUIRED"), true;
      auto x = mk<T::chatMembers>();
      if (p.supergroup_id_ == 6206) {  // more than the 200 a call should give
        for (int64_t u = 6700; u < 6902; ++u) x->members_.push_back(member(u, plain()));
        x->total_count_ = 202;
        ctx.reply(std::move(x));
        return true;
      }
      const bool admins = p.filter_->get_id() == T::supergroupMembersFilterAdministrators::ID;
      x->members_.push_back(member(6002, mk<T::chatMemberStatusCreator>(false, true)));
      x->members_.push_back(member(6001, admin()));
      if (!admins) {
        x->members_.push_back(member(mk<T::messageSenderChat>(-6100), plain()));
        x->members_.push_back(member(6003, plain()));
        x->members_.push_back(member(kMe, plain()));
        x->members_.push_back(member(6012, mk<T::chatMemberStatusLeft>()));
      }
      x->total_count_ = (int32_t)x->members_.size();
      ctx.reply(std::move(x));
      return true;
    }
    case T::getChatAdministrators::ID: {
      std::vector<P<T::chatAdministrator>> v;
      v.push_back(mk<T::chatAdministrator>(6001, "Boss", false, false));
      v.push_back(mk<T::chatAdministrator>(kMe, "", true, false));
      v.push_back(mk<T::chatAdministrator>(6002, "", false, false));
      v.push_back(nullptr);
      ctx.reply(mk<T::chatAdministrators>(std::move(v)));
      return true;
    }
    case T::getContacts::ID: {
      ctx.reply(mk<T::users>(7, Ids{6003, 6001, 6002, 6006, 6007, 6005, 6998}));
      return true;
    }
    case T::searchContacts::ID: {
      const std::string q = lower(static_cast<T::searchContacts &>(f).query_);
      Ids ids;
      for (const U &u : kUsers) {
        if (u.contact && (lower(name_of(u)).find(q) != std::string::npos || lower(u.name).find(q) != std::string::npos)) ids.push_back(u.id);
      }
      ctx.reply(mk<T::users>((int32_t)ids.size(), std::move(ids)));
      return true;
    }
    case T::deleteChatHistory::ID: {
      auto &p = static_cast<T::deleteChatHistory &>(f);
      C c;
      if (find_chat(p.chat_id_, c)) {
        if (c.last) ctx.update(mk<T::updateDeleteMessages>(p.chat_id_, Ids{c.last}, true, false));
        if (p.remove_from_chat_list_) {
          ctx.update(mk<T::updateChatRemovedFromList>(p.chat_id_, mk<T::chatListMain>()));
          set_main(p.chat_id_, false);
        } else {
          ctx.update(mk<T::updateChatLastMessage>(p.chat_id_, nullptr, std::vector<P<T::chatPosition>>()));
        }
      }
      ctx.ok();
      return true;
    }
    case T::deleteChat::ID: {
      const int64_t id = static_cast<T::deleteChat &>(f).chat_id_;
      ctx.update(mk<T::updateChatRemovedFromList>(id, mk<T::chatListMain>()));
      set_main(id, false);
      ctx.ok();
      return true;
    }
    case T::leaveChat::ID: {
      const int64_t id = static_cast<T::leaveChat &>(f).chat_id_;
      if (id < -1000000000000LL) {  // a supergroup or a channel leaves the list; a basic group stays until its history is deleted
        ctx.update(mk<T::updateChatRemovedFromList>(id, mk<T::chatListMain>()));
        set_main(id, false);
      }
      ctx.ok();
      return true;
    }
    case T::createNewBasicGroupChat::ID: {
      auto &p = static_cast<T::createNewBasicGroupChat &>(f);
      C c;
      {
        std::lock_guard<std::mutex> l(mu);
        c = C{.id = -(int64_t)next_group, .k = Basic, .title = p.title_, .g = next_group, .main = true, .only_self = true, .invite = true,
              .members = (int)p.user_ids_.size() + 1, .last = 900 + next_group - 6900};
        ++next_group;
      }
      add(c);
      auto failed_list = std::vector<P<T::failedToAddMember>>();
      if (std::find(p.user_ids_.begin(), p.user_ids_.end(), 6008) != p.user_ids_.end()) failed_list.push_back(mk<T::failedToAddMember>(6008, false, false));
      ctx.update(mk<T::updateNewChat>(mkchat(c)));
      ctx.reply(mk<T::createdBasicGroupChat>(c.id, failed_list.empty() ? nullptr : mk<T::failedToAddMembers>(std::move(failed_list))));
      return true;
    }
    case T::createNewSecretChat::ID: {
      const int64_t id = static_cast<T::createNewSecretChat &>(f).user_id_;
      if (id == 6980) return ctx.error(400, "User not found"), true;
      if (id == 6981) return ctx.error(400, "Have no access to the user"), true;
      if (id == 6982 || id == kMe) return ctx.error(400, "Can't create secret chat with the user"), true;
      if (id == 6983) return ctx.error(500, "Internal Server Error"), true;
      const U *u = user_of(id);
      C c;
      {
        std::lock_guard<std::mutex> l(mu);
        c = C{.id = SEC(next_secret), .k = Secret, .title = u ? name_of(*u) : "Secret " + std::to_string(id), .g = next_secret, .user = id, .main = true, .all = true,
              .last = 660 + next_secret - 6402};
        ++next_secret;
      }
      add(c);
      auto s = mk<T::secretChat>((int32_t)c.g, id, mk<T::secretChatStatePending>(), true, "", 101);
      ctx.update(mk<T::updateSecretChat>(std::move(s)));
      ctx.update(mk<T::updateNewChat>(mkchat(c)));
      ctx.reply(mkchat(c));
      return true;
    }
    case T::addChatMember::ID: {
      auto &p = static_cast<T::addChatMember &>(f);
      std::vector<P<T::failedToAddMember>> v;
      if (p.user_id_ == 6008) v.push_back(mk<T::failedToAddMember>(6008, false, false));
      ctx.reply(mk<T::failedToAddMembers>(std::move(v)));
      return true;
    }
    case T::banChatMember::ID:
    case T::setChatMemberStatus::ID:
    case T::setChatMessageAutoDeleteTime::ID:
    case T::readChatList::ID:
      ctx.ok();
      return true;
    case T::setMessageSenderBlockList::ID: {
      auto &p = static_cast<T::setMessageSenderBlockList &>(f);
      if (p.sender_id_ && p.sender_id_->get_id() == T::messageSenderUser::ID) {
        const int64_t id = static_cast<T::messageSenderUser &>(*p.sender_id_).user_id_;
        std::lock_guard<std::mutex> l(mu);
        if (p.block_list_) blocked.insert(id); else blocked.erase(id);
      }
      ctx.ok();
      return true;
    }
    case T::setPinnedChats::ID: {
      const Ids &ids = static_cast<T::setPinnedChats &>(f).chat_ids_;
      for (size_t i = 0; i < ids.size(); ++i) {
        C c;
        if (find_chat(ids[i], c) && c.main) ctx.update(mk<T::updateChatPosition>(ids[i], mk<T::chatPosition>(mk<T::chatListMain>(), 5000 - (int64_t)i, true, nullptr)));
      }
      ctx.ok();
      return true;
    }
    case T::checkChatInviteLink::ID: {
      const std::string &link = static_cast<T::checkChatInviteLink &>(f).invite_link_;
      if (has(link, "expired")) return ctx.error(400, "INVITE_HASH_EXPIRED"), true;
      if (has(link, "invalid")) return ctx.error(400, "INVITE_HASH_INVALID"), true;
      if (has(link, "empty")) return ctx.error(400, "INVITE_HASH_EMPTY"), true;
      if (has(link, "boom")) return ctx.error(500, "Telegram is down"), true;
      if (!has(link, "+") && !has(link, "joinchat/")) return ctx.error(400, "Wrong invite link"), true;
      auto x = mk<T::chatInviteLinkInfo>();
      x->title_ = "Invited group";
      x->member_count_ = 7;
      x->type_ = mk<T::inviteLinkChatTypeBasicGroup>();
      if (has(link, "member")) {
        x->chat_id_ = -6100;
        x->title_ = "Family";
      } else if (has(link, "preview")) {
        x->chat_id_ = S(6501);
        x->accessible_for_ = 3600;
        x->title_ = "Public channel";
        x->member_count_ = 99;
        x->type_ = mk<T::inviteLinkChatTypeChannel>();
      } else if (has(link, "newsuper")) {
        x->type_ = mk<T::inviteLinkChatTypeSupergroup>();
        x->member_count_ = 4000;
      } else if (has(link, "newchan")) {
        x->type_ = mk<T::inviteLinkChatTypeChannel>();
        x->title_ = "Invited channel";
        x->member_count_ = 1234;
      }
      ctx.reply(std::move(x));
      return true;
    }
    case T::joinChatByInviteLink::ID: {
      const std::string &link = static_cast<T::joinChatByInviteLink &>(f).invite_link_;
      if (has(link, "expired")) return ctx.error(400, "INVITE_HASH_EXPIRED"), true;
      if (has(link, "banned")) return ctx.error(400, "USER_BANNED_IN_CHANNEL"), true;
      if (has(link, "private")) return ctx.error(403, "CHANNEL_PRIVATE"), true;
      if (has(link, "toomany")) return ctx.error(400, "CHANNELS_TOO_MUCH"), true;
      if (has(link, "request")) return ctx.reply(mk<T::chatJoinResultRequestSent>()), true;
      if (has(link, "declined")) return ctx.reply(mk<T::chatJoinResultDeclined>()), true;
      if (has(link, "guard")) return ctx.reply(mk<T::chatJoinResultGuardBotApprovalRequired>()), true;
      C c = {.id = S(6600), .k = Super, .title = "Joined by link", .g = 6600, .main = true, .only_self = true, .members = 12, .last = 951};
      add(c);
      ctx.update(mk<T::updateNewChat>(mkchat(c)));
      ctx.reply(mk<T::chatJoinResultSuccess>(c.id));
      return true;
    }
    case T::joinChat::ID: {
      const int64_t id = static_cast<T::joinChat &>(f).chat_id_;
      switch (std::llabs(id) % 1000000000000LL) {
        case 6510: return ctx.error(400, "INVITE_REQUEST_SENT"), true;
        case 6511: return ctx.error(403, "CHANNEL_PRIVATE"), true;
        case 6512: return ctx.error(403, "USER_BANNED_IN_CHANNEL"), true;
        case 6513: return ctx.error(400, "CHANNELS_TOO_MUCH"), true;
        case 6514: return ctx.reply(mk<T::chatJoinResultRequestSent>()), true;
        case 6515: return ctx.reply(mk<T::chatJoinResultDeclined>()), true;
        default: break;
      }
      C c;
      if (find_chat(id, c)) {
        set_main(id, true);
        find_chat(id, c);
        ctx.update(mk<T::updateNewChat>(mkchat(c)));
      }
      ctx.reply(mk<T::chatJoinResultSuccess>(id));
      return true;
    }
    case T::getInternalLinkType::ID: {
      std::string u = static_cast<T::getInternalLinkType &>(f).link_;
      for (const char *scheme : {"https://", "http://"}) {
        if (u.rfind(scheme, 0) == 0) u.erase(0, strlen(scheme));
      }
      std::string rest;
      for (const char *host : {"t.me/", "telegram.me/", "telegram.dog/"}) {
        if (u.rfind(host, 0) == 0) rest = u.substr(strlen(host));
      }
      if (u.rfind("tg:join?invite=", 0) == 0) rest = "+" + u.substr(15);
      if (u.rfind("tg://resolve?domain=", 0) == 0) rest = u.substr(20);
      if (rest.empty()) return ctx.error(404, "Not a Telegram link"), true;
      if (rest[0] == '+' || rest.rfind("joinchat/", 0) == 0) {
        ctx.reply(mk<T::internalLinkTypeChatInvite>("https://t.me/+" + rest.substr(rest[0] == '+' ? 1 : 9)));
      } else if (has(rest, "?start=")) {
        ctx.reply(mk<T::internalLinkTypeBotStart>(rest.substr(0, rest.find('?')), "go", false));
      } else if (rest.rfind("addstickers/", 0) == 0) {
        ctx.reply(mk<T::internalLinkTypeStickerSet>());
      } else if (has(rest, "/")) {
        ctx.reply(mk<T::internalLinkTypeMessage>("https://t.me/" + rest));
      } else {
        ctx.reply(mk<T::internalLinkTypePublicChat>(rest, "", false, ""));
      }
      return true;
    }
    case T::searchPublicChat::ID: {
      const std::string u = lower(static_cast<T::searchPublicChat &>(f).username_);
      if (u == "flood") return ctx.error(429, "Too Many Requests: retry after 5"), true;
      if (u == "bad_name") return ctx.error(406, "USERNAME_INVALID"), true;
      if (u == "nobody_here") return ctx.error(404, "USERNAME_NOT_OCCUPIED"), true;
      if (u == "odd400") return ctx.error(400, "Something else"), true;
      for (const C &c : world()) {
        if (c.k != Secret && lower(c.uname) == u) {
          ctx.reply(mkchat(c));
          return true;
        }
      }
      if (u == "oldclub") {
        C c;
        find_chat(-6102, c);
        ctx.reply(mkchat(c));
        return true;
      }
      return ctx.error(400, "USERNAME_NOT_OCCUPIED"), true;
    }
    case T::getMessageLinkInfo::ID: {
      const std::string url = static_cast<T::getMessageLinkInfo &>(f).url_;
      const size_t at = url.find("t.me/");
      std::string path = at == std::string::npos ? "" : url.substr(at + 5);
      const std::string who = path.substr(0, path.find('/'));
      const int64_t msg = path.find('/') == std::string::npos ? 0 : atoll(path.substr(path.rfind('/') + 1).c_str());
      auto x = mk<T::messageLinkInfo>();
      if (who == "c") return ctx.reply(std::move(x)), true;  // a private link: no chat
      if (who == "flood") return ctx.error(500, "Telegram is down"), true;
      int64_t chat = 0;
      for (const C &c : world()) {
        if (c.k != Secret && lower(c.uname) == who) chat = c.id;
      }
      if (who == "ghost") chat = S(6998);
      if (!chat) return ctx.error(400, "USERNAME_NOT_OCCUPIED"), true;
      x->chat_id_ = chat;
      if (msg) x->message_ = fake::message(chat, msg, 6001, false, "text", "linked message");
      ctx.reply(std::move(x));
      return true;
    }
    case T::getTopChats::ID: {
      const Ids ids = top_of(*static_cast<T::getTopChats &>(f).category_);
      ctx.reply(chat_list(ids));
      return true;
    }
    case T::searchRecentlyFoundChats::ID: {
      auto &p = static_cast<T::searchRecentlyFoundChats &>(f);
      Ids ids;
      std::lock_guard<std::mutex> l(mu);
      for (int64_t id : recent) {
        C c;
        bool known = false;
        if (id > 0) {
          const U *u = user_of(id);
          known = u != nullptr;
          if (known) c = C{.id = id, .k = Priv, .user = id};
        } else {
          for (const C &x : chats) {
            if (x.id == id) c = x, known = true;
          }
        }
        if (!known || kind_ok(c, p.type_filter_.get())) ids.push_back(id);
      }
      ctx.reply(chat_list(ids));
      return true;
    }
    case T::addRecentlyFoundChat::ID: {
      const int64_t id = static_cast<T::addRecentlyFoundChat &>(f).chat_id_;
      C c;
      if (!find_chat(id, c)) return ctx.error(400, "Chat not found"), true;
      std::lock_guard<std::mutex> l(mu);
      recent.erase(std::remove(recent.begin(), recent.end(), id), recent.end());
      recent.insert(recent.begin(), id);
      ctx.ok();
      return true;
    }
    case T::clearRecentlyFoundChats::ID: {
      std::lock_guard<std::mutex> l(mu);
      recent.clear();
      ctx.ok();
      return true;
    }
    case T::searchChats::ID:
    case T::searchChatsOnServer::ID:
    case T::searchPublicChats::ID: {
      std::string q;
      const T::SearchChatTypeFilter *filter = nullptr;
      if (f.get_id() == T::searchChats::ID) q = static_cast<T::searchChats &>(f).query_, filter = static_cast<T::searchChats &>(f).type_filter_.get();
      if (f.get_id() == T::searchChatsOnServer::ID) q = static_cast<T::searchChatsOnServer &>(f).query_, filter = static_cast<T::searchChatsOnServer &>(f).type_filter_.get();
      if (f.get_id() == T::searchPublicChats::ID) q = static_cast<T::searchPublicChats &>(f).query_, filter = static_cast<T::searchPublicChats &>(f).type_filter_.get();
      if (f.get_id() == T::searchPublicChats::ID && q.size() < 3) return ctx.error(400, "QUERY_TOO_SHORT"), true;
      Ids ids;
      for (const C &c : world()) {
        const bool pick = f.get_id() == T::searchChats::ID ? c.main : f.get_id() == T::searchChatsOnServer::ID ? c.main || c.srv : !c.uname.empty();
        if (pick && kind_ok(c, filter) && matches(c, q)) ids.push_back(c.id);
      }
      ctx.reply(chat_list(ids));
      return true;
    }
    case T::searchMessages::ID: {
      auto &p = static_cast<T::searchMessages &>(f);
      if (p.query_ == "boom") return ctx.error(500, "Telegram is down"), true;
      std::vector<P<T::message>> v;
      std::string next;
      if (p.query_ == "hello" && p.offset_.empty()) {
        v.push_back(fake::message(-6100, 501, 6001, false, "text", "hello family"));
        v.push_back(fake::message(6001, 77, 6001, false, "text", "hello Dora"));
        v.push_back(fake::message(S(6300), 31, 6001, false, "photo", "hello photo"));
        v.push_back(fake::message(S(6998), 5, 6001, false, "text", "hello from nowhere"));
        v.push_back(fake::message(-6100, 502, kMe, true, "out", "hello from me"));
        v.push_back(nullptr);
        next = "n2";
      } else if (p.query_ == "hello" && p.offset_ == "n2") {
        v.push_back(fake::message(6001, 78, 6001, false, "text", "hello again"));
      } else if (p.query_ == "ghost") {
        v.push_back(fake::message(S(6998), 6, 6001, false, "text", "ghost"));
      }
      ctx.reply(mk<T::foundMessages>((int32_t)v.size(), std::move(v), next));
      return true;
    }
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  if (cmd == "pboot") {
    std::vector<P<T::accentColor>> colors;
    colors.push_back(mk<T::accentColor>(9, 4, std::vector<int32_t>(), std::vector<int32_t>(), 0));
    colors.push_back(mk<T::accentColor>(10, 5, std::vector<int32_t>(), std::vector<int32_t>(), 0));
    ctx.update(mk<T::updateAccentColors>(std::move(colors), std::vector<int32_t>()));
    for (const U &u : kUsers) ctx.update(mk<T::updateUser>(mkuser(u)));
    ctx.update(mk<T::updateSecretChat>(mk<T::secretChat>(6400, 6001, mk<T::secretChatStateReady>(), true, "", 101)));
    ctx.update(mk<T::updateSecretChat>(mk<T::secretChat>(6401, 6002, mk<T::secretChatStateClosed>(), true, "", 101)));
    for (const C &c : world()) {
      if (c.main) ctx.update(mk<T::updateNewChat>(mkchat(c)));
    }
  } else if (cmd == "pfail") {
    std::string req, msg;
    Fail x{1, 400, ""};
    in >> req >> x.nth >> x.code;
    std::getline(in, msg);
    x.message = msg.empty() ? msg : msg.substr(1);
    std::lock_guard<std::mutex> l(mu);
    fails[req] = x;
  } else if (cmd != "pack") {
    return false;
  }
  fprintf(stderr, "FAKE people ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command};

}  // namespace

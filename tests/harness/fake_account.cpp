// The fake TDLib's own account (privacy rules, two-step verification, the
// blocked people, the connected websites, the imported contacts, the sessions, our name, bio and photo). Ids 1000 to 1999 are
// sessions and 5000-odd websites, as the tables below say. State changes come from requests only; the stdin commands are
//   me <n>                          getMe answers as profile n (see kMe); 0 leaves it to the fake's own
//   topopt empty|true|false         the value of the option disable_top_chats
//   afail <key> <code> <message...> the next request named <key> (a request's name, or name/detail: a privacy setting's key) is
//                                   answered with this error; the key "all" fails every request of this group until aheal
//   aheal                           ends "all" and forgets the failures not used yet
//   apack                           nothing, only the ack
// Every command ends with the line "FAKE account ack <cmd>" on stderr, which the drive waits for before it goes on.
#include "fake.h"
#include "trace.h"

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
using Ids = std::vector<int64_t>;

constexpr int64_t kMe = 123456789012345LL;
constexpr int64_t S(int64_t n) { return -1000000000000LL - n; }

std::mutex mu;

struct Fail {
  int code;
  std::string message;
};
std::map<std::string, Fail> fails;  // a key's next request; "all" stays
bool failed(Ctx &ctx, const std::string &name, const std::string &detail = "") {
  std::lock_guard<std::mutex> l(mu);
  for (const std::string &key : {std::string("all"), name + (detail.empty() ? "" : "/" + detail), name}) {
    auto it = fails.find(key);
    if (it == fails.end()) continue;
    ctx.error(it->second.code, it->second.message);
    if (key != "all") fails.erase(it);
    return true;
  }
  return false;
}

// A privacy rule is its type and the ids it holds.
enum Rule { None, AllowAll, AllowContacts, AllowBots, AllowPremium, AllowUsers, AllowChats, RestrictAll, RestrictContacts, RestrictBots, RestrictUsers, RestrictChats };
struct R {
  Rule type;
  Ids ids;
};
using Rules = std::vector<R>;

const int32_t kSettingIds[] = {T::userPrivacySettingShowPhoneNumber::ID, T::userPrivacySettingAllowFindingByPhoneNumber::ID,
                               T::userPrivacySettingShowStatus::ID,      T::userPrivacySettingShowProfilePhoto::ID,
                               T::userPrivacySettingShowLinkInForwardedMessages::ID, T::userPrivacySettingAllowCalls::ID,
                               T::userPrivacySettingShowBirthdate::ID,   T::userPrivacySettingAutosaveGifts::ID,
                               T::userPrivacySettingShowBio::ID,         T::userPrivacySettingShowProfileAudio::ID,
                               T::userPrivacySettingAllowChatInvites::ID};
const char *const kSettingNames[] = {"phone", "phoneFind", "status", "photo", "forwards", "calls", "birthday", "gifts", "bio", "music", "invites"};
Rules rules[11] = {
    {{RestrictUsers, {6002}}, {AllowContacts, {}}},
    {{AllowAll, {}}},
    {{AllowUsers, {6001, 6003}}, {RestrictChats, {-6100}}, {RestrictAll, {}}},
    {{AllowChats, {-6100}}, {AllowAll, {}}},
    {},
    {{AllowBots, {}}, {RestrictBots, {}}, {AllowPremium, {}}},
    {{AllowUsers, {}}, {AllowContacts, {}}},
    {{RestrictContacts, {}}, {RestrictUsers, {}}, {RestrictChats, {}}, {AllowChats, {}}},
    {{None, {}}, {AllowAll, {}}},
    {{AllowPremium, {}}, {AllowAll, {}}},
    {{AllowChats, {-6100, -6101}}, {AllowContacts, {}}, {RestrictAll, {}}},
};

int setting_of(const T::UserPrivacySetting &s) {
  for (int i = 0; i < 11; i++) {
    if (kSettingIds[i] == s.get_id()) return i;
  }
  return -1;
}

P<T::UserPrivacySettingRule> mkrule(const R &r) {
  switch (r.type) {
    case AllowAll: return mk<T::userPrivacySettingRuleAllowAll>();
    case AllowContacts: return mk<T::userPrivacySettingRuleAllowContacts>();
    case AllowBots: return mk<T::userPrivacySettingRuleAllowBots>();
    case AllowPremium: return mk<T::userPrivacySettingRuleAllowPremiumUsers>();
    case AllowUsers: return mk<T::userPrivacySettingRuleAllowUsers>(Ids(r.ids));
    case AllowChats: return mk<T::userPrivacySettingRuleAllowChatMembers>(Ids(r.ids));
    case RestrictAll: return mk<T::userPrivacySettingRuleRestrictAll>();
    case RestrictContacts: return mk<T::userPrivacySettingRuleRestrictContacts>();
    case RestrictBots: return mk<T::userPrivacySettingRuleRestrictBots>();
    case RestrictUsers: return mk<T::userPrivacySettingRuleRestrictUsers>(Ids(r.ids));
    case RestrictChats: return mk<T::userPrivacySettingRuleRestrictChatMembers>(Ids(r.ids));
    default: return nullptr;
  }
}

R rule_of(const T::UserPrivacySettingRule &r) {
  switch (r.get_id()) {
    case T::userPrivacySettingRuleAllowAll::ID: return {AllowAll, {}};
    case T::userPrivacySettingRuleAllowContacts::ID: return {AllowContacts, {}};
    case T::userPrivacySettingRuleAllowBots::ID: return {AllowBots, {}};
    case T::userPrivacySettingRuleAllowPremiumUsers::ID: return {AllowPremium, {}};
    case T::userPrivacySettingRuleAllowUsers::ID: return {AllowUsers, static_cast<const T::userPrivacySettingRuleAllowUsers &>(r).user_ids_};
    case T::userPrivacySettingRuleAllowChatMembers::ID: return {AllowChats, static_cast<const T::userPrivacySettingRuleAllowChatMembers &>(r).chat_ids_};
    case T::userPrivacySettingRuleRestrictAll::ID: return {RestrictAll, {}};
    case T::userPrivacySettingRuleRestrictContacts::ID: return {RestrictContacts, {}};
    case T::userPrivacySettingRuleRestrictBots::ID: return {RestrictBots, {}};
    case T::userPrivacySettingRuleRestrictUsers::ID: return {RestrictUsers, static_cast<const T::userPrivacySettingRuleRestrictUsers &>(r).user_ids_};
    case T::userPrivacySettingRuleRestrictChatMembers::ID: return {RestrictChats, static_cast<const T::userPrivacySettingRuleRestrictChatMembers &>(r).chat_ids_};
    default: return {None, {}};
  }
}

struct Password {
  bool has = true, recovery = true;
  std::string hint = "pet", pending;
  int32_t reset = 1900000000;
} pw;

P<T::passwordState> pw_state() {
  return mk<T::passwordState>(pw.has, pw.hint, pw.recovery, false,
                              pw.pending.empty() ? nullptr : mk<T::emailAddressAuthenticationCodeInfo>(pw.pending, 6), "", pw.reset);
}

int32_t auto_delete = 86400, ttl_days = 180, imported = 7;
std::string top_option = "empty";

struct Site {
  int64_t id;
  const char *domain;
  int64_t bot;
  const char *browser, *platform;
  int32_t login, active;
  const char *ip, *location;
};
std::vector<Site> sites = {
    {5001, "example.org", 6004, "Chrome", "macOS", 1700000000, 1700000100, "1.2.3.4", "Rome, Italy"},
    {90071992547409930LL, "other.net", 6999, "Firefox", "Linux", 1700000200, 1700000300, "::1", ""},
    {5003, "third.io", 0, "", "", 0, 0, "", ""},
};

struct Sess {
  int64_t id;
  bool current, password_pending, unconfirmed, official;
  const char *app, *version, *device, *platform, *system, *ip, *location;
  int32_t login, active;
};
std::vector<Sess> sessions = {
    {1001, false, false, false, true, "Telegram Desktop", "5.1", "PC 64bit", "Windows", "10", "9.9.9.9", "Paris, France", 1690000000, 1700000500},
    {1002, true, false, false, false, "Tengram", "1.0.6", "BlackBerry Classic", "BlackBerry 10", "10.3.3", "1.1.1.1", "Milan, Italy", 1680000000, 1700000100},
    {1003, false, false, false, true, "Telegram Android", "10.0", "Pixel 8", "Android", "14", "", "", 1691000000, 1700000500},
    {1004, false, true, true, false, "Unknown app", "", "", "", "", "8.8.8.8", "", 1700000800, 1700000900},
};
P<T::session> mksession(const Sess &s) {
  return mk<T::session>(s.id, s.current, s.password_pending, s.unconfirmed, true, true, nullptr, 2040, s.app, s.version, s.official, s.device, s.platform,
                        s.system, s.login, s.active, s.ip, s.location);
}

// the people on the block list: users (positive) and chats; 0 is a hole in the list; the rest are users nobody knows
Ids blocked_ids() {
  Ids v = {6002, S(6200), 6001, 0, 6003, 6004, 6005, S(6998), 6999, 6008};
  for (int64_t i = 0; v.size() < 75; i++) v.push_back(7001 + i);
  return v;
}

// profile n of getMe
struct Me {
  int64_t id = kMe;
  std::string first, last, phone;
  int64_t photo = 0;  // the photo's id, 0 none
  int big = 0;        // its big file; 9500 is here already
};
int me_mode = 0;
Me me;
void set_me(int n) {
  me_mode = n;
  me = Me();
  switch (n) {
    case 1: me.first = "Ann"; me.last = "Brown"; me.phone = "390000000"; me.photo = 4001; me.big = 9500; break;
    case 2: me.first = "Ann"; me.photo = 4002; me.big = 9501; break;
    case 3: me.id = 6002; me.first = "bob"; me.last = "Bell"; me.photo = 4003; me.big = 999; break;
    case 4: me.first = "Ann"; me.photo = 4004; me.big = 998; break;
    case 5: me.first = "Ann"; me.phone = "390000000"; break;
    default: break;
  }
}

bool request(T::Function &f, Ctx &ctx) {
  switch (f.get_id()) {
    case T::getMe::ID: {
      {
        std::lock_guard<std::mutex> l(mu);
        if (me_mode == 0) return false;
      }
      if (failed(ctx, "getMe")) return true;
      std::lock_guard<std::mutex> l(mu);
      auto u = mk<T::user>();
      u->id_ = me.id;
      u->first_name_ = me.first;
      u->last_name_ = me.last;
      u->phone_number_ = me.phone;
      if (me.photo) {
        u->profile_photo_ = mk<T::profilePhoto>(me.photo, fake::file(9510, 100, false),
                                               me.big == 9500 ? fake::file(9500, 5000, true, "/files/me9500.jpg") : fake::file(me.big, 5000, false), nullptr, false, false);
      }
      ctx.reply(std::move(u));
      return true;
    }
    case T::setName::ID: {
      if (failed(ctx, "setName")) return true;
      auto &p = static_cast<T::setName &>(f);
      std::lock_guard<std::mutex> l(mu);
      me.first = p.first_name_;
      me.last = p.last_name_;
      ctx.ok();
      return true;
    }
    case T::setBio::ID:
      if (!failed(ctx, "setBio")) ctx.ok();
      return true;
    case T::setProfilePhoto::ID: {
      if (failed(ctx, "setProfilePhoto")) return true;
      std::lock_guard<std::mutex> l(mu);
      me.photo = 4100;
      me.big = 9500;
      ctx.ok();
      return true;
    }
    case T::deleteProfilePhoto::ID: {
      if (failed(ctx, "deleteProfilePhoto")) return true;
      std::lock_guard<std::mutex> l(mu);
      me.photo = 0;
      ctx.ok();
      return true;
    }
    case T::getUserPrivacySettingRules::ID: {
      const int i = setting_of(*static_cast<T::getUserPrivacySettingRules &>(f).setting_);
      if (i < 0) return false;
      if (failed(ctx, "getUserPrivacySettingRules", kSettingNames[i])) return true;
      std::vector<P<T::UserPrivacySettingRule>> out;
      {
        std::lock_guard<std::mutex> l(mu);
        for (const R &r : rules[i]) out.push_back(mkrule(r));
      }
      ctx.reply(mk<T::userPrivacySettingRules>(std::move(out)));
      return true;
    }
    case T::setUserPrivacySettingRules::ID: {
      auto &p = static_cast<T::setUserPrivacySettingRules &>(f);
      const int i = setting_of(*p.setting_);
      if (i < 0) return false;
      if (failed(ctx, "setUserPrivacySettingRules", kSettingNames[i])) return true;
      Rules next;
      for (auto &r : p.rules_->rules_) next.push_back(rule_of(*r));
      std::lock_guard<std::mutex> l(mu);
      rules[i] = next;
      ctx.ok();
      return true;
    }
    case T::getPasswordState::ID: {
      if (failed(ctx, "getPasswordState")) return true;
      std::lock_guard<std::mutex> l(mu);
      ctx.reply(pw_state());
      return true;
    }
    case T::setPassword::ID: {
      if (failed(ctx, "setPassword")) return true;
      auto &p = static_cast<T::setPassword &>(f);
      std::lock_guard<std::mutex> l(mu);
      pw.has = !p.new_password_.empty();
      pw.hint = p.new_hint_;
      if (!pw.has) pw.recovery = false;
      // an e-mail is not applied until its code comes: TDLib answers EMAIL_UNCONFIRMED with the state
      pw.pending = p.set_recovery_email_address_ && !p.new_recovery_email_address_.empty() ? "n***@example.com" : "";
      ctx.reply(pw_state());
      return true;
    }
    case T::setRecoveryEmailAddress::ID: {
      if (failed(ctx, "setRecoveryEmailAddress")) return true;
      std::lock_guard<std::mutex> l(mu);
      pw.pending = "r***@example.com";
      ctx.reply(pw_state());
      return true;
    }
    case T::checkRecoveryEmailAddressCode::ID: {
      if (failed(ctx, "checkRecoveryEmailAddressCode")) return true;
      auto &p = static_cast<T::checkRecoveryEmailAddressCode &>(f);
      std::lock_guard<std::mutex> l(mu);
      if (p.code_ != "00000") {  // any other code is the right one
        pw.pending.clear();
        pw.recovery = true;
      }
      ctx.reply(pw_state());
      return true;
    }
    case T::resendRecoveryEmailAddressCode::ID: {
      if (failed(ctx, "resendRecoveryEmailAddressCode")) return true;
      std::lock_guard<std::mutex> l(mu);
      pw.pending = "s***@example.com";
      ctx.reply(pw_state());
      return true;
    }
    case T::getDefaultMessageAutoDeleteTime::ID: {
      if (failed(ctx, "getDefaultMessageAutoDeleteTime")) return true;
      std::lock_guard<std::mutex> l(mu);
      ctx.reply(mk<T::messageAutoDeleteTime>(auto_delete));
      return true;
    }
    case T::setDefaultMessageAutoDeleteTime::ID: {
      if (failed(ctx, "setDefaultMessageAutoDeleteTime")) return true;
      std::lock_guard<std::mutex> l(mu);
      auto_delete = static_cast<T::setDefaultMessageAutoDeleteTime &>(f).message_auto_delete_time_->time_;
      ctx.ok();
      return true;
    }
    case T::getAccountTtl::ID: {
      if (failed(ctx, "getAccountTtl")) return true;
      std::lock_guard<std::mutex> l(mu);
      ctx.reply(mk<T::accountTtl>(ttl_days));
      return true;
    }
    case T::setAccountTtl::ID: {
      if (failed(ctx, "setAccountTtl")) return true;
      std::lock_guard<std::mutex> l(mu);
      ttl_days = static_cast<T::setAccountTtl &>(f).ttl_->days_;
      ctx.ok();
      return true;
    }
    case T::getOption::ID: {
      if (static_cast<T::getOption &>(f).name_ != "disable_top_chats") return false;
      if (failed(ctx, "getOption")) return true;
      std::lock_guard<std::mutex> l(mu);
      if (top_option == "empty") ctx.reply(mk<T::optionValueEmpty>());
      else ctx.reply(mk<T::optionValueBoolean>(top_option == "true"));
      return true;
    }
    case T::getBlockedMessageSenders::ID: {
      if (failed(ctx, "getBlockedMessageSenders")) return true;
      auto &p = static_cast<T::getBlockedMessageSenders &>(f);
      const Ids all = blocked_ids();
      std::vector<P<T::MessageSender>> page;
      for (size_t i = p.offset_; i < all.size() && static_cast<int>(page.size()) < p.limit_; i++) {
        if (all[i] == 0) page.push_back(nullptr);
        else if (all[i] < 0) page.push_back(mk<T::messageSenderChat>(all[i]));
        else page.push_back(mk<T::messageSenderUser>(all[i]));
      }
      ctx.reply(mk<T::messageSenders>(static_cast<int32_t>(all.size()), std::move(page)));
      return true;
    }
    case T::getConnectedWebsites::ID: {
      if (failed(ctx, "getConnectedWebsites")) return true;
      std::vector<P<T::connectedWebsite>> out;
      std::lock_guard<std::mutex> l(mu);
      for (const Site &s : sites) out.push_back(mk<T::connectedWebsite>(s.id, s.domain, s.bot, s.browser, s.platform, s.login, s.active, s.ip, s.location));
      out.push_back(nullptr);
      ctx.reply(mk<T::connectedWebsites>(std::move(out)));
      return true;
    }
    case T::disconnectWebsite::ID: {
      if (failed(ctx, "disconnectWebsite")) return true;
      const int64_t id = static_cast<T::disconnectWebsite &>(f).website_id_;
      std::lock_guard<std::mutex> l(mu);
      for (auto it = sites.begin(); it != sites.end(); ++it) {
        if (it->id == id) {
          sites.erase(it);
          ctx.ok();
          return true;
        }
      }
      ctx.error(400, "WEBSITE_NOT_FOUND");
      return true;
    }
    case T::disconnectAllWebsites::ID: {
      if (failed(ctx, "disconnectAllWebsites")) return true;
      std::lock_guard<std::mutex> l(mu);
      sites.clear();
      ctx.ok();
      return true;
    }
    case T::deleteSavedOrderInfo::ID:
      if (!failed(ctx, "deleteSavedOrderInfo")) ctx.ok();
      return true;
    case T::deleteSavedCredentials::ID:
      if (!failed(ctx, "deleteSavedCredentials")) ctx.ok();
      return true;
    case T::clearImportedContacts::ID: {
      if (failed(ctx, "clearImportedContacts")) return true;
      std::lock_guard<std::mutex> l(mu);
      imported = 0;
      ctx.ok();
      return true;
    }
    case T::getImportedContactCount::ID: {
      if (failed(ctx, "getImportedContactCount")) return true;
      std::lock_guard<std::mutex> l(mu);
      ctx.reply(mk<T::count>(imported));
      return true;
    }
    case T::searchUserByPhoneNumber::ID: {  // +39 999 111: nobody at the import (a 999), a contact by now
      if (failed(ctx, "searchUserByPhoneNumber")) return true;
      auto &p = static_cast<T::searchUserByPhoneNumber &>(f);
      if (p.phone_number_ == "39999111" || (p.phone_number_ == "393331234567" && !p.only_local_) || p.phone_number_ == "39061234567") {
        auto u = mk<T::user>();
        u->id_ = 1;
        ctx.reply(std::move(u));
      } else {
        ctx.error(404, "Not Found");
      }
      return true;
    }
    case T::getPhoneNumberInfo::ID: {
      if (failed(ctx, "getPhoneNumberInfo")) return true;
      auto &p = static_cast<T::getPhoneNumberInfo &>(f);
      auto info = mk<T::phoneNumberInfo>();
      if (p.phone_number_prefix_.rfind("39", 0) == 0) {
        info->country_ = mk<T::countryInfo>();
        info->country_calling_code_ = "39";
      }
      ctx.reply(std::move(info));
      return true;
    }
    case T::changeImportedContacts::ID: {
      if (failed(ctx, "changeImportedContacts")) return true;
      auto &p = static_cast<T::changeImportedContacts &>(f);
      Ids users;
      std::vector<int32_t> importers;
      int found = 0;
      for (size_t i = 0; i < p.contacts_.size(); i++) {
        const bool member = p.contacts_[i]->phone_number_.find("999") == std::string::npos;  // such a number is nobody's
        users.push_back(member ? 6001 + static_cast<int64_t>(i) : 0);
        importers.push_back(0);
        found += member;
      }
      std::lock_guard<std::mutex> l(mu);
      imported = found;
      ctx.reply(mk<T::importedContacts>(std::move(users), std::move(importers)));
      return true;
    }
    case T::getActiveSessions::ID: {
      if (failed(ctx, "getActiveSessions")) return true;
      std::vector<P<T::session>> out;
      std::lock_guard<std::mutex> l(mu);
      for (const Sess &s : sessions) out.push_back(mksession(s));
      out.push_back(nullptr);
      ctx.reply(mk<T::sessions>(std::move(out), 180));
      return true;
    }
    case T::terminateSession::ID: {
      if (failed(ctx, "terminateSession")) return true;
      const int64_t id = static_cast<T::terminateSession &>(f).session_id_;
      std::lock_guard<std::mutex> l(mu);
      for (auto it = sessions.begin(); it != sessions.end(); ++it) {
        if (it->id == id && !it->current) {
          sessions.erase(it);
          ctx.ok();
          return true;
        }
      }
      ctx.error(400, "SESSION_ID_INVALID");
      return true;
    }
    case T::terminateAllOtherSessions::ID: {
      if (failed(ctx, "terminateAllOtherSessions")) return true;
      std::lock_guard<std::mutex> l(mu);
      for (auto it = sessions.begin(); it != sessions.end();) it = it->current ? it + 1 : sessions.erase(it);
      ctx.ok();
      return true;
    }
    case T::confirmQrCodeAuthentication::ID: {
      if (failed(ctx, "confirmQrCodeAuthentication")) return true;
      auto &p = static_cast<T::confirmQrCodeAuthentication &>(f);
      if (p.link_.find("expired") != std::string::npos) return ctx.error(400, "AUTH_TOKEN_EXPIRED"), true;
      Sess s = {1005, false, false, false, true, "Tengram Desktop", "2.0", "Mac", "macOS", "15", "5.5.5.5", "Berlin, Germany", 1700001000, 1700001000};
      std::lock_guard<std::mutex> l(mu);
      sessions.push_back(s);
      ctx.reply(mksession(s));
      return true;
    }
    default:
      return false;
  }
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  if (cmd == "me") {
    int n = 0;
    in >> n;
    std::lock_guard<std::mutex> l(mu);
    set_me(n);
  } else if (cmd == "topopt") {
    std::string v;
    in >> v;
    std::lock_guard<std::mutex> l(mu);
    top_option = v;
  } else if (cmd == "afail") {
    std::string key, msg;
    Fail x{400, ""};
    in >> key >> x.code;
    std::getline(in, msg);
    x.message = msg.empty() ? msg : msg.substr(1);
    std::lock_guard<std::mutex> l(mu);
    fails[key] = x;
  } else if (cmd == "ring" || cmd == "ringoff") {  // an incoming call from a user, and its end
    int64_t user = 0;
    in >> user;
    auto c = mk<T::call>();
    c->id_ = 1;
    c->user_id_ = user;
    if (cmd == "ring") {
      c->state_ = mk<T::callStatePending>(true, true);
    } else {
      c->state_ = mk<T::callStateDiscarded>();
    }
    ctx.update(mk<T::updateCall>(std::move(c)));
  } else if (cmd == "aheal") {
    std::lock_guard<std::mutex> l(mu);
    fails.clear();
  } else if (cmd != "apack") {
    return false;
  }
  fprintf(stderr, "FAKE account ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command};

}  // namespace

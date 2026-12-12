// The fake TDLib's chat folders (updateChatFolders, getChatFolder, create/edit/delete/reorder, the pins and reading of a folder's
// list, the invite links and the addlist links) and the chats and users the folders' rule is tried on. FAKE_FOLDERS=1 makes two
// folders at start (the update comes before getMe's answer, with our own user, as TDLib sends them). The stdin commands, each
// answered by the line "FAKE folders ack <cmd>" on stderr:
//   fset <id> <name> [pin=a,b] [inc=..] [exc=..] [kinds=contacts,nonContacts,bots,groups,channels] [ex=muted,read,archived]
//        [color=n] [icon=Name] [share] [links] [animate]   a folder (a new one or the same id again), then updateChatFolders
//   fdel <id>   fsame   fmain <pos>   ftags <0|1>   fpremium <0|1>   fresend   (the same update again)
//   fchat <id> <private|group|channel|secret|bot> <title> [unread=n] [mention=n] [muted] [archive] [marked] [user=id]
//   fuser <id> <contact|non|bot|me>      the user a private chat is with
//   fnew <folder> <chats...>             chats the folder's owner added since we joined
//   ffail <Request> <code> <message...>  the next request of that name fails
#include "fake.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace {

namespace T = td::td_api;
using fake::Ctx;
template <class X> using P = T::object_ptr<X>;
template <class X, class... A> P<X> mk(A &&...a) { return T::make_object<X>(std::forward<A>(a)...); }
using Ids = std::vector<int64_t>;

constexpr int64_t kMe = 123456789012345LL;  // fake_client.cpp's getMe

struct Folder {
  int id = 0;
  std::string name, icon;  // icon "": null
  int color = -1;
  bool animate = false, emoji = false, shareable = false, links = false;  // emoji: the name holds a custom emoji entity
  Ids pinned, included, excluded;
  bool sw[8] = {};  // contacts, non_contacts, bots, groups, channels, muted, read, archived
};
struct Link {
  std::string url, name;
  Ids chats;
};

std::mutex mu;
std::vector<Folder> folders;
int main_pos = 0, next_id = 2;
bool tags = false, premium = false, ready_sent = false;
std::map<int, std::vector<Link>> links;
std::map<int, Ids> news;
std::map<std::string, std::pair<int, std::string>> fails;
int spare = 0;  // numbers the invite links

bool failed(Ctx &ctx, const char *name) {
  auto it = fails.find(name);
  if (it == fails.end()) return false;
  ctx.error(it->second.first, it->second.second);
  fails.erase(it);
  return true;
}

Folder *find(int id) {
  for (Folder &f : folders) if (f.id == id) return &f;
  return nullptr;
}
bool has(const Ids &v, int64_t x) { return std::find(v.begin(), v.end(), x) != v.end(); }
void drop(Ids &v, int64_t x) { v.erase(std::remove(v.begin(), v.end(), x), v.end()); }

P<T::chatFolderName> name_of(const Folder &f) {
  std::vector<P<T::textEntity>> es;
  if (f.emoji) es.push_back(mk<T::textEntity>(0, 1, mk<T::textEntityTypeCustomEmoji>(5)));
  return mk<T::chatFolderName>(mk<T::formattedText>(f.name, std::move(es)), f.animate);
}
P<T::chatFolderInfo> info_of(const Folder &f) {
  return mk<T::chatFolderInfo>(f.id, name_of(f), f.icon.empty() ? nullptr : mk<T::chatFolderIcon>(f.icon), f.color, f.shareable, f.links);
}
P<T::chatFolder> object_of(const Folder &f) {
  return mk<T::chatFolder>(name_of(f), f.icon.empty() ? nullptr : mk<T::chatFolderIcon>(f.icon), f.color, f.shareable, Ids(f.pinned),
                           Ids(f.included), Ids(f.excluded), f.sw[5], f.sw[6], f.sw[7], f.sw[0], f.sw[1], f.sw[2], f.sw[3], f.sw[4]);
}
void take(Folder &f, T::chatFolder &o) {
  f.name = o.name_ && o.name_->text_ ? o.name_->text_->text_ : "";
  f.animate = o.name_ && o.name_->animate_custom_emoji_;
  f.emoji = o.name_ && o.name_->text_ && !o.name_->text_->entities_.empty();
  f.icon = o.icon_ ? o.icon_->name_ : "";
  f.color = o.color_id_;
  f.shareable = o.is_shareable_;
  f.pinned = o.pinned_chat_ids_;
  f.included = o.included_chat_ids_;
  f.excluded = o.excluded_chat_ids_;
  const bool on[8] = {o.include_contacts_, o.include_non_contacts_, o.include_bots_, o.include_groups_, o.include_channels_,
                      o.exclude_muted_, o.exclude_read_, o.exclude_archived_};
  std::copy(on, on + 8, f.sw);
}
P<T::updateChatFolders> update_of() {
  std::vector<P<T::chatFolderInfo>> infos;
  for (const Folder &f : folders) infos.push_back(info_of(f));
  return mk<T::updateChatFolders>(std::move(infos), main_pos, tags);
}
// 1 to 12 characters (UTF-8 lead bytes), as Telegram's rule.
const char *refuse(const Folder &f) {
  size_t chars = 0;
  for (unsigned char ch : f.name) chars += (ch & 0xC0) != 0x80;
  if (chars < 1 || chars > 12) return "Chat folder title is invalid";
  if (f.color != -1 && !premium) return "Can't set a folder's color without Telegram Premium";
  return nullptr;
}
P<T::chats> chats_of(const Ids &v) { return mk<T::chats>(static_cast<int32_t>(v.size()), Ids(v)); }
P<T::chatFolderInviteLink> link_of(const Link &l) { return mk<T::chatFolderInviteLink>(l.url, l.name, Ids(l.chats)); }

int folder_of(const T::ChatList *l) { return l && l->get_id() == T::chatListFolder::ID ? static_cast<const T::chatListFolder *>(l)->chat_folder_id_ : 0; }

std::vector<std::string> split(const std::string &s, char sep) {
  std::vector<std::string> out;
  size_t at = 0;
  while (at <= s.size()) {
    size_t end = s.find(sep, at);
    if (end == std::string::npos) end = s.size();
    if (end > at) out.push_back(s.substr(at, end - at));
    at = end + 1;
  }
  return out;
}
Ids ids_of(const std::string &s) {
  Ids v;
  for (const std::string &p : split(s, ',')) v.push_back(atoll(p.c_str()));
  return v;
}

void scenario() {
  Folder w;
  w.id = 2;
  w.name = "Work";
  w.icon = "Work";
  w.pinned = {2};
  w.included = {1};
  w.excluded = {3};
  w.sw[0] = w.sw[3] = true;
  Folder r;
  r.id = 3;
  r.name = "Reading";
  r.color = 3;
  r.sw[4] = true;
  folders = {w, r};
  next_id = 4;
}

// The request group. Listed in fake_client.cpp's group_first for the ones its own cases would take.
bool request(T::Function &f, Ctx &ctx) {
  std::lock_guard<std::mutex> l(mu);
  switch (f.get_id()) {
    case T::getMe::ID: {  // the folders and our own user come before the answer, as they come at TDLib's start
      if (!getenv("FAKE_FOLDERS") || ready_sent) return false;
      ready_sent = true;
      if (folders.empty()) scenario();
      auto me = mk<T::user>();
      me->id_ = kMe;
      me->first_name_ = "Ann";
      ctx.update(mk<T::updateUser>(std::move(me)));
      ctx.update(update_of());
      return false;
    }
    case T::downloadFile::ID: {  // the files of the topics' custom emoji (fake_topics.cpp), here because this group is asked first
      auto &p = static_cast<T::downloadFile &>(f);
      if (!p.synchronous_ || p.file_id_ < 9201 || p.file_id_ > 9203) return false;
      fake::mark_downloaded(p.file_id_);
      ctx.reply(fake::file(p.file_id_, 20000, true, "/files/emoji" + std::to_string(p.file_id_)));
      return true;
    }
    case T::getChatFolder::ID: {
      if (failed(ctx, "getChatFolder")) return true;
      Folder *x = find(static_cast<T::getChatFolder &>(f).chat_folder_id_);
      if (x) ctx.reply(object_of(*x)); else ctx.error(404, "Not Found");
      return true;
    }
    case T::createChatFolder::ID: {
      if (failed(ctx, "createChatFolder")) return true;
      Folder n;
      take(n, *static_cast<T::createChatFolder &>(f).folder_);
      if (const char *why = refuse(n)) return ctx.error(400, why), true;
      if (folders.size() >= 30) return ctx.error(400, "The maximum number of chat folders exceeded"), true;
      n.id = next_id++;
      n.shareable = false;
      folders.push_back(n);
      ctx.reply(info_of(n));
      ctx.update(update_of());
      return true;
    }
    case T::editChatFolder::ID: {
      if (failed(ctx, "editChatFolder")) return true;
      auto &p = static_cast<T::editChatFolder &>(f);
      Folder *x = find(p.chat_folder_id_);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      Folder n = *x;
      take(n, *p.folder_);
      if (const char *why = refuse(n)) return ctx.error(400, why), true;
      *x = n;
      ctx.reply(info_of(n));
      ctx.update(update_of());
      return true;
    }
    case T::deleteChatFolder::ID: {
      auto &p = static_cast<T::deleteChatFolder &>(f);
      if (!find(p.chat_folder_id_)) return ctx.error(400, "Chat folder not found"), true;
      folders.erase(std::remove_if(folders.begin(), folders.end(), [&](const Folder &x) { return x.id == p.chat_folder_id_; }), folders.end());
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::getChatFolderChatsToLeave::ID: {
      Folder *x = find(static_cast<T::getChatFolderChatsToLeave &>(f).chat_folder_id_);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      Ids v = x->pinned;
      v.insert(v.end(), x->included.begin(), x->included.end());
      ctx.reply(chats_of(v));
      return true;
    }
    case T::reorderChatFolders::ID: {
      auto &p = static_cast<T::reorderChatFolders &>(f);
      std::vector<int32_t> want = p.chat_folder_ids_, have;
      for (const Folder &x : folders) have.push_back(x.id);
      std::sort(want.begin(), want.end());
      std::sort(have.begin(), have.end());
      if (want != have) return ctx.error(400, "Wrong chat folder identifiers specified"), true;
      if (p.main_chat_list_position_ != 0 && !premium) return ctx.error(400, "Premium is needed to move the main list"), true;
      std::vector<Folder> sorted;
      for (int32_t id : p.chat_folder_ids_) sorted.push_back(*find(id));
      folders = sorted;
      main_pos = p.main_chat_list_position_;
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::toggleChatFolderTags::ID: {
      if (!premium) return ctx.error(400, "Premium is needed for folder tags"), true;
      tags = static_cast<T::toggleChatFolderTags &>(f).are_tags_enabled_;
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::getRecommendedChatFolders::ID: {
      std::vector<P<T::recommendedChatFolder>> v;
      for (const char *name : {"Bots", "Unread"}) {
        Folder x;
        x.name = name;
        x.sw[2] = std::string(name) == "Bots";
        x.sw[6] = std::string(name) == "Unread";
        v.push_back(mk<T::recommendedChatFolder>(object_of(x), std::string("All ") + name));
      }
      ctx.reply(mk<T::recommendedChatFolders>(std::move(v)));
      return true;
    }
    case T::addChatToList::ID: {
      auto &p = static_cast<T::addChatToList &>(f);
      const int id = folder_of(p.chat_list_.get());
      if (!id) return false;
      Folder *x = find(id);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      drop(x->excluded, p.chat_id_);
      if (!has(x->pinned, p.chat_id_) && !has(x->included, p.chat_id_)) x->included.push_back(p.chat_id_);
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::toggleChatIsPinned::ID: {
      auto &p = static_cast<T::toggleChatIsPinned &>(f);
      const int id = folder_of(p.chat_list_.get());
      if (!id) return false;
      Folder *x = find(id);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      if (p.is_pinned_) {
        if (!has(x->pinned, p.chat_id_) && x->pinned.size() >= 3) return ctx.error(400, "Maximum number of pinned chats exceeded"), true;
        drop(x->included, p.chat_id_);
        drop(x->pinned, p.chat_id_);
        x->pinned.insert(x->pinned.begin(), p.chat_id_);
      } else if (has(x->pinned, p.chat_id_)) {
        drop(x->pinned, p.chat_id_);
        x->included.insert(x->included.begin(), p.chat_id_);
      }
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::setPinnedChats::ID: {
      auto &p = static_cast<T::setPinnedChats &>(f);
      const int id = folder_of(p.chat_list_.get());
      if (!id) return false;
      Folder *x = find(id);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      if (p.chat_ids_.size() > 3) return ctx.error(400, "Maximum number of pinned chats exceeded"), true;
      for (int64_t c : p.chat_ids_) drop(x->included, c);
      for (int64_t c : x->pinned) if (!has(p.chat_ids_, c)) x->included.push_back(c);
      x->pinned = p.chat_ids_;
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::readChatList::ID: {
      const int id = folder_of(static_cast<T::readChatList &>(f).chat_list_.get());
      if (!id) return false;
      if (!find(id)) return ctx.error(400, "Chat folder not found"), true;
      ctx.ok();
      return true;
    }
    case T::getChatListsToAddChat::ID: {
      const int64_t chat = static_cast<T::getChatListsToAddChat &>(f).chat_id_;
      std::vector<P<T::ChatList>> v;
      v.push_back(mk<T::chatListMain>());
      v.push_back(mk<T::chatListArchive>());
      for (const Folder &x : folders) if (!has(x.pinned, chat) && !has(x.included, chat)) v.push_back(mk<T::chatListFolder>(x.id));
      ctx.reply(mk<T::chatLists>(std::move(v)));
      return true;
    }
    case T::getChatsForChatFolderInviteLink::ID: {
      Folder *x = find(static_cast<T::getChatsForChatFolderInviteLink &>(f).chat_folder_id_);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      Ids v = x->pinned;
      v.insert(v.end(), x->included.begin(), x->included.end());
      ctx.reply(chats_of(v));
      return true;
    }
    case T::getChatFolderInviteLinks::ID: {
      const int id = static_cast<T::getChatFolderInviteLinks &>(f).chat_folder_id_;
      if (!find(id)) return ctx.error(400, "Chat folder not found"), true;
      std::vector<P<T::chatFolderInviteLink>> v;
      for (const Link &k : links[id]) v.push_back(link_of(k));
      ctx.reply(mk<T::chatFolderInviteLinks>(std::move(v)));
      return true;
    }
    case T::createChatFolderInviteLink::ID: {
      auto &p = static_cast<T::createChatFolderInviteLink &>(f);
      Folder *x = find(p.chat_folder_id_);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      Link k{"https://t.me/addlist/mine" + std::to_string(++spare), p.name_, p.chat_ids_};
      links[x->id].push_back(k);
      x->shareable = x->links = true;
      ctx.reply(link_of(k));
      ctx.update(update_of());
      return true;
    }
    case T::editChatFolderInviteLink::ID: {
      auto &p = static_cast<T::editChatFolderInviteLink &>(f);
      for (Link &k : links[p.chat_folder_id_]) {
        if (k.url != p.invite_link_) continue;
        k.name = p.name_;
        k.chats = p.chat_ids_;
        ctx.reply(link_of(k));
        return true;
      }
      ctx.error(400, "INVITE_SLUG_INVALID");
      return true;
    }
    case T::deleteChatFolderInviteLink::ID: {
      auto &p = static_cast<T::deleteChatFolderInviteLink &>(f);
      auto &v = links[p.chat_folder_id_];
      const size_t before = v.size();
      v.erase(std::remove_if(v.begin(), v.end(), [&](const Link &k) { return k.url == p.invite_link_; }), v.end());
      if (v.size() == before) return ctx.error(400, "INVITE_SLUG_INVALID"), true;
      if (Folder *x = find(p.chat_folder_id_)) {
        x->links = !v.empty();
        ctx.update(update_of());
      }
      ctx.ok();
      return true;
    }
    case T::getInternalLinkType::ID: {
      const std::string &url = static_cast<T::getInternalLinkType &>(f).link_;
      if (url.find("/addlist/") == std::string::npos) return false;
      ctx.reply(mk<T::internalLinkTypeChatFolderInvite>(url));
      return true;
    }
    case T::checkChatFolderInviteLink::ID: {
      const std::string &url = static_cast<T::checkChatFolderInviteLink &>(f).invite_link_;
      if (url.find("bad") != std::string::npos) return ctx.error(400, "INVITE_SLUG_EXPIRED"), true;
      if (failed(ctx, "checkChatFolderInviteLink")) return true;
      Folder shown;
      shown.id = url.find("have") != std::string::npos && find(2) ? 2 : 0;
      shown.name = shown.id ? find(2)->name : "Shared";
      shown.shareable = true;
      ctx.reply(mk<T::chatFolderInviteLinkInfo>(info_of(shown), Ids{3}, Ids{1, 2}));
      return true;
    }
    case T::addChatFolderByInviteLink::ID: {
      auto &p = static_cast<T::addChatFolderByInviteLink &>(f);
      if (p.invite_link_.find("bad") != std::string::npos) return ctx.error(400, "INVITE_SLUG_EXPIRED"), true;
      Folder n;
      n.id = next_id++;
      n.name = "Shared";
      n.shareable = true;
      n.included = p.chat_ids_;
      folders.push_back(n);
      news[n.id] = {};
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    case T::getChatFolderNewChats::ID: {
      const int id = static_cast<T::getChatFolderNewChats &>(f).chat_folder_id_;
      if (!find(id)) return ctx.error(400, "Chat folder not found"), true;
      ctx.reply(chats_of(news[id]));
      return true;
    }
    case T::processChatFolderNewChats::ID: {
      auto &p = static_cast<T::processChatFolderNewChats &>(f);
      Folder *x = find(p.chat_folder_id_);
      if (!x) return ctx.error(400, "Chat folder not found"), true;
      for (int64_t c : p.added_chat_ids_) if (!has(x->included, c)) x->included.push_back(c);
      news[x->id].clear();
      ctx.ok();
      ctx.update(update_of());
      return true;
    }
    default:
      return false;
  }
}

P<T::chat> chat_of(int64_t id, const std::string &kind, const std::string &title, std::istringstream &in) {
  int unread = 1, mention = 0;
  bool muted = false, archive = false, marked = false;
  int64_t user = id;
  for (std::string o; in >> o;) {
    if (o.rfind("unread=", 0) == 0) unread = atoi(o.c_str() + 7);
    else if (o.rfind("mention=", 0) == 0) mention = atoi(o.c_str() + 8);
    else if (o.rfind("user=", 0) == 0) user = atoll(o.c_str() + 5);
    else if (o == "muted") muted = true;
    else if (o == "archive") archive = true;
    else if (o == "marked") marked = true;
  }
  auto c = mk<T::chat>();
  c->id_ = id;
  c->title_ = title;
  if (kind == "group") c->type_ = mk<T::chatTypeBasicGroup>(-id);
  else if (kind == "channel") c->type_ = mk<T::chatTypeSupergroup>(-id, true);
  else if (kind == "secret") c->type_ = mk<T::chatTypeSecret>(77, user);
  else c->type_ = mk<T::chatTypePrivate>(id);
  if (archive) {
    c->chat_lists_.push_back(mk<T::chatListArchive>());
    c->positions_.push_back(mk<T::chatPosition>(mk<T::chatListArchive>(), 0, false, nullptr));
  } else {
    c->chat_lists_.push_back(mk<T::chatListMain>());
    c->positions_.push_back(mk<T::chatPosition>(mk<T::chatListMain>(), 0, false, nullptr));
  }
  c->unread_count_ = unread;
  c->is_marked_as_unread_ = marked;
  c->unread_mention_count_ = mention;
  c->notification_settings_ = mk<T::chatNotificationSettings>(false, muted ? 3600 : 0, true, 0, true, false, true, false, true, 0, true, false, true, false, true, false);
  return c;
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  static const std::set<std::string> ours = {"fset", "fdel", "fsame", "fmain", "ftags", "fpremium", "fresend", "fchat", "fuser", "fnew", "ffail"};
  if (!ours.count(cmd)) return false;
  std::lock_guard<std::mutex> l(mu);
  if (cmd == "fset") {
    Folder n;
    in >> n.id >> n.name;
    for (std::string o; in >> o;) {
      const size_t eq = o.find('=');
      const std::string key = o.substr(0, eq), val = eq == std::string::npos ? "" : o.substr(eq + 1);
      if (key == "pin") n.pinned = ids_of(val);
      else if (key == "inc") n.included = ids_of(val);
      else if (key == "exc") n.excluded = ids_of(val);
      else if (key == "color") n.color = atoi(val.c_str());
      else if (key == "icon") n.icon = val;
      else if (key == "share") n.shareable = true;
      else if (key == "links") n.links = true;
      else if (key == "animate") n.animate = n.emoji = true;
      else if (key == "kinds") {
        static const char *const names[5] = {"contacts", "nonContacts", "bots", "groups", "channels"};
        for (const std::string &k : split(val, ',')) for (int i = 0; i < 5; ++i) if (k == names[i]) n.sw[i] = true;
      } else if (key == "ex") {
        static const char *const names[3] = {"muted", "read", "archived"};
        for (const std::string &k : split(val, ',')) for (int i = 0; i < 3; ++i) if (k == names[i]) n.sw[5 + i] = true;
      }
    }
    if (Folder *x = find(n.id)) *x = n; else folders.push_back(n);
    next_id = std::max(next_id, n.id + 1);
    ctx.update(update_of());
  } else if (cmd == "fdel") {
    int id = 0;
    in >> id;
    folders.erase(std::remove_if(folders.begin(), folders.end(), [&](const Folder &x) { return x.id == id; }), folders.end());
    ctx.update(update_of());
  } else if (cmd == "fsame" || cmd == "fresend") {
    if (folders.empty() && cmd == "fsame") scenario();
    ctx.update(update_of());
  } else if (cmd == "fmain") {
    in >> main_pos;
    ctx.update(update_of());
  } else if (cmd == "ftags") {
    int on = 0;
    in >> on;
    tags = on != 0;
    ctx.update(update_of());
  } else if (cmd == "fpremium") {
    int on = 0;
    in >> on;
    premium = on != 0;
  } else if (cmd == "fchat") {
    int64_t id = 0;
    std::string kind, title;
    in >> id >> kind >> title;
    ctx.update(mk<T::updateNewChat>(chat_of(id, kind, title, in)));
    if (kind == "secret") {
      auto s = mk<T::secretChat>();
      s->id_ = 77;
      s->state_ = mk<T::secretChatStateReady>();
      ctx.update(mk<T::updateSecretChat>(std::move(s)));
    }
  } else if (cmd == "fuser") {
    int64_t id = 0;
    std::string what;
    in >> id >> what;
    auto u = mk<T::user>();
    u->id_ = id;
    u->first_name_ = "U" + std::to_string(id);
    u->is_contact_ = what == "contact";
    u->type_ = what == "bot" ? P<T::UserType>(mk<T::userTypeBot>()) : P<T::UserType>(mk<T::userTypeRegular>());
    ctx.update(mk<T::updateUser>(std::move(u)));
  } else if (cmd == "fnew") {
    int id = 0;
    in >> id;
    news[id] = {};
    for (int64_t c; in >> c;) news[id].push_back(c);
  } else if (cmd == "ffail") {
    std::string name, msg;
    int code = 400;
    in >> name >> code;
    std::getline(in, msg);
    fails[name] = {code, msg.empty() ? msg : msg.substr(1)};
  }
  fprintf(stderr, "FAKE folders ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command, true};

}  // namespace

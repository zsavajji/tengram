// The BlackBerry Hub as the notifier sees it: one item per chat. Main thread only.
// --service picks the backend: hub_qnx.cpp talks to the real Hub, hub_log.cpp only logs.
#pragma once

#include <cstdint>
#include <string>

struct HubItem {
  std::int64_t chat;
  std::string title, body;
  int unread;  // 0 shows the item as read
  std::int64_t ts_ms;
  bool alert;  // sound, LED and the instant preview
  bool call = false;  // a call's item, apart from the chat's own
  std::int64_t msg = 0;  // a finished call's message; 0 for the ringing one
};

bool hub_open();                                    // false: there is no Hub, and the notifier does nothing more
bool hub_new();                                     // the Hub had never seen this app: it holds nothing of ours
// The Hub restarted and came back without our account and items: nothing more goes to it this run.
bool hub_lost();
void notifier_hub_lost();                           // notifier.cpp: the backend found the Hub lost
void hub_account(bool add);                         // the app's account in the Hub: added once, removed at logout
void hub_item(const HubItem &item, bool is_new);    // adds or updates the chat's item
void hub_remove(std::int64_t chat, bool call = false, std::int64_t msg = 0);  // takes the chat's item (or a call's) away

// The id of a chat's item: "chat_1001", and "chat_n1001" for the chat -1001 (a minus sign is no good in an id).
// A ringing call's item is "call_chat_1001", a finished one's has its message's id too: "call_chat_1001_52428800".
// hub_chat_from finds a chat's id in a text, in any of them; hub_call_from finds a call's (msg 0 for the ringing one).
std::string hub_item_id(std::int64_t chat, bool call = false, std::int64_t msg = 0);
bool hub_call_from(const std::string &text, std::int64_t &chat, std::int64_t &msg);
bool hub_chat_from(const std::string &text, std::int64_t &chat);

// A Hub item's action reached the engine: Mark as read, Mark as unread and the Hub's own Delete become notifier_action().
void hub_invoked(const std::string &action, const std::string &mime, const std::string &uri, const std::string &data);

bool hublog_open();
void hublog_account(bool add);
void hublog_item(const HubItem &item, bool is_new);
void hublog_remove(std::int64_t chat, bool call, std::int64_t msg);
bool hubuds_open();
bool hubuds_new();
bool hubuds_lost();
void hubuds_account(bool add);
void hubuds_item(const HubItem &item, bool is_new);
void hubuds_remove(std::int64_t chat, bool call, std::int64_t msg);

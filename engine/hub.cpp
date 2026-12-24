#include "engine.h"
#include "hub.h"

#include <cstdlib>

bool hub_open() {
  return service ? hubuds_open() : hublog_open();
}

bool hub_new() {
  return service && hubuds_new();
}

bool hub_lost() {
  return service && hubuds_lost();
}

void hub_account(bool add) {
  service ? hubuds_account(add) : hublog_account(add);
}

void hub_item(const HubItem &item, bool is_new) {
  service ? hubuds_item(item, is_new) : hublog_item(item, is_new);
}

void hub_remove(std::int64_t chat, bool call, std::int64_t msg) {
  service ? hubuds_remove(chat, call, msg) : hublog_remove(chat, call, msg);
}

std::string hub_item_id(std::int64_t chat, bool call, std::int64_t msg) {
  std::string id = call ? "call_chat_" : "chat_";
  if (chat < 0) {
    id += 'n';
    id += std::to_string(chat).substr(1);
  } else {
    id += std::to_string(chat);
  }
  if (msg) {
    id += '_';
    id += std::to_string(msg);
  }
  return id;
}

bool hub_call_from(const std::string &text, std::int64_t &chat, std::int64_t &msg) {
  const std::size_t at = text.find("call_chat_");
  if (at == std::string::npos || !hub_chat_from(text.substr(at), chat)) {
    return false;
  }
  msg = 0;
  const std::size_t end = at + hub_item_id(chat, true).size();
  if (end < text.size() && text[end] == '_') {
    msg = std::strtoll(text.c_str() + end + 1, nullptr, 10);
  }
  return true;
}

bool hub_chat_from(const std::string &text, std::int64_t &chat) {
  for (std::size_t at = text.find("chat_"); at != std::string::npos; at = text.find("chat_", at + 1)) {
    std::size_t i = at + 5;
    const bool negative = i < text.size() && text[i] == 'n';
    i += negative ? 1 : 0;
    std::size_t end = i;
    while (end < text.size() && text[end] >= '0' && text[end] <= '9') {
      ++end;
    }
    if (end == i || end - i > 18) {  // no digits, or more than an int64 holds of them
      continue;
    }
    chat = std::stoll(text.substr(i, end - i)) * (negative ? -1 : 1);
    return true;
  }
  return false;
}

void hub_invoked(const std::string &action, const std::string &mime, const std::string &uri, const std::string &data) {
  // The Hub puts the item's id in an unknown field, so all of them are logged; control characters are blanked.
  auto plain = [](std::string s) {
    for (char &ch : s) {
      if (static_cast<unsigned char>(ch) < 32) {
        ch = ' ';
      }
    }
    return s;
  };
  say("invoke: %s mime %s uri %s data %s", plain(action).c_str(), plain(mime).c_str(), plain(uri).c_str(),
      plain(data).c_str());
  if (action == "bb.action.MARKPRIORREAD") {  // the data is the cut-off time in ms, as text
    const long long cutoff = std::strtoll(data.c_str(), nullptr, 10);
    if (cutoff > 0) {
      notifier_prior_read(cutoff);
    } else {
      say("invoke: no cut-off in it");
    }
    return;
  }
  const char *what = nullptr;
  if (action == "com.zsavajji.tengram.MARKREAD") {
    what = "read";
  } else if (action == "com.zsavajji.tengram.MARKUNREAD") {
    what = "unread";
  } else if (action == "bb.action.DELETE") {  // the Hub's own Delete, unbound
    what = "delete";
  }
  if (!what) {  // START, TIMER_FIRED and the like need nothing
    return;
  }
  std::int64_t chat = 0, msg = 0;
  if (hub_call_from(uri + " " + data, chat, msg)) {  // the item alone, never the chat
    if (msg) {
      notifier_call_action(what, chat, msg);
    } else if (std::string(what) == "delete") {
      hub_remove(chat, true);
    }
    return;
  }
  if (!hub_chat_from(uri + " " + data, chat)) {
    say("invoke: no chat in it");
    return;
  }
  notifier_action(what, chat);
}

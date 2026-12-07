// What fake_topics.cpp and fake_requests.cpp share: the ids they own (5000 to 5999) and the way their histories are sliced.
#pragma once
#include "fake.h"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace fakea {
using fake::td_api::make_object;
using fake::td_api::object_ptr;
namespace td_api = fake::td_api;

inline bool mine(int64_t chat) { return chat >= 5000 && chat <= 5999; }
// The forum chats: 5000 has real topics (a store), 5001 an endless list, 5002 a list that fails, 5003 a list that ends short,
// 5004 is a forum nobody lists.
inline bool forum_chat(int64_t chat) { return chat >= 5000 && chat <= 5004; }

// A message of a forum topic (topic 0: none, as TDLib gives General's) or of a comment thread.
inline object_ptr<td_api::message> topic_message(int64_t chat, int64_t id, int topic, int64_t sender, bool out, const std::string &text) {
  auto m = fake::message(chat, id, sender, out, "text", text);
  m->date_ = 1000 + static_cast<int32_t>(id % 100000);
  if (topic > 0) m->topic_id_ = make_object<td_api::messageTopicForum>(topic);
  return m;
}

// The ids (ascending) a history call returns, newest first, as TDLib slices a topic's or a thread's history: offset 0 is the
// messages older than `from` (from 0: the newest), a negative offset `from` itself and the ones above it (-offset of them).
// `chunk` is the most one call gives, as TDLib often answers with fewer than asked.
inline std::vector<int64_t> slice(const std::vector<int64_t> &asc, int64_t from, int offset, int limit, size_t chunk) {
  std::vector<int64_t> out;
  const size_t most = std::min<size_t>(static_cast<size_t>(std::max(limit, 0)), chunk);
  if (offset >= 0) {
    for (auto it = asc.rbegin(); it != asc.rend() && out.size() < most; ++it) {
      if (from == 0 || *it < from) out.push_back(*it);
    }
  } else {
    std::vector<int64_t> up;
    for (int64_t id : asc) {
      if (id >= from && up.size() < std::min<size_t>(static_cast<size_t>(-offset), most)) up.push_back(id);
    }
    out.assign(up.rbegin(), up.rend());
  }
  return out;
}

// The draft of a chat (topic and thread 0), a forum topic or a comment thread, as setChatDraftMessage left it; null for none.
// Defined in fake_topics.cpp.
object_ptr<td_api::draftMessage> draft_of(int64_t chat, int topic, int64_t thread);
}  // namespace fakea

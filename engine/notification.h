#pragma once

#include "engine.h"

namespace notification {

// The newest of some notifications, nullptr for none.
inline const td_api::notification *newest(const std::vector<td_api::object_ptr<td_api::notification>> &list) {
  const td_api::notification *best = nullptr;
  for (const auto &n : list) {
    if (n && (!best || n->date_ >= best->date_)) {
      best = n.get();
    }
  }
  return best;
}

inline std::int64_t message_id(const td_api::notification *n) {
  if (n && n->type_ && n->type_->get_id() == td_api::notificationTypeNewMessage::ID) {
    const auto &m = static_cast<const td_api::notificationTypeNewMessage &>(*n->type_).message_;
    return m ? m->id_ : 0;
  }
  if (n && n->type_ && n->type_->get_id() == td_api::notificationTypeNewPushMessage::ID) {
    return static_cast<const td_api::notificationTypeNewPushMessage &>(*n->type_).message_id_;
  }
  return 0;
}

}  // namespace notification

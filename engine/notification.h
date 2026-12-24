#pragma once

#include "engine.h"

namespace notification {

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

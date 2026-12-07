// The TDLib client. Requests go out from the main thread; a receive thread queues responses and updates and wakes
// the main thread, which drains them.
#pragma once

#include <td/telegram/Client.h>
#include <td/telegram/td_api.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace td_api = td::td_api;
using Obj = td_api::object_ptr<td_api::Object>;

class Td {
 public:
  using Callback = std::function<void(Obj)>;

  // Set before `close` is sent: the receive thread then ends at authorizationStateClosed.
  std::atomic<bool> stopping{false};

  // Starts the receive thread, which writes one byte to wake_fd whenever the queue turns non-empty.
  void start(int wake_fd);

  // After a logout closed the old client. Its first request starts TDLib.
  void new_client();

  // Main thread only; the callback runs on the main thread.
  void send(td_api::object_ptr<td_api::Function> f, Callback cb = nullptr);
  void set_bool_option(const char *name, bool value);
  // Requests with a callback still unanswered.
  std::size_t pending() const {
    return callbacks_.size();
  }
  // Their TDLib type ids, for a log line.
  std::string pending_types() const;
  void set_int_option(const char *name, std::int64_t value);

  // Main thread only: runs the callbacks and handle_update() for everything queued.
  void drain();

 private:
  struct Item {
    td::ClientManager::ClientId client_id;
    td::ClientManager::RequestId request_id;
    Obj object;
  };

  void run();  // the receive thread

  td::ClientManager *mgr_ = nullptr;  // never deleted: its destructor would call receive() beside run()
  td::ClientManager::ClientId cid_ = 0;
  td::ClientManager::RequestId next_id_ = 0;
  std::map<td::ClientManager::RequestId, Callback> callbacks_;  // main thread only
  std::map<td::ClientManager::RequestId, std::int32_t> waiting_;  // the same requests' type ids, for the log
  int wake_fd_ = -1;

  std::mutex mu_;
  std::vector<Item> queue_;  // guarded by mu_
};

const td_api::error *as_error(const Obj &o);

// The TL constructor name ("updateNewChat"): safe for logs, no field values.
std::string type_name(const td_api::BaseObject &o);

// Strips spaces only, not other whitespace.
std::string trim(const std::string &s);

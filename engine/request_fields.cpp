// The request fields the chat and message requests share: the chat, message ids, quote, topic and thread, numbers, files.

#include "engine.h"

#include "td/utils/misc.h"

#include <sys/stat.h>

#include <cerrno>
#include <cmath>
#include <cstdlib>

using td_api::make_object;

void bad_request(std::uint64_t conn, const std::string &id, const std::string &what) {
  server.reply_error(conn, id, "bad_request", what);
}

// A message id in a string field of the request. False after the bad_request reply.
bool message_id(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, std::int64_t &out) {
  auto text = string_field(req, name);
  if (text.is_error() || !parse_i64(text.ok(), out) || out <= 0) {
    bad_request(conn, id, std::string("need the field ") + name + ", a string with a message id");
    return false;
  }
  return true;
}

// The optional field "quote", a message id in a string: `reply` becomes the message it replies to, or stays null.
// False after the bad_request reply.
bool quote_field(std::uint64_t conn, const std::string &id, td::JsonObject &req,
                 td_api::object_ptr<td_api::InputMessageReplyTo> &reply) {
  std::int64_t quote = 0;
  td::JsonValue v;
  const int has_quote = optional_field(req, "quote", td::JsonValue::Type::String, v);
  if (has_quote < 0 || (has_quote == 1 && (!parse_i64(v.get_string().str(), quote) || quote <= 0))) {
    bad_request(conn, id, "quote is a string with a message id");
    return false;
  }
  if (has_quote == 1) {
    reply = make_object<td_api::inputMessageReplyToMessage>(quote, nullptr, 0, "");
  }
  return true;
}

bool topic_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int32_t &topic) {
  topic = -1;
  td::JsonValue v;
  const int given = optional_field(req, "topic", td::JsonValue::Type::Number, v);
  if (given == 0) {
    return true;
  }
  long n = 0;
  if (given == 1) {
    char *end = nullptr;
    const std::string number = v.get_number().str();
    n = std::strtol(number.c_str(), &end, 10);
    if (*end) {
      n = 0;
    }
  }
  if (n < 1 || n > INT32_MAX) {
    bad_request(conn, id, "topic is a whole number, 1 or more");
    return false;
  }
  topic = static_cast<std::int32_t>(n);
  return true;
}

bool thread_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t &thread) {
  thread = 0;
  td::JsonValue v;
  const int given = optional_field(req, "thread", td::JsonValue::Type::String, v);
  if (given < 0 || (given == 1 && (!parse_i64(v.get_string().str(), thread) || thread <= 0))) {
    thread = 0;
    bad_request(conn, id, "thread is a string with a message id");
    return false;
  }
  return true;
}

bool topic_thread_fields(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int32_t &topic,
                         std::int64_t &thread) {
  if (!topic_field(conn, id, req, topic) || !thread_field(conn, id, req, thread)) {
    return false;
  }
  if (topic > 0 && thread > 0) {
    bad_request(conn, id, "topic and thread can't both be given");
    return false;
  }
  return true;
}

bool number_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, double lo, double hi,
                  bool optional, double &out) {
  td::JsonValue v;
  const int given = optional_field(req, name, td::JsonValue::Type::Number, v);
  if (given == 0 && optional) {
    return true;
  }
  const double n = given == 1 ? td::to_double(v.get_number()) : 0;
  if (given != 1 || !std::isfinite(n) || n < lo || n > hi) {
    bad_request(conn, id, std::string(name) + " is a number from " + std::to_string(static_cast<long long>(lo)) + " to " +
                              std::to_string(static_cast<long long>(hi)));
    return false;
  }
  out = n;
  return true;
}

bool whole_field(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, std::int64_t lo,
                 std::int64_t hi, bool optional, std::int64_t &out) {
  td::JsonValue v;
  const int given = optional_field(req, name, td::JsonValue::Type::Number, v);
  if (given == 0 && optional) {
    return true;
  }
  std::int64_t n = 0;
  if (given != 1 || !parse_i64(v.get_number().str(), n) || n < lo || n > hi) {
    bad_request(conn, id, std::string(name) + " is a whole number from " + std::to_string(lo) + " to " + std::to_string(hi));
    return false;
  }
  out = n;
  return true;
}

td_api::object_ptr<td_api::MessageTopic> topic_object(std::int32_t topic, std::int64_t thread) {
  if (thread > 0) {
    return make_object<td_api::messageTopicThread>(thread);
  }
  if (topic < 1) {
    return nullptr;
  }
  return make_object<td_api::messageTopicForum>(topic);
}

std::string path_json(const std::string &path) {
  return td::json_encode<std::string>(td::json_object([&](auto &o) { o("path", path); }));
}

// A whole decimal int64, as the keys travel: "-1001234567890".
bool parse_i64(const std::string &s, std::int64_t &out) {
  std::size_t digits = s.size() && s[0] == '-' ? 1 : 0;
  if (digits == s.size() || s.size() > 20) {
    return false;
  }
  for (std::size_t i = digits; i < s.size(); ++i) {
    if (s[i] < '0' || s[i] > '9') {
      return false;
    }
  }
  errno = 0;
  const long long n = std::strtoll(s.c_str(), nullptr, 10);
  out = n;
  return errno == 0;
}

// The common start: the account is logged in and "chat" is a string holding an int64. False after the reply.
bool request_chat(std::uint64_t conn, const std::string &id, td::JsonObject &req, std::int64_t &chat) {
  if (!link_ready()) {
    server.reply_error(conn, id, "unlinked", "not logged in");
    return false;
  }
  auto text = string_field(req, "chat");
  if (text.is_error() || !parse_i64(text.ok(), chat)) {
    bad_request(conn, id, "need the field chat, a string with a number");
    return false;
  }
  return true;
}

bool regular_file(const std::string &path, std::int64_t &size) {
  struct stat st;
  if (path.empty() || path[0] != '/' || stat(path.c_str(), &st) != 0 || !S_ISREG(st.st_mode)) {
    return false;
  }
  size = st.st_size;
  return true;
}

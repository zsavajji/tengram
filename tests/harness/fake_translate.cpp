// The fake TDLib's translation (translateMessageText). The answer is "<to>:<chat>/<message>" unless the drive chose another, and the
// stdin commands are
//   trset <message> <text...>             what the message translates to (a message of any chat)
//   trfail <message> <code> <message...>  the message's translation fails with this error (until trok)
//   trok                                  forgets every trset and trfail
// Every command ends with the line "FAKE translate ack <cmd>" on stderr, which the drive waits for before it goes on.
#include "fake.h"

#include <cstdio>
#include <map>
#include <mutex>
#include <string>

namespace {

namespace T = td::td_api;
using fake::Ctx;

std::mutex mu;
std::map<int64_t, std::string> texts;
std::map<int64_t, std::pair<int, std::string>> fails;

bool request(T::Function &f, Ctx &ctx) {
  if (f.get_id() != T::translateMessageText::ID) return false;
  auto &p = static_cast<T::translateMessageText &>(f);
  std::lock_guard<std::mutex> l(mu);
  auto fail = fails.find(p.message_id_);
  if (fail != fails.end()) {
    ctx.error(fail->second.first, fail->second.second);
    return true;
  }
  auto text = texts.find(p.message_id_);
  ctx.reply(fake::text(text != texts.end() ? text->second
                                           : p.to_language_code_ + ":" + std::to_string(p.chat_id_) + "/" + std::to_string(p.message_id_)));
  return true;
}

bool command(const std::string &cmd, std::istringstream &in, Ctx &ctx) {
  if (cmd == "trset" || cmd == "trfail") {
    int64_t id = 0;
    in >> id;
    std::lock_guard<std::mutex> l(mu);
    if (cmd == "trset") {
      std::getline(in, texts[id]);
      texts[id].erase(0, 1);
    } else {
      int code = 0;
      std::string msg;
      in >> code;
      std::getline(in, msg);
      fails[id] = {code, msg.empty() ? msg : msg.substr(1)};
    }
  } else if (cmd == "trok") {
    std::lock_guard<std::mutex> l(mu);
    texts.clear();
    fails.clear();
  } else {
    return false;
  }
  fprintf(stderr, "FAKE translate ack %s\n", cmd.c_str());
  return true;
}

fake::Group g{request, command};

}  // namespace

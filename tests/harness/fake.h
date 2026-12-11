// The fake TDLib's extension points. fake_client.cpp answers its own requests; every other
// request and every other stdin command belongs to a Group in a fake_<name>.cpp of its own (a static `Group g{request, command}`).
// A Group's request function answers the requests it knows (true: answered, with ctx.reply or ctx.error) and returns false for
// the rest, so that the next group, and last the fake's "unsupported request", get them. Requests come on the engine's main
// thread, commands on the fake's stdin thread: a group's own state is guarded by its own mutex.
#pragma once
#include <td/telegram/td_api.h>

#include <functional>
#include <sstream>
#include <string>

namespace fake {
namespace td_api = td::td_api;
using td_api::make_object;
using td_api::object_ptr;

struct Ctx {
  std::function<void(object_ptr<td_api::Object>)> reply;   // the answer to this request (a request's only; a delayed one may come from a thread)
  std::function<void(object_ptr<td_api::Object>)> update;  // an update for the engine, in order with the answers
  void ok() const { reply(make_object<td_api::ok>()); }
  void error(int code, const std::string &message) const { reply(make_object<td_api::error>(code, message)); }
};

struct Group {
  bool (*request)(td_api::Function &, Ctx &);                            // may be null
  bool (*command)(const std::string &cmd, std::istringstream &in, Ctx &);  // may be null; ctx.update only
  // first: asked before every other group, for ids of its own that another group answers with an error.
  Group(bool (*request)(td_api::Function &, Ctx &), bool (*command)(const std::string &, std::istringstream &, Ctx &),
        bool first = false);
};
bool dispatch_request(td_api::Function &f, Ctx &ctx);
bool dispatch_command(const std::string &cmd, std::istringstream &in, Ctx &ctx);

// Builders and state of fake_client.cpp that the groups share.
object_ptr<td_api::formattedText> text(const std::string &t);
// A file: `done` (or a file the `download` command or a download marked) has a local path, `path` or /files/dl<id>.
object_ptr<td_api::file> file(int id, int64_t size, bool done = false, const std::string &path = "");
void mark_downloaded(int id);
bool is_downloaded(int id);
// A message of user `sender` in `chat` with content of the stdin `newmsg` kinds (see build_content).
object_ptr<td_api::message> message(int64_t chat, int64_t id, int64_t sender, bool out, const std::string &kind, const std::string &rest = "");
// The chat as getChat gives it (the scenario's four, those `chatnew` made), or null.
object_ptr<td_api::chat> chat(int64_t id);
// Makes getChat/createPrivateChat answer for a chat (type as `chatnew`: 0 private, 1 basic group, 2 supergroup, 3 channel); the
// scenario's chat list and replays include it. Push `updateNewChat` with fake::chat(id) to tell the engine.
void add_chat(int64_t id, int type, const std::string &title);
}  // namespace fake

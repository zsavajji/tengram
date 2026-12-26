// tengramd, Tengram's engine. The main thread owns all state and sleeps in poll(); the TDLib thread only receives
// and queues; a third thread waits for signals. Idle, it wakes only for TDLib, the UI or a part's deadline.

#include "engine.h"

#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/resource.h>

#include <new>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <climits>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <thread>

Db db;
Td tdlib;
Server server;
std::string data_dir;
std::string db_key;
int api_id = 0;
std::string api_hash;
bool done = false;
bool service = false;
int mem_mb = 0;

namespace {

using Clock = std::chrono::steady_clock;
const Clock::time_point t0 = Clock::now();  // "process start": static init, before main

bool flush_pending = false;  // something is dirty: flush() is due at flush_at
Clock::time_point flush_at;

void usage(std::FILE *to) {
  std::fprintf(to, "usage: tengramd --data <dir> [--service]   (a test run)\n"
                   "       tengramd                            (the packaged service: HOME, log in HOME/logs)\n"
                   "  TG_API_ID and TG_API_HASH (from my.telegram.org) in the environment, unless compiled in\n"
                   "  --service: the packaged app's headless service (BlackBerry Hub, navigator, network status)\n");
}

// mkdir -p; the caller checks the result.
void make_dirs(const std::string &path) {
  for (std::size_t i = 1; i <= path.size(); ++i) {
    if (i == path.size() || path[i] == '/') {
      mkdir(path.substr(0, i).c_str(), 0700);
    }
  }
}

// True if the signal thread's 'q' was among the bytes.
bool drain_wake(int fd) {
  bool quit = false;
  char buf[64];
  for (ssize_t n; (n = read(fd, buf, sizeof buf)) > 0;) {
    quit = quit || std::memchr(buf, 'q', static_cast<std::size_t>(n)) != nullptr;
  }
  return quit;
}

// Events only after the commit: what the UI is told to re-read is already in chats.db.
void flush() {
  flush_pending = false;
  db.begin();
  chats_write();
  messages_write();
  topics_write();
  folders_write();
  db.commit();
  chats_events();
  messages_events();
  topics_events();
  folders_events();
  messages_replies();
}

}  // namespace

void mark_dirty(bool now) {
  if (!flush_pending || now) {
    flush_pending = true;
    flush_at = Clock::now() + std::chrono::milliseconds(now ? 0 : 50);
  }
}

void say(const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof buf, fmt, ap);
  va_end(ap);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t0).count();
  std::fprintf(stderr, "[%6lld] %s\n", static_cast<long long>(ms), buf);
}

bool write_file(const std::string &path, const std::string &data) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
  if (fd < 0) {
    return false;
  }
  const bool ok = fchmod(fd, 0600) == 0 && write(fd, data.data(), data.size()) == static_cast<ssize_t>(data.size());
  return close(fd) == 0 && ok;
}

// Only -1 is a failure: QNX's F_SETFD returns the previous flags.
bool set_nonblock(int fd) {
  int flags = fcntl(fd, F_GETFL);
  return flags >= 0 && fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1 && fcntl(fd, F_SETFD, FD_CLOEXEC) != -1;
}

// Updates per type, logged at stop (wake-ups cost battery). The name is taken once per type: to_string is costly.
std::map<std::int32_t, std::pair<std::string, long>> update_counts;

void log_update_counts() {
  std::vector<std::pair<long, std::string>> top;
  long total = 0;
  for (const auto &entry : update_counts) {
    top.push_back({entry.second.second, entry.second.first});
    total += entry.second.second;
  }
  std::sort(top.rbegin(), top.rend());
  std::string line;
  for (std::size_t i = 0; i < top.size() && i < 15; ++i) {
    line += " " + top[i].second + "=" + std::to_string(top[i].first);
  }
  say("updates: %ld in all;%s", total, line.c_str());
}

void handle_update(Obj update) {
  mode_note_update();
  auto &count = update_counts[update->get_id()];
  if (count.second++ == 0) {
    count.first = type_name(*update);
  }
  switch (update->get_id()) {
    case td_api::updateAuthorizationState::ID:
      link_auth(*static_cast<td_api::updateAuthorizationState &>(*update).authorization_state_);
      break;
    case td_api::updateConnectionState::ID:
      link_conn(*static_cast<td_api::updateConnectionState &>(*update).state_);
      break;
    default:  // each part takes what is its own and ignores the rest
      chats_update(*update);
      messages_update(*update);
      topics_update(*update);
      folders_update(*update);
      mode_update(*update);
      notifier_update(*update);
      live_update(*update);
      data_update(*update);
      calls_update(*update);
      location_update(*update);
      bots_update(*update);
      break;
  }
}

void handle_request(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  mode_note_request();
  if (link_request(conn, id, cmd, req) || requests_handle(conn, id, cmd, req) || send_handle(conn, id, cmd, req) ||
      history_handle(conn, id, cmd, req) || media_handle(conn, id, cmd, req) || voice_handle(conn, id, cmd, req) ||
      profile_handle(conn, id, cmd, req) || sessions_handle(conn, id, cmd, req) || pages_handle(conn, id, cmd, req) ||
      manage_handle(conn, id, cmd, req) || search_handle(conn, id, cmd, req) || shared_handle(conn, id, cmd, req) ||
      invites_handle(conn, id, cmd, req) || export_handle(conn, id, cmd, req) || account_handle(conn, id, cmd, req) ||
      rows_handle(conn, id, cmd, req) || data_handle(conn, id, cmd, req) ||
      topics_handle(conn, id, cmd, req) || folders_handle(conn, id, cmd, req) || folders_shared_handle(conn, id, cmd, req) ||
      stickers_handle(conn, id, cmd, req) || calls_handle(conn, id, cmd, req) ||
      translate_handle(conn, id, cmd, req) || location_handle(conn, id, cmd, req) || bots_handle(conn, id, cmd, req) ||
      bots_inline_handle(conn, id, cmd, req) || mode_request(conn, id, cmd, req)) {
    return;
  }
  server.reply_error(conn, id, "unknown_cmd", "unknown cmd " + cmd);
}

// The launcher caps a headless service (RLIMIT_DATA, QNX's RLIMIT_FREEMEM) low enough for a first sync to hit
// bad_alloc: each soft limit is raised to its hard one, which a process may do for itself.
void limits(bool raise) {
  static const struct { int id; const char *name; } kLimits[] = {
      {RLIMIT_DATA, "DATA"}, {RLIMIT_AS, "AS"}, {RLIMIT_STACK, "STACK"},
#ifdef RLIMIT_FREEMEM
      {RLIMIT_FREEMEM, "FREEMEM"},
#endif
  };
  auto show = [](rlim_t v) {
    return v == RLIM_INFINITY ? std::string("inf") : std::to_string(static_cast<unsigned long long>(v));
  };
  for (const auto &l : kLimits) {
    struct rlimit r;
    if (getrlimit(l.id, &r) != 0) {
      say("rlimit %s: %s", l.name, std::strerror(errno));
      continue;
    }
    std::string done;
    if (raise && r.rlim_cur != r.rlim_max) {
      struct rlimit up = {r.rlim_max, r.rlim_max};
      done = setrlimit(l.id, &up) == 0 ? ", raised to the hard limit" : std::string(", raise: ") + std::strerror(errno);
    }
    say("rlimit %s: soft %s, hard %s%s", l.name, show(r.rlim_cur).c_str(), show(r.rlim_max).c_str(), done.c_str());
    // The link body's memMB: the limit actually in force after the raise.
    if (raise && l.id == RLIMIT_DATA) {
      struct rlimit now;
      mem_mb = getrlimit(RLIMIT_DATA, &now) == 0 && now.rlim_cur != RLIM_INFINITY ? static_cast<int>(now.rlim_cur >> 20) : 0;
    }
  }
}

// Logs the first failed allocation with the limits then; the handler is removed so the next one throws as usual.
void out_of_memory() {
  std::set_new_handler(nullptr);
  say("out of memory: an allocation failed");
  limits(false);
}

int main(int argc, char **argv) {
  if (argc == 2 && std::strcmp(argv[1], "-h") == 0) {
    usage(stdout);
    return 0;
  }
  // Without --data this is the packaged service: the navigator picks its arguments, its folder is HOME (where the UI
  // looks for engine.json). Unknown arguments are logged and ignored, never taken for the folder.
  const char *dir = nullptr;
  std::string ignored;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--service") == 0) {
      service = true;
    } else if (std::strcmp(argv[i], "--data") == 0 && i + 1 < argc) {
      dir = argv[++i];
    } else {
      ignored += std::string(" [") + argv[i] + "]";
    }
  }
  if (!dir) {
    dir = std::getenv("HOME");
    service = true;
    // A headless app's stderr goes nowhere: log to a file, rotated at 1 MB. First, so an early failure is seen.
    if (dir && *dir) {
      const std::string logs = std::string(dir) + "/logs";
      mkdir(logs.c_str(), 0700);
      const std::string log = logs + "/tengramd.log";
      struct stat st;
      if (stat(log.c_str(), &st) == 0 && st.st_size > (1 << 20)) {
        std::rename(log.c_str(), (log + ".old").c_str());
      }
      if (std::freopen(log.c_str(), "a", stderr)) {
        setvbuf(stderr, nullptr, _IOLBF, 0);
      }
    }
  }
  say("start: %s, data %s%s%s", service ? "service" : "test run", dir ? dir : "(no HOME)",
      ignored.empty() ? "" : ", ignored:", ignored.c_str());
  if (!dir || !*dir) {
    usage(stderr);
    return 2;
  }
  limits(true);
  std::set_new_handler(out_of_memory);
  // Compiled in from the build's environment, never kept in the repository; the environment overrides them.
#ifdef TENGRAM_API_ID
  api_id = TENGRAM_API_ID;
  api_hash = TENGRAM_API_HASH;
#endif
  const char *id_env = std::getenv("TG_API_ID");
  const char *hash_env = std::getenv("TG_API_HASH");
  if (id_env && hash_env && std::atoi(id_env) > 0 && *hash_env) {
    api_id = std::atoi(id_env);
    api_hash = hash_env;
  }
  if (api_id <= 0 || api_hash.empty()) {
    std::fprintf(stderr, "set TG_API_ID (a number) and TG_API_HASH (from my.telegram.org)\n");
    return 2;
  }

  // Blocked before any thread starts so all inherit the mask; one sigwait thread takes TERM, INT and HUP, because
  // QNX has no usable sigaltstack or SA_RESTART. SIGPIPE is ignored and blocked.
  sigset_t set;
  sigemptyset(&set);
  sigaddset(&set, SIGTERM);
  sigaddset(&set, SIGINT);
  sigaddset(&set, SIGHUP);
  sigaddset(&set, SIGPIPE);
  pthread_sigmask(SIG_BLOCK, &set, nullptr);
  signal(SIGPIPE, SIG_IGN);
  sigdelset(&set, SIGPIPE);

  umask(077);  // everything the engine makes: this user only
  make_dirs(data_dir = dir);
  char real[PATH_MAX];
  if (!realpath(data_dir.c_str(), real)) {
    std::fprintf(stderr, "cannot make the data directory %s: %s\n", data_dir.c_str(), std::strerror(errno));
    return 1;
  }
  data_dir = real;
  say("tengramd, data in %s", data_dir.c_str());

  // One engine per folder: a second would replace engine.json before failing on TDLib's lock. Released on crash.
  const int lock_fd = open((data_dir + "/engine.lock").c_str(), O_WRONLY | O_CREAT, 0600);
  struct flock lock = {};
  lock.l_type = F_WRLCK;
  lock.l_whence = SEEK_SET;
  if (lock_fd < 0 || fcntl(lock_fd, F_SETLK, &lock) < 0) {
    std::fprintf(stderr, "another tengramd is using %s\n", data_dir.c_str());
    return 3;
  }

  bool fresh_key = false;
  if (!load_db_key(data_dir, fresh_key) || !db.open(data_dir, fresh_key) || !server.start(data_dir)) {
    return 1;
  }
  media_clear_opened();
  mode_init();
  notifier_init();

  // A socketpair, not a pipe: pipes are not reliable with poll here. Both ends never block.
  int wake[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, wake) < 0 || !set_nonblock(wake[0]) || !set_nonblock(wake[1])) {
    say("socketpair: %s", std::strerror(errno));
    return 1;
  }
  tdlib.start(wake[1]);
  calls_start(wake[1]);
  translate_start(wake[1]);
  location_start(wake[1]);
  if (service) {
    bb10_start(wake[1]);
  }
  std::thread([set, fd = wake[1]] {
    for (int sig; sigwait(&set, &sig) == 0;) {
      ssize_t n = write(fd, "q", 1);
      (void)n;
    }
  }).detach();

  int exit_code = 0;
  bool stop_asked = false;
  Clock::time_point stop_by;
  std::vector<pollfd> fds;
  while (!done) {
    fds.clear();
    fds.push_back({wake[0], POLLIN, 0});
    server.fill(fds);
    int timeout = -1;
    if (stop_asked && Clock::now() >= stop_by) {
      say("TDLib did not close in 5 s");
      break;
    }
    auto due = Clock::time_point::max();
    Clock::time_point mode_due;
    if (stop_asked) {
      due = std::min(due, stop_by);
    }
    if (flush_pending) {
      due = std::min(due, flush_at);
    }
    Clock::time_point voice_due;
    if (voice_deadline(voice_due)) {
      due = std::min(due, voice_due);
    }
    if (mode_deadline(mode_due)) {
      due = std::min(due, mode_due);
    }
    Clock::time_point data_due;
    if (data_deadline(data_due)) {
      due = std::min(due, data_due);
    }
    Clock::time_point notifier_due;
    if (notifier_deadline(notifier_due)) {
      due = std::min(due, notifier_due);
    }
    Clock::time_point ring_due;
    if (ring_deadline(ring_due)) {
      due = std::min(due, ring_due);
    }
    if (due != Clock::time_point::max()) {
      const auto us = std::chrono::duration_cast<std::chrono::microseconds>(due - Clock::now()).count();
      timeout = us <= 0 ? 0 : static_cast<int>((us + 999) / 1000);  // rounded up: no early wake-up to spin on
    }
    if (poll(fds.data(), fds.size(), timeout) < 0) {
      if (errno == EINTR) {
        continue;
      }
      say("poll: %s", std::strerror(errno));
      exit_code = 1;
      break;
    }
    if (fds[0].revents) {
      if (drain_wake(wake[0]) && !stop_asked) {
        say("stopping");
        stop_asked = true;
        stop_by = Clock::now() + std::chrono::seconds(5);
        tdlib.stopping = true;
        tdlib.send(td_api::make_object<td_api::close>());
      }
      tdlib.drain();
      calls_drain();
      translate_drain();
      location_drain();
      if (service) {
        bb10_drain();
      }
    }
    server.service(&fds[1]);
    Clock::time_point mode_now_due;
    if (mode_deadline(mode_now_due) && Clock::now() >= mode_now_due) {
      mode_tick();
    }
    Clock::time_point voice_now_due;
    if (voice_deadline(voice_now_due) && Clock::now() >= voice_now_due) {
      voice_tick();
    }
    Clock::time_point data_now_due;
    if (data_deadline(data_now_due) && Clock::now() >= data_now_due) {
      data_tick();
    }
    Clock::time_point notifier_now_due;
    if (notifier_deadline(notifier_now_due) && Clock::now() >= notifier_now_due) {
      notifier_tick();
    }
    Clock::time_point ring_now_due;
    if (ring_deadline(ring_now_due) && Clock::now() >= ring_now_due) {
      ring_tick();
    }
    if (flush_pending && Clock::now() >= flush_at) {
      flush();
    }
  }

  // _Exit: the TDLib thread may still be in receive(), and the globals' destructors must not run beside it.
  if (flush_pending) {
    flush();
  }
  chats_close();
  messages_close();
  topics_close();
  folders_close();
  db.commit();
  db.close();
  server.stop();
  log_update_counts();
  say("stopped");
  std::_Exit(exit_code);
}

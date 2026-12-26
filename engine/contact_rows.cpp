// Tengram's rows on a contact's page in the phone's Contacts, through the root addon contact-rows (../contacts-patch, whose
// README is the format), and contact.lookup, which finds who a tapped row's number is.

#include "engine.h"

#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <memory>
#include <set>
#include <sys/stat.h>
#include <unistd.h>

namespace {

using td_api::make_object;

constexpr char kApp[] = "com.zsavajji.tengram";
bool hiding = false;  // "Sync contacts" is on: an import still under way when it goes off writes no list

// Both false (nothing is written) in a test run by hand, whose folder is not the app's. TG_ROWS_ROOT is the harness's.
bool rows_path(const char *folder, std::string &path) {
  const char *root = std::getenv("TG_ROWS_ROOT");
  if (!root && !service) {
    return false;
  }
  path = std::string(root ? root : "") + folder + kApp;
  return true;
}

bool object_path(std::string &path) {
  return rows_path("/pps/services/contactrows/", path);
}

bool list_path(std::string &path) {
  return rows_path("/var/contact-rows/numbers/", path);
}

// One write, as PPS wants an object. The mode goes to open(), past our umask of 077: Contacts has to read both files. Without
// the addon the folder is missing, which is not an error.
void write_shared(const std::string &path, const std::string &data, mode_t mode) {
  const mode_t before = umask(0);
  const int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, mode);
  const int why = errno;
  umask(before);
  if (fd < 0) {
    if (why != ENOENT) {
      say("contact rows: cannot write %s: %s", path.c_str(), std::strerror(why));
    }
    return;
  }
  const bool ok = write(fd, data.data(), data.size()) == static_cast<ssize_t>(data.size());
  if (close(fd) != 0 || !ok) {
    say("contact rows: cannot write %s: %s", path.c_str(), std::strerror(errno));
  }
}

void drop_list() {
  std::string path;
  if (list_path(path)) {
    unlink(path.c_str());
  }
}

struct Absent {
  std::set<std::string> numbers;
  std::size_t waiting = 0;
};

void write_list(const Absent &a) {
  std::string path;
  if (!hiding || !list_path(path)) {
    return;
  }
  std::string text = " ";  // a space before and after each
  for (const std::string &n : a.numbers) {
    text += "+" + n + " ";
  }
  write_shared(path, text, 0640);
  say("contact rows: %zu numbers without them", a.numbers.size());
}

// Every full number a saved one may be. One saved without + or 00 is a guess: a leading 0 is national (tried without and
// with it), 11 digits or more is international, shorter is national. Not every form is tried: a tap can call at once, and a
// wrong guess must not ring somebody else.
std::vector<std::string> full_forms(const std::string &saved, const std::string &country) {
  const std::string full = international_digits(saved);
  if (!full.empty()) {
    return {full};
  }
  std::string digits;
  for (char ch : saved) {
    if (ch >= '0' && ch <= '9') {
      digits += ch;
    }
  }
  if (digits.empty()) {
    return {};
  }
  if (digits[0] == '0') {
    return country.empty() ? std::vector<std::string>{}
                           : std::vector<std::string>{country + digits.substr(1), country + digits};
  }
  if (digits.size() >= 11) {
    return {digits};
  }
  return country.empty() ? std::vector<std::string>{} : std::vector<std::string>{country + digits};
}

struct Lookup {
  std::uint64_t conn;
  std::string id;
  std::vector<std::string> forms;
  std::size_t next = 0;
  std::chrono::steady_clock::time_point asked = std::chrono::steady_clock::now();
};

// How a lookup went, without the number.
void say_lookup(const Lookup &l, const char *how) {
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - l.asked).count();
  say("contact.lookup: %s after %lld ms, %zu tried", how, static_cast<long long>(ms), l.next);
}

void look(const std::shared_ptr<Lookup> &l) {
  if (l->next == l->forms.size()) {
    say_lookup(*l, "nobody");
    return server.reply_error(l->conn, l->id, "not_on_telegram", "no account can be found by this number");
  }
  tdlib.send(make_object<td_api::searchUserByPhoneNumber>(l->forms[l->next++], false), [l](Obj o) {
    if (auto e = as_error(o)) {
      if (e->code_ == 404 || manage_has(*e, "PHONE_NUMBER_INVALID")) {
        return look(l);
      }
      say_lookup(*l, "failed");
      return manage_td_failed(l->conn, l->id, *e);
    }
    say_lookup(*l, "found");
    with_chat(l->conn, l->id, static_cast<const td_api::user &>(*o).id_, [l](const td_api::chat &c) {
      queue_reply(l->conn, l->id, td::json_encode<std::string>(td::json_object([&](auto &r) {
                    r("jid", std::to_string(c.id_));
                    r("name", c.title_);
                  })));
    });
  });
}

void contact_lookup(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  auto phone = string_field(req, "phone");
  if (phone.is_error() || phone.ok().find_first_of("0123456789") == std::string::npos) {
    return server.reply_error(conn, id, "bad_request", "need the field phone, a number as it is saved");
  }
  auto l = std::make_shared<Lookup>(Lookup{conn, id, {}});
  const std::string saved = phone.move_as_ok();
  if (!international_digits(saved).empty()) {
    l->forms = full_forms(saved, "");
    return look(l);
  }
  // A number saved without its country is taken for one of ours: the country of the account's own number.
  tdlib.send(make_object<td_api::getMe>(), [l, saved](Obj me) {
    if (auto e = as_error(me)) {
      return manage_td_failed(l->conn, l->id, *e);
    }
    tdlib.send(make_object<td_api::getPhoneNumberInfo>(static_cast<const td_api::user &>(*me).phone_number_),
               [l, saved](Obj o) {
                 if (auto e = as_error(o)) {
                   return manage_td_failed(l->conn, l->id, *e);
                 }
                 const auto &info = static_cast<const td_api::phoneNumberInfo &>(*o);
                 l->forms = full_forms(saved, info.country_ ? info.country_calling_code_ : "");
                 look(l);
               });
  });
}

}  // namespace

std::string international_digits(const std::string &saved) {
  const bool zeros = saved.compare(0, 2, "00") == 0;
  if (!zeros && saved.compare(0, 1, "+") != 0) {
    return "";
  }
  std::string digits;
  for (char ch : saved) {
    if (ch >= '0' && ch <= '9') {
      digits += ch;
    }
  }
  return zeros ? digits.substr(2) : digits;
}

void rows_show() {
  std::string path;
  if (!object_path(path)) {
    return;
  }
  // data_dir is <the app's folder>/data, and the folder has the same name under /apps.
  const std::string home = data_dir.substr(0, data_dir.rfind('/'));
  const std::string icon = "/apps/" + home.substr(home.rfind('/') + 1) + "/public/native/icon-90.png";
  auto row = [&icon](const char *title, const char *under, const char *extra) {
    return td::json_object([&icon, title, under, extra](auto &o) {
      o("title", title);
      o("under", under);
      o("icon", icon);
      o("target", std::string(kApp) + ".contact");
      o("data", std::string("TEL:%n") + extra);  // read back by app/src/core/ContactRow.h
      o("hide", kApp);
    });
  };
  write_shared(path,
               "rows:json:" + td::json_encode<std::string>(td::json_array([&](auto &a) {
                 a(row("Tengram voice call", "call", "\nX-TENGRAM-CALL:audio"));
                 a(row("Tengram video call", "call", "\nX-TENGRAM-CALL:video"));
                 a(row("Tengram chat", "message", ""));
               })) + "\n",
               0644);
}

void rows_hiding(bool on) {
  hiding = on;
  if (!on) {
    drop_list();
  }
}

void rows_absent(const std::vector<std::string> &numbers) {
  std::string path;
  if (!list_path(path)) {
    return;
  }
  auto a = std::make_shared<Absent>();
  a->numbers.insert(numbers.begin(), numbers.end());
  if (a->numbers.empty()) {
    return write_list(*a);
  }
  // TDLib keeps an import's answer for good, so someone who joined since is still absent in it; but their number is known here
  // once they are a contact. No network.
  a->waiting = a->numbers.size();
  for (const std::string &n : std::vector<std::string>(a->numbers.begin(), a->numbers.end())) {
    tdlib.send(make_object<td_api::searchUserByPhoneNumber>(n, true), [a, n](Obj o) {
      auto e = as_error(o);
      if (!e || e->code_ != 404) {  // known, or no answer: the rows stay
        a->numbers.erase(n);
      }
      if (--a->waiting == 0) {
        write_list(*a);
      }
    });
  }
}

void rows_reset() {
  rows_hiding(false);
  std::string path;
  if (object_path(path)) {
    unlink(path.c_str());
  }
}

bool rows_handle(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  if (cmd != "contact.lookup" && cmd != "contacts.rows") {
    return false;
  }
  if (!link_ready()) {
    server.reply_error(conn, id, "unlinked", "not logged in");
  } else if (cmd == "contact.lookup") {
    contact_lookup(conn, id, req);
  } else {
    rows_hiding(false);
    rows_show();
    server.reply_ok(conn, id);
  }
  return true;
}

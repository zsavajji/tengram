// The login: the link body, TDLib's authorization states, and the link.* commands.

#include "engine.h"
#include "hub.h"

#include <ctime>
#include <fstream>

#ifdef __QNX__
#include <bps/bps.h>
#include <bps/deviceinfo.h>
#endif

namespace {

enum class State { Linking, Unlinked, Qr, Code, Password, Email, EmailCode, Register, Premium, Ready };
const char *const kStates[] = {"linking", "unlinked", "qr", "code", "password", "email", "emailCode", "register", "premium", "ready"};

struct Link {
  State state = State::Linking;
  std::string conn = "connecting";
  std::string qr;                // Qr
  std::string phone, code_type;  // Code
  std::string next_type;         // Code: how link.resend would send it ("" none)
  std::string prefix;            // Code, missedCall: the start of the calling number
  std::int64_t resend_at = 0;    // Code: when link.resend is allowed, Unix seconds (0 now)
  int length = 0;                // Code and EmailCode, 0 unknown
  std::string hint;              // Password
  std::string pattern;           // EmailCode
  std::string terms;             // Register
  int min_age = 0;               // Register
  std::string me, name;          // Ready
  std::int64_t me_id = 0;
  bool syncing = false;          // Ready: the first full chat list load is still running
  std::string country;           // not Ready: Telegram's country for our IP, "" until it answers
  bool country_asked = false;
} cur;

bool logging_out = false;  // authorizationStateLoggingOut came: the Closed after it is a logout's
bool tdlib_ready = false;  // authorizationStateReady is TDLib's current state
// UI runs told hubLost (shown in the first three); a UI counts once, at its hello or at the link event it got.
int hub_told = 0;

void fields(td::JsonObjectScope &o) {
  o("state", kStates[static_cast<int>(cur.state)]);
  o("conn", cur.conn);
  o("memMB", mem_mb);
  if (hub_lost() && hub_told < 3) {
    o("hubLost", td::JsonBool(true));
  }
  if (!cur.country.empty() && cur.state != State::Ready) {
    o("country", cur.country);
  }
  switch (cur.state) {
    case State::Qr:
      o("qr", cur.qr);
      break;
    case State::Code:
      o("phone", cur.phone);
      o("codeType", cur.code_type);
      o("length", cur.length);
      if (cur.code_type == "missedCall") {
        o("prefix", cur.prefix);
      }
      if (!cur.next_type.empty()) {
        o("next", cur.next_type);
        o("resendAt", cur.resend_at);
      }
      break;
    case State::Password:
      o("hint", cur.hint);
      break;
    case State::EmailCode:
      o("pattern", cur.pattern);
      o("length", cur.length);
      break;
    case State::Register:
      o("terms", cur.terms);
      o("minAge", cur.min_age);
      break;
    case State::Ready:
      o("me", cur.me);
      o("name", cur.name);
      if (cur.syncing) {
        o("syncing", td::JsonTrue());
      }
      break;
    default:
      break;
  }
}

void changed() {
  server.broadcast(td::json_encode<std::string>(td::json_object([](auto &o) {
    o("ev", "link");
    fields(o);
  })));
}

// The phone page's starting country: getCountryCode works before a login and asks no other service. Once a run.
void ask_country() {
  if (cur.country_asked) {
    return;
  }
  cur.country_asked = true;
  tdlib.send(td_api::make_object<td_api::getCountryCode>(), [](Obj o) {
    if (auto e = as_error(o)) {
      say("getCountryCode: %d %s", e->code_, e->message_.c_str());
      return;
    }
    cur.country = static_cast<const td_api::text &>(*o).text_;
    if (cur.state != State::Ready) {
      changed();
    }
  });
}

// The protocol's word for the code type, and its length when it has one. Flash calls are never allowed (link.phone).
const char *code_type(const td_api::AuthenticationCodeType &t, int &length) {
  switch (t.get_id()) {
    case td_api::authenticationCodeTypeTelegramMessage::ID:
      length = static_cast<const td_api::authenticationCodeTypeTelegramMessage &>(t).length_;
      return "app";
    case td_api::authenticationCodeTypeSms::ID:
      length = static_cast<const td_api::authenticationCodeTypeSms &>(t).length_;
      return "sms";
    case td_api::authenticationCodeTypeSmsWord::ID:
    case td_api::authenticationCodeTypeSmsPhrase::ID:
      return "sms";
    case td_api::authenticationCodeTypeCall::ID:
      length = static_cast<const td_api::authenticationCodeTypeCall &>(t).length_;
      return "call";
    case td_api::authenticationCodeTypeMissedCall::ID:
      length = static_cast<const td_api::authenticationCodeTypeMissedCall &>(t).length_;
      return "missedCall";
    case td_api::authenticationCodeTypeFlashCall::ID:
      return "other";
    case td_api::authenticationCodeTypeFragment::ID:
      length = static_cast<const td_api::authenticationCodeTypeFragment &>(t).length_;
      return "other";
    case td_api::authenticationCodeTypeFirebaseAndroid::ID:
      length = static_cast<const td_api::authenticationCodeTypeFirebaseAndroid &>(t).length_;
      return "other";
    case td_api::authenticationCodeTypeFirebaseIos::ID:
      length = static_cast<const td_api::authenticationCodeTypeFirebaseIos &>(t).length_;
      return "other";
    default:
      return "other";
  }
}

// The model and OS version for Telegram's Devices list. bps_initialize is counted per thread, so this pair leaves
// the service's BPS thread alone.
void device_strings(std::string &model, std::string &system) {
  model = "BlackBerry 10";
  system = "BlackBerry 10";
#ifdef __QNX__
  if (bps_initialize() != BPS_SUCCESS) {
    return;
  }
  deviceinfo_details_t *d = nullptr;
  if (deviceinfo_get_details(&d) == BPS_SUCCESS && d) {
    const char *name = deviceinfo_details_get_model_name(d);
    const char *version = deviceinfo_details_get_device_os_version(d);
    if (name && *name) {
      model = std::strncmp(name, "BlackBerry", 10) == 0 ? name : std::string("BlackBerry ") + name;
    }
    if (version && *version) {
      system = std::string("BlackBerry ") + version;
    }
    deviceinfo_free_details(&d);
  }
  bps_shutdown();
#endif
}

// The bar manifest's Package-Version (<sandbox>/app beside <sandbox>/data), shown in Devices; "dev" outside a bar.
std::string package_version() {
  std::ifstream f(data_dir + "/../app/META-INF/MANIFEST.MF");
  const std::string key = "Package-Version: ";
  for (std::string line; std::getline(f, line);) {
    if (line.compare(0, key.size(), key) == 0) {
      return trim(line.substr(key.size(), line.find_last_not_of("\r") + 1 - key.size()));
    }
  }
  return "dev";
}

// default_key: the retry for a database made before db_key existed; it is rekeyed to db_key at once.
void send_parameters(bool default_key = false) {
  auto p = td_api::make_object<td_api::setTdlibParameters>();
  p->database_directory_ = data_dir + "/db";
  p->files_directory_ = data_dir + "/files";
  p->database_encryption_key_ = default_key ? std::string() : db_key;
  p->use_file_database_ = true;
  p->use_chat_info_database_ = true;
  p->use_message_database_ = true;
  // Safe on a database made with this off: it only gates SecretChatsManager, which then kept no secret chat.
  p->use_secret_chats_ = true;
#ifdef TENGRAM_TEST_DC
  p->use_test_dc_ = true;  // Telegram's test servers
#endif
  p->api_id_ = api_id;
  p->api_hash_ = api_hash;
  p->system_language_code_ = "en";
  device_strings(p->device_model_, p->system_version_);
  p->application_version_ = package_version();
  tdlib.send(std::move(p), [default_key](Obj o) {
    if (auto e = as_error(o)) {
      if (e->code_ == 401 && !default_key) {
        say("TDLib's database is not under our key: trying its default key");
        return send_parameters(true);
      }
      say("setTdlibParameters: %d %s", e->code_, e->message_.c_str());  // the state stays `linking`
      return;
    }
    if (default_key) {
      tdlib.send(td_api::make_object<td_api::setDatabaseEncryptionKey>(db_key), [](Obj o2) {
        if (auto e2 = as_error(o2)) {
          say("setDatabaseEncryptionKey: %d %s", e2->code_, e2->message_.c_str());
        } else {
          say("TDLib's database is now under our key");
        }
      });
    }
  });
}

void on_ready() {
  // The "online" option is set by mode_ready, after getMe.
  // TDLib otherwise writes a network-stats entry to td.binlog per 1000 bytes of traffic (flash writes round the clock);
  // the cost: the data usage page counts from the engine's start (data.cpp asks only_current).
  tdlib.set_bool_option("disable_persistent_network_statistics", true);
  if (notifier_active()) {  // the Hub: 20 groups (chats) of one notification
    tdlib.set_int_option("notification_group_count_max", 20);
    tdlib.set_int_option("notification_group_size_max", 1);
  }
  tdlib.send(td_api::make_object<td_api::getMe>(), [](Obj o) {
    if (!tdlib_ready) {  // the state moved on while getMe was out
      return;
    }
    if (auto e = as_error(o)) {
      say("getMe: %d %s", e->code_, e->message_.c_str());
      cur.me.clear();
      cur.name.clear();
      cur.me_id = 0;
    } else {
      auto &u = static_cast<td_api::user &>(*o);
      cur.me = std::to_string(u.id_);
      cur.me_id = u.id_;
      chats_rewrite(u.id_, false);  // Saved Messages, if TDLib announced it before this answer
      chats_me_known(u.id_);
      cur.name = u.first_name_ + (u.last_name_.empty() ? "" : " " + u.last_name_);
    }
    chats_start();  // before the state is ready: if it sets `syncing`, the first link event carries it
    cur.state = State::Ready;
    changed();
    mode_ready();
    rows_show();
  });
}

void on_closed() {
  if (tdlib.stopping) {
    if (logging_out) {
      db.wipe();  // the logout was under way when the stop came
      chats_reset();
      messages_reset();
      topics_reset();
      folders_reset();
      notifier_reset();
      live_reset();
      data_reset();
      location_reset();
      rows_reset();
    }
    done = true;
    return;
  }
  // The end of link.logout (or TDLib closing by itself): the account's rows go and a new client starts.
  db.wipe();
  chats_reset();
  messages_reset();
  topics_reset();
  folders_reset();
  notifier_reset();
  live_reset();
  data_reset();
  location_reset();
  rows_reset();
  mode_reset();
  logging_out = false;
  cur = Link{};
  changed();
  tdlib.new_client();
}

// One login step. The state reads `linking` until TDLib moves on; if TDLib refuses, it goes back.
void step(std::uint64_t conn, const std::string &id, td_api::object_ptr<td_api::Function> f) {
  const State before = cur.state;
  cur.state = State::Linking;
  changed();
  tdlib.send(std::move(f), [=](Obj o) {
    answer(conn, id, o);  // first: a page waiting for the next state sees the failure before the state goes back
    if (as_error(o) && cur.state == State::Linking) {
      cur.state = before;
      changed();
    }
  });
}

// The states setAuthenticationPhoneNumber and requestQrCodeAuthentication accept.
bool restartable(State s) {
  return s == State::Unlinked || s == State::Code || s == State::Password || s == State::Email ||
         s == State::EmailCode || s == State::Register || s == State::Premium;
}

bool need_string(std::uint64_t conn, const std::string &id, td::JsonObject &req, const char *name, std::string &out) {
  auto r = string_field(req, name);
  if (r.is_error()) {
    server.reply_error(conn, id, "bad_request", std::string("need a string field ") + name);
    return false;
  }
  out = r.move_as_ok();
  return true;
}

}  // namespace

void link_syncing(bool on) {
  if (cur.syncing != on) {
    cur.syncing = on;
    if (cur.state == State::Ready) {
      changed();
    }
  }
}

std::int64_t link_me_id() {
  return cur.me_id;
}

bool link_ready() {
  return cur.state == State::Ready;
}

std::string link_body() {  // a hello's: counts toward hub_told
  std::string body = td::json_encode<std::string>(td::json_object([](auto &o) { fields(o); }));
  if (hub_lost() && hub_told < 3) {
    ++hub_told;
  }
  return body;
}

void link_hub_lost() {
  hub_told += server.broadcast(td::json_encode<std::string>(td::json_object([](auto &o) {
    o("ev", "link");
    fields(o);
  })));
}

void link_auth(const td_api::AuthorizationState &s) {
  say("auth: %s", type_name(s).c_str());
  const std::int32_t id = s.get_id();
  tdlib_ready = id == td_api::authorizationStateReady::ID;
  switch (id) {
    case td_api::authorizationStateWaitTdlibParameters::ID:
      send_parameters();
      return;
    case td_api::authorizationStateWaitPhoneNumber::ID:
      cur.state = State::Unlinked;
      ask_country();
      break;
    case td_api::authorizationStateWaitOtherDeviceConfirmation::ID:
      cur.state = State::Qr;
      cur.qr = static_cast<const td_api::authorizationStateWaitOtherDeviceConfirmation &>(s).link_;
      break;
    case td_api::authorizationStateWaitCode::ID: {
      auto &info = *static_cast<const td_api::authorizationStateWaitCode &>(s).code_info_;
      cur.state = State::Code;
      cur.phone = info.phone_number_;
      cur.length = 0;
      cur.code_type = info.type_ ? code_type(*info.type_, cur.length) : "other";
      cur.prefix = info.type_ && info.type_->get_id() == td_api::authenticationCodeTypeMissedCall::ID
                       ? static_cast<const td_api::authenticationCodeTypeMissedCall &>(*info.type_).phone_number_prefix_
                       : "";
      int next_length = 0;
      cur.next_type = info.next_type_ ? code_type(*info.next_type_, next_length) : "";
      cur.resend_at = info.timeout_ > 0 ? std::time(nullptr) + info.timeout_ : 0;
      // No phone number in the log.
      say("link: code by %s, length %d, next %s, timeout %d s", cur.code_type.c_str(), cur.length,
          cur.next_type.empty() ? "none" : cur.next_type.c_str(), info.timeout_);
      break;
    }
    case td_api::authorizationStateWaitPassword::ID:
      cur.state = State::Password;
      cur.hint = static_cast<const td_api::authorizationStateWaitPassword &>(s).password_hint_;
      break;
    case td_api::authorizationStateWaitEmailAddress::ID:
      cur.state = State::Email;
      break;
    case td_api::authorizationStateWaitEmailCode::ID: {
      auto &info = static_cast<const td_api::authorizationStateWaitEmailCode &>(s).code_info_;
      cur.state = State::EmailCode;
      cur.pattern = info ? info->email_address_pattern_ : "";
      cur.length = info ? info->length_ : 0;
      break;
    }
    case td_api::authorizationStateWaitRegistration::ID: {
      auto &tos = static_cast<const td_api::authorizationStateWaitRegistration &>(s).terms_of_service_;
      cur.state = State::Register;
      cur.terms = tos && tos->text_ ? tos->text_->text_ : "";
      cur.min_age = tos ? tos->min_user_age_ : 0;
      break;
    }
    case td_api::authorizationStateWaitPremiumPurchase::ID:
      cur.state = State::Premium;  // a store purchase, which a BB10 phone can't make
      break;
    case td_api::authorizationStateReady::ID:
      on_ready();  // the state becomes `ready` when getMe answers
      return;
    case td_api::authorizationStateClosed::ID:
      on_closed();
      return;
    case td_api::authorizationStateLoggingOut::ID:
      logging_out = true;
      cur.state = State::Linking;
      break;
    case td_api::authorizationStateClosing::ID:
      cur.state = State::Linking;
      break;
    default:
      say("auth: no handling for this state, staying `linking`");
      cur.state = State::Linking;
      break;
  }
  changed();
  mode_evaluate();  // not ready: the network must be on, for a logout to get through
}

void link_conn(const td_api::ConnectionState &s) {
  say("conn: %s", type_name(s).c_str());
  mode_connection(s.get_id() == td_api::connectionStateReady::ID);
  const char *state = "connecting";
  if (s.get_id() == td_api::connectionStateWaitingForNetwork::ID) {
    state = "offline";
  } else if (s.get_id() == td_api::connectionStateReady::ID) {
    state = "ready";
  }
  if (cur.conn != state) {
    cur.conn = state;
    server.broadcast(td::json_encode<std::string>(td::json_object([](auto &o) {
      o("ev", "conn");
      o("state", cur.conn);
    })));
  }
}

bool link_request(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  const State s = cur.state;
  auto fail = [&](const char *code, const std::string &message) {
    server.reply_error(conn, id, code, message);
    return true;
  };
  auto bad_state = [&] { return fail("bad_state", std::string("the link is ") + kStates[static_cast<int>(s)]); };
  std::string text;

  if (cmd == "link.qr") {
    if (s == State::Ready) {
      return fail("linked", "already linked");
    }
    if (!restartable(s)) {
      return bad_state();
    }
    step(conn, id, td_api::make_object<td_api::requestQrCodeAuthentication>(std::vector<std::int64_t>()));
    return true;
  }
  if (cmd == "link.phone") {
    if (!need_string(conn, id, req, "phone", text)) {
      return true;
    }
    if (s == State::Ready) {
      return fail("linked", "already linked");
    }
    if (!restartable(s)) {
      return bad_state();
    }
    std::string digits;  // international format, anything that is not a digit ignored
    for (char ch : text) {
      if (ch >= '0' && ch <= '9') {
        digits += ch;
      }
    }
    if (digits.empty()) {
      return fail("bad_phone", "no digits in the phone number");
    }
    // As the official apps: the number is this phone's and a missed call may carry the code. Without settings, a number
    // logged in elsewhere gets the app code alone. No flash call: an app cannot catch the call on BB10.
    auto settings = td_api::make_object<td_api::phoneNumberAuthenticationSettings>(
        false, true, true, false, false, nullptr, std::vector<std::string>());
    step(conn, id, td_api::make_object<td_api::setAuthenticationPhoneNumber>(digits, std::move(settings)));
    return true;
  }
  if (cmd == "link.code") {
    if (!need_string(conn, id, req, "code", text)) {
      return true;
    }
    if (s != State::Code) {
      return bad_state();
    }
    step(conn, id, td_api::make_object<td_api::checkAuthenticationCode>(text));
    return true;
  }
  // By the `next` way; the state comes back as `code` with the new codeType.
  if (cmd == "link.resend") {
    if (s != State::Code || cur.next_type.empty()) {
      return bad_state();
    }
    step(conn, id, td_api::make_object<td_api::resendAuthenticationCode>(
                       td_api::make_object<td_api::resendCodeReasonUserRequest>()));
    return true;
  }
  if (cmd == "link.password") {
    if (!need_string(conn, id, req, "password", text)) {
      return true;
    }
    if (s != State::Password) {
      return bad_state();
    }
    step(conn, id, td_api::make_object<td_api::checkAuthenticationPassword>(text));
    return true;
  }
  if (cmd == "link.email") {
    if (!need_string(conn, id, req, "email", text)) {
      return true;
    }
    if (s != State::Email) {
      return bad_state();
    }
    text = trim(text);
    if (text.empty()) {
      return fail("bad_email", "no e-mail address");
    }
    step(conn, id, td_api::make_object<td_api::setAuthenticationEmailAddress>(text));
    return true;
  }
  if (cmd == "link.emailCode") {
    if (!need_string(conn, id, req, "code", text)) {
      return true;
    }
    if (s != State::EmailCode) {
      return bad_state();
    }
    step(conn, id, td_api::make_object<td_api::checkAuthenticationEmailCode>(
                       td_api::make_object<td_api::emailAddressAuthenticationCode>(text)));
    return true;
  }
  if (cmd == "link.register") {
    std::string first, last;
    if (!need_string(conn, id, req, "first", first)) {
      return true;
    }
    if (s != State::Register) {
      return bad_state();
    }
    auto l = string_field(req, "last");  // optional: absent or not a string is no last name
    if (l.is_ok()) {
      last = l.move_as_ok();
    }
    first = trim(first);
    last = trim(last);
    if (first.empty()) {
      return fail("bad_name", "the first name is empty");
    }
    step(conn, id, td_api::make_object<td_api::registerUser>(first, last, false));
    return true;
  }
  if (cmd == "link.logout") {
    if (s == State::Linking) {
      return bad_state();
    }
    // No step(): the state follows TDLib's LoggingOut and Closing. The reply is TDLib's answer.
    tdlib.send(td_api::make_object<td_api::logOut>(), [=](Obj o) { answer(conn, id, o); });
    return true;
  }
  return false;
}

// The delivery mode, while the UI is not in front: instant keeps the connection open; batched sets the network to
// None and opens it every batchSecs for a sync that lasts until TDLib is ready and quiet for kQuiet (kSyncMax at
// most). Also ui.state, prefs.set and prefs.json.

#include "engine.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <map>
#include <sstream>

namespace {

using Clock = std::chrono::steady_clock;

// MODE_TEST_FAST: shortened for tests; never defined in the shipped build.
#ifdef MODE_TEST_FAST
constexpr int kBatchMin = 1;
constexpr auto kQuiet = std::chrono::milliseconds(300);
constexpr auto kSyncMax = std::chrono::seconds(3);
constexpr auto kBusy = std::chrono::milliseconds(300);  // how long after a request the engine counts as busy
constexpr auto kScreenOff = std::chrono::seconds(1);  // how long the screen is off before the night schedule holds
#else
constexpr int kBatchMin = 60;
constexpr auto kQuiet = std::chrono::seconds(2);
constexpr auto kSyncMax = std::chrono::seconds(60);
constexpr auto kBusy = std::chrono::seconds(10);
constexpr auto kScreenOff = std::chrono::minutes(30);
#endif
constexpr int kBatchMax = 3600;

struct Prefs {
  std::string mode = "auto";  // auto, instant or batched
  int batch_secs = 300;
  bool night_batched = false;                   // batched inside the hours below, the screen off for kScreenOff
  int night_from = 23 * 60, night_to = 7 * 60;  // minutes of the local day; to before from: over midnight
  bool notify_preview = true;  // Hub items show the message text
  bool hub_delete_chat = false;  // the Hub's Delete also deletes the conversation, not only the item
  std::string ringtone;  // a file's path, "" for the stock tone
  std::string language;
  std::string google_key;  // never logged
  int cache_mb = 64;  // kept and saved, unused: the media cap is data.keep_mb
  DataPrefs data;
} prefs;

struct Ui {
  bool fullscreen = false;
  std::string open_chat;  // the chat the UI has open, "" for none
  bool card = false;      // the Hub card, which has no call screen
};
std::map<std::uint64_t, Ui> ui;  // by connection: the authenticated ones that sent ui.state
bool front_seen = false;         // the UI was in front at the last look

bool online_elsewhere = false;  // our own account is online on another device
bool network_on = true;         // the mode's choice; a new client starts with the network on
bool screen_on = true;          // the device is unlocked (--service only; constant otherwise)
Clock::time_point screen_off_at;  // when it went off; read only while screen_on is false
bool syncing = false;
bool conn_ready = false;  // TDLib's connection is ready now
bool sync_ready = false;  // it has been ready since the sync started
std::size_t sync_updates = 0;
Clock::time_point next_sync, sync_start, last_update;

bool front() {
  for (const auto &entry : ui) {
    if (entry.second.fullscreen) {
      return true;
    }
  }
  return false;
}

// A request came within kBusy or TDLib still owes an answer: the network stays on, whoever asked, and our account
// showing online is our own doing (sending marks it online).
bool requested = false;
Clock::time_point last_request;

bool busy() {
  return tdlib.pending() > 0 || (requested && Clock::now() - last_request < kBusy);
}

// The minute of the local day and the seconds into it; false when the clock cannot be read.
bool local_minute(int &minute, int &second) {
  const std::time_t t = std::time(nullptr);
  struct tm local;
  if (!localtime_r(&t, &local)) {
    return false;
  }
  minute = local.tm_hour * 60 + local.tm_min;
  second = local.tm_sec;
  return true;
}

bool in_night_hours(int minute) {
  if (prefs.night_from == prefs.night_to) {
    return false;
  }
  return prefs.night_from < prefs.night_to ? minute >= prefs.night_from && minute < prefs.night_to
                                           : minute >= prefs.night_from || minute < prefs.night_to;
}

// The night schedule holds: inside its hours, the screen off for kScreenOff.
bool scheduled() {
  int minute = 0, second = 0;
  return prefs.night_batched && !screen_on && Clock::now() - screen_off_at >= kScreenOff &&
         local_minute(minute, second) && in_night_hours(minute);
}

// What the mode asks for, busy or not.
bool mode_batched() {
  if (!link_ready() || front() || calls_live() || location_live()) {
    return false;
  }
  if (scheduled()) {
    return true;
  }
  if (prefs.mode == "instant") {
    return false;
  }
  return prefs.mode == "batched" || online_elsewhere;
}

bool wants_batched() {
  return mode_batched() && !busy();
}

// For the log.
const char *why_online() {
  if (!link_ready()) {
    return "not logged in";
  }
  if (calls_live()) {
    return "call";
  }
  if (location_live()) {
    return "live location";
  }
  if (front()) {
    return "ui";
  }
  return prefs.mode == "instant" ? "instant" : "not online elsewhere";
}

enum class Net { None, WiFi, Mobile };
Net sent = Net::WiFi;  // what TDLib was last told; a new client's default counts as Wi-Fi
bool net_available = true, net_wifi = true;  // the system's network (--service only; constant otherwise)

Net effective() {
  if (!network_on || !net_available) {
    return Net::None;
  }
  return net_wifi ? Net::WiFi : Net::Mobile;
}

void apply_network() {
  const Net now = effective();
  if (now == sent) {
    return;
  }
  sent = now;
  td_api::object_ptr<td_api::NetworkType> type;
  if (now == Net::None) {
    type = td_api::make_object<td_api::networkTypeNone>();
  } else if (now == Net::WiFi) {
    type = td_api::make_object<td_api::networkTypeWiFi>();
  } else {
    type = td_api::make_object<td_api::networkTypeMobile>();
  }
  tdlib.send(td_api::make_object<td_api::setNetworkType>(std::move(type)));
}

void set_network(bool on) {
  network_on = on;
  apply_network();
}

long long ms_since(Clock::time_point t) {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - t).count();
}

void end_sync() {
  syncing = false;
  say("mode: sync done in %lld ms, %zu updates%s", ms_since(sync_start), sync_updates,
      sync_ready ? "" : " (never ready)");
}

void evaluate() {
  const bool want = wants_batched();
  if (want && network_on && !syncing) {
    set_network(false);
    next_sync = Clock::now() + std::chrono::seconds(prefs.batch_secs);
    say("mode: offline, next sync in %d s%s", prefs.batch_secs, scheduled() ? " (night)" : "");
  } else if (!want && !network_on) {
    set_network(true);
    say("mode: online (%s)", why_online());
  } else if (!want && syncing) {
    end_sync();  // the network stays on
  }
}

void begin_sync() {
  set_network(true);
  syncing = true;
  sync_ready = false;
  sync_ready = conn_ready;  // a connection already up sends no Ready
  sync_updates = 0;
  sync_start = last_update = Clock::now();
  say("mode: sync");
}

// Ready and quiet for kQuiet, never later than kSyncMax after the start.
Clock::time_point sync_end_at() {
  const auto cap = sync_start + kSyncMax;
  return sync_ready ? std::min(last_update + kQuiet, cap) : cap;
}

std::string prefs_path() {
  return data_dir + "/prefs.json";
}

void save_prefs() {
  const std::string json = td::json_encode<std::string>(td::json_object([](auto &o) {
    o("mode", prefs.mode);
    o("batchSecs", prefs.batch_secs);
    o("nightBatched", td::JsonBool(prefs.night_batched));
    o("nightFrom", prefs.night_from);
    o("nightTo", prefs.night_to);
    o("notifyPreview", td::JsonBool(prefs.notify_preview));
    o("hubDeleteChat", td::JsonBool(prefs.hub_delete_chat));
    o("ringtone", prefs.ringtone);
    o("language", prefs.language);
    o("googleKey", prefs.google_key);
    o("cacheMB", prefs.cache_mb);
    o("autoNet", prefs.data.auto_net);
    o("autoPhotos", td::JsonBool(prefs.data.auto_photos));
    o("autoVideoMB", prefs.data.auto_video_mb);
    o("autoFileMB", prefs.data.auto_file_mb);
    o("galleryPrivate", td::JsonBool(prefs.data.gallery_private));
    o("galleryGroups", td::JsonBool(prefs.data.gallery_groups));
    o("galleryChannels", td::JsonBool(prefs.data.gallery_channels));
    o("keepMB", prefs.data.keep_mb);
  }));
  {  // the UI re-sends every pref at each connect: leave the flash alone when nothing changed
    std::ifstream in(prefs_path());
    std::stringstream cur;
    cur << in.rdbuf();
    if (in && cur.str() == json) {
      return;
    }
  }
  const std::string tmp = prefs_path() + ".tmp";
  if (!write_file(tmp, json) || rename(tmp.c_str(), prefs_path().c_str()) < 0) {
    say("cannot write %s", prefs_path().c_str());
  }
}

bool valid_mode(const std::string &m) {
  return m == "auto" || m == "instant" || m == "batched";
}

bool whole_in(const td::JsonValue &v, int lo, int hi, int &out) {
  char *end = nullptr;
  const std::string text = v.get_number().str();
  const long n = std::strtol(text.c_str(), &end, 10);
  out = static_cast<int>(n);
  return !*end && n >= lo && n <= hi;
}

bool valid_language(const td::JsonValue &v, std::string &out) {
  out = v.get_string().str();
  return out.size() <= 16;
}

bool valid_ringtone(const td::JsonValue &v, std::string &out) {
  out = v.get_string().str();
  return out.empty() || (out[0] == '/' && out.size() <= 1024);
}

// "" (none) or up to 256 bytes of printable ASCII, no space.
bool valid_google_key(const td::JsonValue &v, std::string &out) {
  out = v.get_string().str();
  return out.size() <= 256 && std::all_of(out.begin(), out.end(), [](char c) { return c >= 0x21 && c <= 0x7E; });
}

// Merges into `d` and returns how many were given, or -1 for a bad type or value (`d` is then half changed: drop it).
// Takes the fields out of obj.
int data_prefs_read(td::JsonObject &obj, DataPrefs &d) {
  int given = 0;
  auto add = [&](int has) { given = has < 0 || given < 0 ? -1 : given + has; };
  auto flag = [&](const char *name, bool &out) {
    td::JsonValue v;
    const int has = optional_field(obj, name, td::JsonValue::Type::Boolean, v);
    if (has == 1) {
      out = v.get_boolean();
    }
    add(has);
  };
  // 0, or lo to hi.
  auto number = [&](const char *name, int lo, int hi, int &out) {
    td::JsonValue v;
    int has = optional_field(obj, name, td::JsonValue::Type::Number, v);
    int n = 0;
    if (has == 1) {
      has = whole_in(v, 0, hi, n) && (n == 0 || n >= lo) ? 1 : -1;
      out = has == 1 ? n : out;
    }
    add(has);
  };
  td::JsonValue net;
  int has_net = optional_field(obj, "autoNet", td::JsonValue::Type::String, net);
  if (has_net == 1) {
    const std::string n = net.get_string().str();
    if (n == "none" || n == "wifi" || n == "all") {
      d.auto_net = n;
    } else {
      has_net = -1;
    }
  }
  add(has_net);
  flag("autoPhotos", d.auto_photos);
  number("autoVideoMB", 0, 2000, d.auto_video_mb);
  number("autoFileMB", 0, 2000, d.auto_file_mb);
  flag("galleryPrivate", d.gallery_private);
  flag("galleryGroups", d.gallery_groups);
  flag("galleryChannels", d.gallery_channels);
  number("keepMB", 256, 20000, d.keep_mb);
  return given;
}

void ui_state(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  td::JsonValue fullscreen, open_chat, card;
  const int has_open = optional_field(req, "openChat", td::JsonValue::Type::String, open_chat);
  const int has_card = optional_field(req, "card", td::JsonValue::Type::Boolean, card);
  if (optional_field(req, "fullscreen", td::JsonValue::Type::Boolean, fullscreen) != 1 || has_open < 0 || has_card < 0) {
    server.reply_error(conn, id, "bad_request",
                       "need fullscreen, true or false, openChat, a string if given, and card, true or false if given");
    return;
  }
  Ui &u = ui[conn];
  u.fullscreen = fullscreen.get_boolean();
  u.card = has_card == 1 && card.get_boolean();
  if (has_open == 1) {
    u.open_chat = open_chat.get_string().str();
  }
  server.reply_ok(conn, id);
  mode_conn_changed();
}

// "off", or the hours as HH:MM-HH:MM.
std::string night_text() {
  if (!prefs.night_batched) {
    return "off";
  }
  char text[16];
  std::snprintf(text, sizeof text, "%02d:%02d-%02d:%02d", prefs.night_from / 60, prefs.night_from % 60,
                prefs.night_to / 60, prefs.night_to % 60);
  return text;
}

void prefs_set(std::uint64_t conn, const std::string &id, td::JsonObject &req) {
  td::JsonValue mode, secs, preview, hub_delete, ringtone, language, cache, google, night, from, to;
  const int has_mode = optional_field(req, "mode", td::JsonValue::Type::String, mode);
  const int has_secs = optional_field(req, "batchSecs", td::JsonValue::Type::Number, secs);
  const int has_preview = optional_field(req, "notifyPreview", td::JsonValue::Type::Boolean, preview);
  const int has_hub_delete = optional_field(req, "hubDeleteChat", td::JsonValue::Type::Boolean, hub_delete);
  const int has_ringtone = optional_field(req, "ringtone", td::JsonValue::Type::String, ringtone);
  const int has_language = optional_field(req, "language", td::JsonValue::Type::String, language);
  const int has_cache = optional_field(req, "cacheMB", td::JsonValue::Type::Number, cache);
  const int has_google = optional_field(req, "googleKey", td::JsonValue::Type::String, google);
  const int has_night = optional_field(req, "nightBatched", td::JsonValue::Type::Boolean, night);
  const int has_from = optional_field(req, "nightFrom", td::JsonValue::Type::Number, from);
  const int has_to = optional_field(req, "nightTo", td::JsonValue::Type::Number, to);
  DataPrefs data = prefs.data;
  const int has_data = data_prefs_read(req, data);
  int batch = 0, cache_mb = 0, night_from = 0, night_to = 0;
  std::string lang, key, tone;
  if (has_mode < 0 || has_secs < 0 || has_preview < 0 || has_hub_delete < 0 || has_ringtone < 0 ||
      has_language < 0 || has_cache < 0 ||
      has_google < 0 || has_night < 0 || has_from < 0 || has_to < 0 || has_data < 0 ||
      has_mode + has_secs + has_preview + has_hub_delete + has_ringtone + has_language + has_cache + has_google + has_data +
          has_night + has_from + has_to == 0 ||
      (has_mode == 1 && !valid_mode(mode.get_string().str())) ||
      (has_secs == 1 && !whole_in(secs, kBatchMin, kBatchMax, batch)) ||
      (has_from == 1 && !whole_in(from, 0, 1439, night_from)) || (has_to == 1 && !whole_in(to, 0, 1439, night_to)) ||
      (has_ringtone == 1 && !valid_ringtone(ringtone, tone)) ||
      (has_language == 1 && !valid_language(language, lang)) ||
      (has_google == 1 && !valid_google_key(google, key)) ||
      (has_cache == 1 && !whole_in(cache, 64, 512, cache_mb))) {
    server.reply_error(conn, id, "bad_request",
                       "mode is auto, instant or batched, batchSecs a whole number from " + std::to_string(kBatchMin) +
                           " to " + std::to_string(kBatchMax) + ", nightBatched true or false, nightFrom and nightTo " +
                           "whole numbers from 0 to 1439 (minutes of the day), notifyPreview, hubDeleteChat, " +
                           "autoPhotos, galleryPrivate, galleryGroups and galleryChannels true or false, " +
                           "ringtone \"\" or an absolute path of at most 1024 bytes, language a string of at most 16 bytes, " +
                           "googleKey \"\" or 1 to 256 printable ASCII characters with no space, " +
                           "cacheMB a whole number from 64 to 512, autoNet none, wifi or all, autoVideoMB and " +
                           "autoFileMB whole numbers from 0 to 2000, keepMB 0 or a whole number from 256 to 20000; " +
                           "at least one");
    return;
  }
  if (has_mode == 1) {
    prefs.mode = mode.get_string().str();
  }
  if (has_secs == 1) {
    prefs.batch_secs = batch;
    if (!network_on && !syncing) {  // a shorter wait counts from now
      next_sync = std::min(next_sync, Clock::now() + std::chrono::seconds(batch));
    }
  }
  if (has_night == 1) {
    prefs.night_batched = night.get_boolean();
  }
  if (has_from == 1) {
    prefs.night_from = night_from;
  }
  if (has_to == 1) {
    prefs.night_to = night_to;
  }
  if (has_preview == 1) {
    prefs.notify_preview = preview.get_boolean();
  }
  if (has_hub_delete == 1) {
    prefs.hub_delete_chat = hub_delete.get_boolean();
  }
  if (has_ringtone == 1) {
    prefs.ringtone = tone;
  }
  if (has_language == 1) {
    prefs.language = lang;
  }
  if (has_google == 1) {
    prefs.google_key = key;
  }
  if (has_cache == 1) {
    prefs.cache_mb = cache_mb;
  }
  prefs.data = data;
  data_network_changed();
  save_prefs();
  server.reply_ok(conn, id);
  say("prefs: mode %s, every %d s, preview %s, auto %s, keep %d MB, night %s", prefs.mode.c_str(), prefs.batch_secs,
      prefs.notify_preview ? "on" : "off", prefs.data.auto_net.c_str(), prefs.data.keep_mb, night_text().c_str());
  evaluate();
}

}  // namespace

void mode_init() {
  std::ifstream in(prefs_path());
  std::stringstream text;
  text << in.rdbuf();
  std::string json = text.str();
  auto parsed = td::json_decode(td::MutableSlice(json));
  if (parsed.is_error() || parsed.ok_ref().type() != td::JsonValue::Type::Object) {
    return;  // missing or unreadable: the defaults
  }
  td::JsonValue mode, secs, preview, hub_delete, ringtone, language, cache, google, night, from, to;
  auto &obj = parsed.ok_ref().get_object();
  int batch = 0, cache_mb = 0, night_from = 0, night_to = 0;
  std::string lang, key, tone;
  if (optional_field(obj, "mode", td::JsonValue::Type::String, mode) == 1 && valid_mode(mode.get_string().str())) {
    prefs.mode = mode.get_string().str();
  }
  if (optional_field(obj, "batchSecs", td::JsonValue::Type::Number, secs) == 1 &&
      whole_in(secs, kBatchMin, kBatchMax, batch)) {
    prefs.batch_secs = batch;
  }
  if (optional_field(obj, "nightBatched", td::JsonValue::Type::Boolean, night) == 1) {
    prefs.night_batched = night.get_boolean();
  }
  if (optional_field(obj, "nightFrom", td::JsonValue::Type::Number, from) == 1 && whole_in(from, 0, 1439, night_from)) {
    prefs.night_from = night_from;
  }
  if (optional_field(obj, "nightTo", td::JsonValue::Type::Number, to) == 1 && whole_in(to, 0, 1439, night_to)) {
    prefs.night_to = night_to;
  }
  if (optional_field(obj, "notifyPreview", td::JsonValue::Type::Boolean, preview) == 1) {
    prefs.notify_preview = preview.get_boolean();
  }
  if (optional_field(obj, "hubDeleteChat", td::JsonValue::Type::Boolean, hub_delete) == 1) {
    prefs.hub_delete_chat = hub_delete.get_boolean();
  }
  if (optional_field(obj, "ringtone", td::JsonValue::Type::String, ringtone) == 1 && valid_ringtone(ringtone, tone)) {
    prefs.ringtone = tone;
  }
  if (optional_field(obj, "language", td::JsonValue::Type::String, language) == 1 && valid_language(language, lang)) {
    prefs.language = lang;
  }
  if (optional_field(obj, "googleKey", td::JsonValue::Type::String, google) == 1 && valid_google_key(google, key)) {
    prefs.google_key = key;
  }
  if (optional_field(obj, "cacheMB", td::JsonValue::Type::Number, cache) == 1 && whole_in(cache, 64, 512, cache_mb)) {
    prefs.cache_mb = cache_mb;
  }
  DataPrefs data = prefs.data;  // one bad value keeps every data default
  if (data_prefs_read(obj, data) >= 0) {
    prefs.data = data;
  }
  say("prefs: mode %s, every %d s, preview %s, auto %s, keep %d MB, night %s", prefs.mode.c_str(), prefs.batch_secs,
      prefs.notify_preview ? "on" : "off", prefs.data.auto_net.c_str(), prefs.data.keep_mb, night_text().c_str());
}

bool mode_request(std::uint64_t conn, const std::string &id, const std::string &cmd, td::JsonObject &req) {
  if (cmd == "ui.state") {
    ui_state(conn, id, req);
  } else if (cmd == "prefs.set") {
    prefs_set(conn, id, req);
  } else {
    return false;
  }
  return true;
}

const std::string &mode_language() {
  return prefs.language;
}

std::string mode_base_language() {
  std::string base = prefs.language.substr(0, prefs.language.find_first_of("-_"));
  std::transform(base.begin(), base.end(), base.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  return base;
}

const std::string &mode_google_key() {
  return prefs.google_key;
}

bool mode_notify_preview() {
  return prefs.notify_preview;
}

bool mode_hub_delete_chat() {
  return prefs.hub_delete_chat;
}

const DataPrefs &mode_data_prefs() {
  return prefs.data;
}

bool mode_auto_download_ok() {
  const std::string &net = prefs.data.auto_net;
  return net_available && (net == "all" || (net == "wifi" && net_wifi));
}

bool mode_screen_on() {
  return screen_on;
}

bool mode_app_shown() {
  for (const auto &entry : ui) {
    if (entry.second.fullscreen && !entry.second.card) {
      return true;
    }
  }
  return false;
}

const std::string &mode_ringtone() {
  return prefs.ringtone;
}

bool mode_ui_shows(std::int64_t chat) {
  for (const auto &entry : ui) {
    if (entry.second.fullscreen && entry.second.open_chat == std::to_string(chat)) {
      return true;
    }
  }
  return false;
}

void mode_conn_closed(std::uint64_t conn) {
  if (ui.erase(conn)) {
    mode_conn_changed();
  }
}

void mode_conn_changed() {
  const bool now_front = front();
  if (now_front != front_seen) {
    front_seen = now_front;
    say("ui: %s", now_front ? "in front" : "not in front");
    if (now_front) {
      online_elsewhere = false;  // our own status is our doing while the UI is in front
      evaluate();                // the network before `online`, so TDLib connects at once
    }
    if (link_ready()) {
      tdlib.set_bool_option("online", now_front);
    }
  }
  evaluate();
}

void mode_network(bool available, bool wifi) {
  if (available == net_available && wifi == net_wifi) {
    return;
  }
  net_available = available;
  net_wifi = wifi;
  say("network: %s", !available ? "none" : wifi ? "wifi" : "mobile");
  data_network_changed();
  if (link_ready()) {  // before that, mode_ready() tells TDLib
    apply_network();   // sends nothing while the mode keeps the network off: TDLib was told none then
  }
}

// A download about to start looks at this, and so does the night schedule: one under way when the screen goes off
// runs to its end.
void mode_screen(bool on) {
  if (on == screen_on) {
    return;
  }
  screen_on = on;
  if (!on) {
    screen_off_at = Clock::now();
  }
  say("screen: %s", on ? "on" : "off");
  evaluate();  // on: the night schedule no longer holds
}

void mode_ready() {
  apply_network();  // the system's word may have come before TDLib was ready for it
  tdlib.set_bool_option("online", front());  // what the UI says, from the start
  if (mode_batched() && network_on && !syncing) {  // busy or not: the chat list load is usually still out
    // At start, sync now rather than after batchSecs; the network goes off when it ends.
    begin_sync();
  } else {
    evaluate();
  }
}

void mode_evaluate() {
  evaluate();
}

void mode_reset() {
  network_on = true;  // a new client starts with it on
  sent = Net::WiFi;
  conn_ready = false;
  syncing = false;
  online_elsewhere = false;
}

void mode_note_update() {
  last_update = Clock::now();
  if (syncing) {
    ++sync_updates;
  }
}

void mode_connection(bool ready) {
  conn_ready = ready;
  if (ready && syncing) {
    sync_ready = true;
  }
}

void mode_update(td_api::Object &update) {
  if (update.get_id() != td_api::updateUserStatus::ID) {
    return;
  }
  auto &u = static_cast<td_api::updateUserStatus &>(update);
  if (!u.status_ || link_me_id() == 0 || u.user_id_ != link_me_id()) {
    return;
  }
  bool online = false;
  long expires_in = 0;
  if (u.status_->get_id() == td_api::userStatusOnline::ID) {
    expires_in = static_cast<long>(static_cast<td_api::userStatusOnline &>(*u.status_).expires_) -
                 static_cast<long>(std::time(nullptr));
    online = expires_in > 0;
  }
  char what[64] = "offline";
  if (u.status_->get_id() == td_api::userStatusOnline::ID) {
    std::snprintf(what, sizeof what, "online, expires in %ld s", expires_in);
  }
  const bool ours = front() || busy();
  say("own status: %s%s", what, front() ? " (ignored: the UI is in front)" : ours ? " (ignored: our own doing)" : "");
  if (!front() && ours && tdlib.pending() > 0) {
    say("mode: busy with %zu TDLib requests of types %s", tdlib.pending(), tdlib.pending_types().c_str());
  }
  if (!ours && online != online_elsewhere) {
    online_elsewhere = online;
    evaluate();
  }
}

namespace {

// When the night schedule may next hold: the later of the screen's kScreenOff and the start of its hours. None while
// it holds already (whatever keeps the network on then says when to look again) or with the screen on (mode_screen
// comes first). Never now: a clock a moment behind must not spin the loop.
bool schedule_deadline(Clock::time_point &due) {
  int minute = 0, second = 0;
  if (!prefs.night_batched || prefs.night_from == prefs.night_to || screen_on || scheduled() ||
      !local_minute(minute, second)) {
    return false;
  }
  const auto now = Clock::now();
  const auto start = in_night_hours(minute)
                         ? now
                         : now + std::chrono::seconds(((prefs.night_from - minute + 1440) % 1440) * 60 - second);
  due = std::max({screen_off_at + kScreenOff, start, now + std::chrono::seconds(1)});
  return true;
}

}  // namespace

bool mode_deadline(std::chrono::steady_clock::time_point &due) {
  if (syncing) {
    due = sync_end_at();
    return true;
  }
  if (!network_on) {
    due = next_sync;
    return true;
  }
  if (mode_batched()) {  // on only because busy: look again when it may be done
    const auto now = Clock::now();
    if (!busy()) {
      due = now;  // done: mode_tick takes the network off
    } else {
      due = requested && now - last_request < kBusy ? last_request + kBusy : now + kBusy;
    }
    return true;
  }
  return schedule_deadline(due);
}

void mode_note_request() {
  requested = true;
  last_request = Clock::now();
  if (!network_on || syncing) {
    evaluate();  // a request needs the network now, not at the next sync
  }
}

void mode_tick() {
  if (syncing) {
    if (Clock::now() >= sync_end_at()) {
      end_sync();
      evaluate();  // still batched: the network goes off, the next sync is batchSecs away
    }
  } else if (!network_on && Clock::now() >= next_sync) {
    begin_sync();
  } else if (network_on) {
    evaluate();  // the busy time is over, or not yet: mode_deadline says when to look again
  }
}

// The phone-only parts of the engine, as the host harness has them. bb10.cpp, calls.cpp and hub_qnx.cpp are not compiled
// (BPS navigator, tgcalls, the Hub's UDS library): their functions, declared in engine.h and hub.h, are inert here, and the
// Hub's UDS backend only traces. The BPS / mm-renderer functions location.cpp and ring.cpp call are inert too.
#include "engine.h"
#include "hub.h"
#include "trace.h"

#include <bps/geolocation.h>
#include <mm/renderer.h>

#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <unistd.h>

// The engine ends with _Exit, which skips the exit handlers that write a coverage build's profile: write it first
#ifdef __LLVM_INSTR_PROFILE_GENERATE
extern "C" int __llvm_profile_write_file(void);
extern "C" void _Exit(int code) {
  __llvm_profile_write_file();
  _exit(code);
}
#endif

void bb10_start(int) {
  ftrace("bb10_start");
}
void bb10_drain() {}

bool hubuds_open() {
  ftrace("hubuds_open");
  return true;
}
bool hubuds_new() {
  return getenv("FAKE_HUB_FRESH") != nullptr;
}
bool hubuds_lost() {
  return getenv("FAKE_HUB_LOST") != nullptr;
}
void hubuds_account(bool add) {
  ftrace("hubuds_account %d", (int)add);
}
void hubuds_item(const HubItem &item, bool is_new) {
  ftrace("hubuds_item %s unread=%d alert=%d new=%d call=%d", hub_item_id(item.chat, item.call, item.msg).c_str(), item.unread, (int)item.alert,
         (int)is_new, (int)item.call);
}
void hubuds_remove(std::int64_t chat, bool call, std::int64_t msg) {
  ftrace("hubuds_remove %s", hub_item_id(chat, call, msg).c_str());
}

// No call starts; one only rings: the fake's `ring <user>` and `ringoff <user>` (updateCall) reach ring.cpp, as calls.cpp's
// set_state does it. call.* requests are not ours (unknown_cmd). FAKE_CALL_LIVE makes a call live
// (the network must stay on); the link hellos the server asks about are traced and refused, the call's wiring is not here.
namespace {
std::mutex post_mu;
std::deque<std::function<void()>> posted;
int post_fd = -1;
}  // namespace
void calls_post(std::function<void()> f) {
  std::lock_guard<std::mutex> l(post_mu);
  posted.push_back(std::move(f));
  (void)!write(post_fd, "c", 1);
}
void calls_start(int wake) {
  post_fd = wake;
}
void calls_drain() {
  std::deque<std::function<void()>> jobs;
  {
    std::lock_guard<std::mutex> l(post_mu);
    jobs.swap(posted);
  }
  for (auto &f : jobs) f();
}
void calls_update(td_api::Object &u) {
  if (u.get_id() != td_api::updateCall::ID) return;
  const auto &c = *static_cast<td_api::updateCall &>(u).call_;
  if (c.state_->get_id() == td_api::callStatePending::ID) {
    ring_start(c.user_id_, c.is_video_);
  } else {
    ring_stop(c.user_id_);
  }
}
bool calls_handle(std::uint64_t, const std::string &, const std::string &, td::JsonObject &) {
  return false;
}
bool calls_live() {
  return getenv("FAKE_CALL_LIVE") != nullptr;
}
bool calls_audio_wanted(const std::string &call_id) {
  ftrace("calls_audio_wanted %s", call_id.c_str());
  return false;
}
void calls_audio_attach(int fd) {
  ftrace("calls_audio_attach %d", fd);
}
bool calls_video_wanted(const std::string &call_id) {
  ftrace("calls_video_wanted %s", call_id.c_str());
  return false;
}
void calls_video_attach(int fd) {
  ftrace("calls_video_attach %d", fd);
}
void calls_hello() {
  // every hello calls it, at a moment that varies with the start-up: traced only for the drives that set FAKE_CALL_LIVE
  if (getenv("FAKE_CALL_LIVE")) {
    ftrace("calls_hello");
  }
}

// The fake geolocation service gives the events the fake's stdin commands `fix` and `geoerror` queue
// (fake_geo_fix, fake_geo_error), one to each bps_get_event; with none queued it waits out its timeout. FAKE_BPS_FAIL=1: BPS
// does not start; FAKE_GEO_REFUSE=1: the request for events fails.
struct bps_event_t {
  unsigned code;
  bool lat_ok, lon_ok, acc_ok, head_ok;
  double lat, lon, acc, head;
  int error;
  std::string message;
};
namespace {
std::mutex geo_mu;
std::condition_variable geo_cv;
std::deque<bps_event_t> geo_queue;
bps_event_t geo_current;  // the event bps_get_event returned last: valid until the next call, as BPS's
}  // namespace
void fake_geo_fix(double lat, double lon, double accuracy, double heading, bool has_accuracy, bool has_heading) {
  std::lock_guard<std::mutex> l(geo_mu);
  geo_queue.push_back({GEOLOCATION_INFO, true, true, has_accuracy, has_heading, lat, lon, accuracy, heading, 0, ""});
  geo_cv.notify_all();
}
void fake_geo_error(int code, const std::string &message) {
  std::lock_guard<std::mutex> l(geo_mu);
  geo_queue.push_back({GEOLOCATION_ERROR, false, false, false, false, 0, 0, 0, 0, code, message});
  geo_cv.notify_all();
}
extern "C" {
int bps_initialize(void) {
  ftrace("bps_initialize");
  return getenv("FAKE_BPS_FAIL") ? BPS_FAILURE : BPS_SUCCESS;
}
void bps_shutdown(void) {
  ftrace("bps_shutdown");
}
int bps_get_event(bps_event_t **event, int timeout_ms) {
  std::unique_lock<std::mutex> l(geo_mu);
  geo_cv.wait_for(l, std::chrono::milliseconds(timeout_ms), [] { return !geo_queue.empty(); });
  *event = nullptr;
  if (!geo_queue.empty()) {
    geo_current = geo_queue.front();
    geo_queue.pop_front();
    *event = &geo_current;
  }
  return BPS_SUCCESS;
}
int bps_event_get_domain(bps_event_t *) {
  return 1;
}
unsigned int bps_event_get_code(bps_event_t *e) {
  return e->code;
}
int geolocation_set_provider(geolocation_provider_t p) {
  ftrace("geolocation_set_provider %d", (int)p);
  return BPS_SUCCESS;
}
static unsigned geo_period = 0;
static bool geo_background = false;
int geolocation_set_period(unsigned int seconds) {
  geo_period = seconds;
  return BPS_SUCCESS;
}
int geolocation_set_background(bool background) {
  geo_background = background;
  return BPS_SUCCESS;
}
int geolocation_request_events(unsigned int) {
  ftrace("geolocation_request_events period=%u background=%d", geo_period, (int)geo_background);
  return getenv("FAKE_GEO_REFUSE") ? BPS_FAILURE : BPS_SUCCESS;
}
int geolocation_stop_events(unsigned int) {
  ftrace("geolocation_stop_events");
  return BPS_SUCCESS;
}
int geolocation_get_domain(void) {
  return 1;
}
bool geolocation_event_is_latitude_valid(bps_event_t *e) {
  return e->lat_ok;
}
bool geolocation_event_is_longitude_valid(bps_event_t *e) {
  return e->lon_ok;
}
bool geolocation_event_is_accuracy_valid(bps_event_t *e) {
  return e->acc_ok;
}
bool geolocation_event_is_heading_valid(bps_event_t *e) {
  return e->head_ok;
}
double geolocation_event_get_latitude(bps_event_t *e) {
  return e->lat;
}
double geolocation_event_get_longitude(bps_event_t *e) {
  return e->lon;
}
double geolocation_event_get_accuracy(bps_event_t *e) {
  return e->acc;
}
double geolocation_event_get_heading(bps_event_t *e) {
  return e->head;
}
int geolocation_event_get_error_code(bps_event_t *e) {
  return e->error;
}
const char *geolocation_event_get_error_message(bps_event_t *e) {
  return e->message.c_str();
}

// mm-renderer: plays a tone that never ends. A path with "gone" in it is no file, one with "slow" takes 2 s to start.
static std::string mmr_url;
strm_dict_t *strm_dict_new(void) {
  static int d;
  return reinterpret_cast<strm_dict_t *>(&d);
}
strm_dict_t *strm_dict_set(strm_dict_t *dict, const char *, const char *) {
  return dict;
}
mmr_connection_t *mmr_connect(const char *) {
  static int c;
  return reinterpret_cast<mmr_connection_t *>(&c);
}
void mmr_disconnect(mmr_connection_t *) {}
mmr_context_t *mmr_context_create(mmr_connection_t *, const char *, unsigned, unsigned) {
  static int c;
  return reinterpret_cast<mmr_context_t *>(&c);
}
void mmr_context_destroy(mmr_context_t *) {}
int mmr_output_attach(mmr_context_t *, const char *, const char *) {
  return 0;
}
int mmr_output_parameters(mmr_context_t *, unsigned, strm_dict_t *) {
  return 0;
}
int mmr_input_attach(mmr_context_t *, const char *url, const char *) {
  mmr_url = url;
  return mmr_url.find("gone") == std::string::npos ? 0 : -1;
}
int mmr_input_parameters(mmr_context_t *, strm_dict_t *) {
  return 0;
}
int mmr_play(mmr_context_t *) {
  usleep(mmr_url.find("slow") == std::string::npos ? 100000 : 2000000);
  return 0;
}
int mmr_stop(mmr_context_t *) {
  return 0;
}
int mmr_seek(mmr_context_t *, const char *) {
  return 0;
}
const mmr_event_t *mmr_event_get(mmr_context_t *) {
  static const mmr_event_t playing = {MMR_EVENT_NONE, MMR_STATE_PLAYING};
  return &playing;
}
}

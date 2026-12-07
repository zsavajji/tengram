// The phone-only parts of the engine, as the host harness has them. bb10.cpp, calls.cpp and hub_qnx.cpp are not compiled
// (BPS navigator, tgcalls, the Hub's UDS library): their functions, declared in engine.h and hub.h, are inert here, and the
// Hub's UDS backend only traces. The BPS / mm-renderer functions location.cpp and ring.cpp call are inert too.
#include "engine.h"
#include "hub.h"
#include "trace.h"

#include <bps/geolocation.h>
#include <mm/renderer.h>

#include <chrono>
#include <cstdlib>
#include <thread>

// ---- bb10.cpp
void bb10_start(int) {
  ftrace("bb10_start");
}
void bb10_drain() {}

// ---- hub_qnx.cpp (the --service backend): traced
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
  ftrace("hubuds_item %s unread=%d alert=%d new=%d call=%d", hub_item_id(item.chat, item.call).c_str(), item.unread, (int)item.alert,
         (int)is_new, (int)item.call);
}
void hubuds_remove(std::int64_t chat, bool call) {
  ftrace("hubuds_remove %s", hub_item_id(chat, call).c_str());
}

// ---- calls.cpp: no call ever rings, starts or is live; call.* requests are not ours (unknown_cmd)
void calls_start(int) {}
void calls_drain() {}
void calls_update(td_api::Object &) {}
bool calls_handle(std::uint64_t, const std::string &, const std::string &, td::JsonObject &) {
  return false;
}
bool calls_live() {
  return false;
}
bool calls_audio_wanted(const std::string &) {
  return false;
}
void calls_audio_attach(int) {}
bool calls_video_wanted(const std::string &) {
  return false;
}
void calls_video_attach(int) {}
void calls_hello() {}

// ---- BPS (location.cpp): starts, never has a fix
extern "C" {
int bps_initialize(void) {
  return BPS_SUCCESS;
}
void bps_shutdown(void) {}
int bps_get_event(bps_event_t **event, int timeout_ms) {
  *event = nullptr;
  std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
  return BPS_SUCCESS;
}
int bps_event_get_domain(bps_event_t *) {
  return 0;
}
unsigned int bps_event_get_code(bps_event_t *) {
  return 0;
}
int geolocation_set_provider(geolocation_provider_t) {
  return BPS_SUCCESS;
}
int geolocation_set_period(unsigned int) {
  return BPS_SUCCESS;
}
int geolocation_set_background(bool) {
  return BPS_SUCCESS;
}
int geolocation_request_events(unsigned int) {
  return BPS_SUCCESS;
}
int geolocation_stop_events(unsigned int) {
  return BPS_SUCCESS;
}
int geolocation_get_domain(void) {
  return 1;
}
bool geolocation_event_is_latitude_valid(bps_event_t *) {
  return false;
}
bool geolocation_event_is_longitude_valid(bps_event_t *) {
  return false;
}
bool geolocation_event_is_accuracy_valid(bps_event_t *) {
  return false;
}
bool geolocation_event_is_heading_valid(bps_event_t *) {
  return false;
}
double geolocation_event_get_latitude(bps_event_t *) {
  return 0;
}
double geolocation_event_get_longitude(bps_event_t *) {
  return 0;
}
double geolocation_event_get_accuracy(bps_event_t *) {
  return 0;
}
double geolocation_event_get_heading(bps_event_t *) {
  return 0;
}
int geolocation_event_get_error_code(bps_event_t *) {
  return 0;
}
const char *geolocation_event_get_error_message(bps_event_t *) {
  return "";
}

// ---- mm-renderer (ring.cpp): plays a tone that never ends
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
int mmr_input_attach(mmr_context_t *, const char *, const char *) {
  return 0;
}
int mmr_input_parameters(mmr_context_t *, strm_dict_t *) {
  return 0;
}
int mmr_play(mmr_context_t *) {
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

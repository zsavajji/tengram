// Host stand-in for <bps/geolocation.h>: what location.cpp calls. Implemented inertly in phone_stubs.cpp.
#pragma once
#include <bps/bps.h>
#include <stdbool.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum { GEOLOCATION_PROVIDER_ALL = 0, GEOLOCATION_PROVIDER_GNSS = 1 } geolocation_provider_t;
enum { GEOLOCATION_INFO = 1, GEOLOCATION_ERROR = 2 };
enum {
  GEOLOCATION_ERROR_FATAL_DISABLED = 1,
  GEOLOCATION_ERROR_FATAL_INSUFFICIENT_PROVIDERS = 2,
  GEOLOCATION_ERROR_FATAL_PERMISSION = 3
};
int geolocation_set_provider(geolocation_provider_t provider);
int geolocation_set_period(unsigned int seconds);
int geolocation_set_background(bool background);
int geolocation_request_events(unsigned int flags);
int geolocation_stop_events(unsigned int flags);
int geolocation_get_domain(void);
bool geolocation_event_is_latitude_valid(bps_event_t *event);
bool geolocation_event_is_longitude_valid(bps_event_t *event);
bool geolocation_event_is_accuracy_valid(bps_event_t *event);
bool geolocation_event_is_heading_valid(bps_event_t *event);
double geolocation_event_get_latitude(bps_event_t *event);
double geolocation_event_get_longitude(bps_event_t *event);
double geolocation_event_get_accuracy(bps_event_t *event);
double geolocation_event_get_heading(bps_event_t *event);
int geolocation_event_get_error_code(bps_event_t *event);
const char *geolocation_event_get_error_message(bps_event_t *event);
#ifdef __cplusplus
}
#endif

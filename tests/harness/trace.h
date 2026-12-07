// The harness's trace of what the engine did to its fake surroundings (td_api requests, Hub calls): one line each, to the
// file named by FAKE_TRACE (if set) and, as "FAKE <line>", to stderr. Thread safe.
#pragma once
#include <string>
void ftrace(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
// The fake geolocation service (phone_stubs.cpp): the position or the error it gives the engine's next bps_get_event.
void fake_geo_fix(double lat, double lon, double accuracy, double heading, bool has_accuracy, bool has_heading);
void fake_geo_error(int code, const std::string &message);

// The harness's trace of what the engine did to its fake surroundings (td_api requests, Hub calls): one line each, to the
// file named by FAKE_TRACE (if set) and, as "FAKE <line>", to stderr. Thread safe.
#pragma once
void ftrace(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

// Host stand-in for the BB10 SDK's <bps/bps.h>: only what the engine calls (location.cpp). Implemented inertly in phone_stubs.cpp.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum { BPS_FAILURE = -1, BPS_SUCCESS = 0 };
typedef struct bps_event_t bps_event_t;
int bps_initialize(void);
void bps_shutdown(void);
int bps_get_event(bps_event_t **event, int timeout_ms);
int bps_event_get_domain(bps_event_t *event);
unsigned int bps_event_get_code(bps_event_t *event);
#ifdef __cplusplus
}
#endif

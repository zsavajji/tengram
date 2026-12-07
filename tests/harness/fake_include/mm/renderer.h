// Host stand-in for <mm/renderer.h> and the strm dictionary of <sys/strm.h>: what ring.cpp calls. Inert in phone_stubs.cpp.
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
typedef struct mmr_connection mmr_connection_t;
typedef struct mmr_context mmr_context_t;
typedef struct strm_dict strm_dict_t;
typedef enum { MMR_EVENT_NONE = 0, MMR_EVENT_STATE = 1 } mmr_event_type_t;
typedef enum { MMR_STATE_DESTROYED = 0, MMR_STATE_IDLE = 1, MMR_STATE_STOPPED = 2, MMR_STATE_PLAYING = 3 } mmr_state_t;
typedef struct mmr_event {
  mmr_event_type_t type;
  mmr_state_t state;
} mmr_event_t;
strm_dict_t *strm_dict_new(void);
strm_dict_t *strm_dict_set(strm_dict_t *dict, const char *key, const char *value);
mmr_connection_t *mmr_connect(const char *name);
void mmr_disconnect(mmr_connection_t *conn);
mmr_context_t *mmr_context_create(mmr_connection_t *conn, const char *name, unsigned flags, unsigned mode);
void mmr_context_destroy(mmr_context_t *ctx);
int mmr_output_attach(mmr_context_t *ctx, const char *url, const char *type);
int mmr_output_parameters(mmr_context_t *ctx, unsigned output_id, strm_dict_t *dict);
int mmr_input_attach(mmr_context_t *ctx, const char *url, const char *type);
int mmr_input_parameters(mmr_context_t *ctx, strm_dict_t *dict);
int mmr_play(mmr_context_t *ctx);
int mmr_stop(mmr_context_t *ctx);
int mmr_seek(mmr_context_t *ctx, const char *position);
const mmr_event_t *mmr_event_get(mmr_context_t *ctx);
#ifdef __cplusplus
}
#endif

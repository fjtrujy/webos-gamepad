#ifndef GP_CAPTURE_SESSION_H
#define GP_CAPTURE_SESSION_H
#include "gamepad/capture.h"
#define GP_CAPTURE_LEASE_MS 5000
#define GP_CAPTURE_TOKEN_SIZE 33
typedef struct {
    gp_capture capture;
    char token[GP_CAPTURE_TOKEN_SIZE];
    int64_t deadline,last_ms;
} gp_capture_session;
/* Single owner; the manager is dedicated and must outlive the session.
 * The broker supplies a freshly generated 128-bit hex token. */
bool gp_capture_token_valid(const char *token);
gp_snapshot_result gp_capture_session_begin(gp_capture_session *,gp_multiplayer *,
    const gp_device *const selected[GP_PLAYER_COUNT],const char *token,int64_t now);
bool gp_capture_session_tick(gp_capture_session *,int64_t now);
bool gp_capture_session_read(gp_capture_session *,const char *token,int64_t now,FILE *);
bool gp_capture_session_stop(gp_capture_session *,const char *token);
void gp_capture_session_close(gp_capture_session *);
#endif

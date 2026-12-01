#ifndef GP_FEEDBACK_PILOT_H
#define GP_FEEDBACK_PILOT_H
#include "feedback_group.h"

#define GP_PILOT_CONSENT_MS 30000
#define GP_PILOT_PULSE_MS 500
#define GP_PILOT_MOTOR_PERCENT 25
#define GP_PILOT_MIN_REMAINING_MS 1000
typedef struct {
    uint64_t input_dev,input_ino,node_dev,node_ino;
} gp_feedback_instance;
typedef struct {
    gp_feedback_instance instance;
    unsigned features;
} gp_feedback_inspection;
/* All callbacks are broker-owned. inspect is read-only and must establish
 * a fresh exact instance, not merely compare VID/PID. nonce is a CSPRNG
 * supplied by the dispatcher. No physical caller is registered yet. */
typedef struct {
    void *context;
    int64_t (*clock)(void *);
    bool (*nonce)(void *,char [33]);
    gp_snapshot_result (*inspect)(void *,const gp_device *,gp_feedback_inspection *);
    gp_feedback_provider provider;
} gp_feedback_pilot_io;
typedef enum {GP_PILOT_IDLE,GP_PILOT_PREPARED,GP_PILOT_ARMED,GP_PILOT_OBSERVING,GP_PILOT_CLOSED} gp_pilot_phase;
typedef struct {
    gp_feedback_group group;
    gp_feedback_pilot_io io;
    gp_feedback_session_io adapter_io;
    gp_device device;
    gp_feedback_inspection inspection;
    gp_feedback_feature feature;
    unsigned player;
    char challenge[33],session[33];
    int64_t last_ms,deadline,limit;
    gp_pilot_phase phase;
    bool attempted,adapter_attempted,forward_pending,quarantined;
    gp_feedback_result result,cleanup;
} gp_feedback_pilot;
/* Private typed contract for one device and one fixed action. No wire
 * command, LS2 endpoint, CLI or automatic enablement. Zero-initialize
 * once; caller owns the stable pilot and authenticates the real app
 * before any dispatch. Do not copy a live pilot or reset quarantine.
 * limit is the enclosing broker's absolute monotonic shutdown deadline. */
gp_snapshot_result gp_feedback_pilot_prepare(gp_feedback_pilot *,const gp_feedback_pilot_io *,
    const gp_device *,gp_feedback_feature,unsigned player,int64_t limit);
gp_snapshot_result gp_feedback_pilot_arm(gp_feedback_pilot *,const char *challenge,bool confirmed);
gp_feedback_result gp_feedback_pilot_fire(gp_feedback_pilot *,const char *session,bool confirmed);
bool gp_feedback_pilot_tick(gp_feedback_pilot *);
/* Authenticated cancellation: use the pending challenge before arm, or the
 * session afterwards. Internal shutdown uses close without a token. */
bool gp_feedback_pilot_cancel(gp_feedback_pilot *,const char *token,gp_feedback_result *cleanup);
gp_feedback_result gp_feedback_pilot_close(gp_feedback_pilot *);
bool gp_feedback_pilot_status(gp_feedback_pilot *,const char *session,FILE *);
#endif

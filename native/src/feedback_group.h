#ifndef GP_FEEDBACK_GROUP_H
#define GP_FEEDBACK_GROUP_H
#include "gamepad/feedback_session.h"
#include <stdint.h>
#define GP_FEEDBACK_GROUP_SLOTS 4
#define GP_FEEDBACK_GROUP_LEASE_MS 5000
#define GP_FEEDBACK_GROUP_TOKEN_SIZE 33
typedef enum {GP_FEATURE_RUMBLE=1, GP_FEATURE_LEDS=2} gp_feedback_feature;
typedef struct {
    void *handle;
    gp_feedback_session_io io;
    gp_feedback caps;
    uint8_t led_mask;
} gp_feedback_handle;
/* open acquires one feature on the exact selected device, without output.
 * On failure it may return an owned handle; close must consume it.
 * Each non-null handle is uniquely owned; providers copy the selection if
 * needed later. The provider context and group must remain at stable
 * addresses until close. */
typedef struct {
    void *context;
    gp_snapshot_result (*open)(void *,const gp_device *,gp_feedback_feature,gp_feedback_handle *);
    void (*close)(void *,gp_feedback_feature,void *);
} gp_feedback_provider;
typedef struct {
    const gp_device *device;
    unsigned features;
} gp_feedback_selection;
typedef struct {
    gp_feedback_handle handle;
    gp_feedback_session session;
    gp_feedback_result result,cleanup;
    bool requested,retired;
} gp_feedback_owned;
typedef struct {
    gp_feedback_owned rumble,leds;
    unsigned player,reserved_players;
} gp_feedback_slot;
typedef struct {
    gp_feedback_provider provider;
    char token[GP_FEEDBACK_GROUP_TOKEN_SIZE];
    int64_t deadline,last_ms;
    gp_feedback_result last_cleanup;
    gp_feedback_slot slots[GP_FEEDBACK_GROUP_SLOTS];
} gp_feedback_group;
/* Single-threaded owner, zero-init before first start. All requested
 * features must open and revalidate or the entire start is rolled back.
 * No commands are exposed by this module; caller supplies consent. */
gp_snapshot_result gp_feedback_group_start(gp_feedback_group *,const gp_feedback_provider *,
    const gp_feedback_selection [GP_FEEDBACK_GROUP_SLOTS],const char *,bool,int64_t);
bool gp_feedback_group_active(const gp_feedback_group *);
bool gp_feedback_group_tick(gp_feedback_group *,int64_t);
/* Authenticate and advance monotonic time immediately before dispatching
 * a command. An unsuccessful access never authorizes an operation. */
bool gp_feedback_group_access(gp_feedback_group *,const char *,int64_t);
gp_feedback_result gp_feedback_group_pulse(gp_feedback_group *,unsigned,unsigned,unsigned,unsigned,bool);
gp_feedback_result gp_feedback_group_player(gp_feedback_group *,unsigned,unsigned,bool);
gp_feedback_result gp_feedback_group_remove(gp_feedback_group *,unsigned);
gp_feedback_result gp_feedback_group_close(gp_feedback_group *);
#endif

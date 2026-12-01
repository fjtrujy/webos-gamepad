#ifndef GP_LINUX_FF_INTERNAL_H
#define GP_LINUX_FF_INTERNAL_H
#include "gamepad/feedback_session.h"
#include "linux_snapshot_internal.h"
#include <sys/types.h>

/* One file description, one kernel-owned effect, no caller-selected IDs.
 * The adapter is internal and not exposed by the broker or LS2. */
typedef struct {
    void *context;
    bool (*check)(void *);
    gp_ioctl_fn control;
    ssize_t (*send)(void *,const void *,size_t);
    int (*erase)(void *,int);
} gp_ff_io;
typedef struct {
    gp_ff_io io;
    int effect,capacity;
    bool opened,blocked,identity_lost;
} gp_ff_owner;
bool gp_ff_owner_open(gp_ff_owner *,const gp_ff_io *,gp_feedback *);
bool gp_ff_owner_check(void *);
bool gp_ff_owner_start(void *,uint16_t,uint16_t,unsigned);
bool gp_ff_owner_stop(void *);

typedef struct gp_linux_ff gp_linux_ff;
/* Explicit experimental open, no upload or output until session pulse.
 * Only for a fresh inventory-classified gamepad. Close consumes the
 * adapter; the caller must finish its feedback session first. */
gp_snapshot_result gp_linux_ff_open(const gp_device *,gp_linux_ff **,gp_feedback *,gp_feedback_session_io *);
void gp_linux_ff_close(gp_linux_ff *);
#endif

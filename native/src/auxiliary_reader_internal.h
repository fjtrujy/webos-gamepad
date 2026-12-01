#ifndef GP_AUXILIARY_READER_INTERNAL_H
#define GP_AUXILIARY_READER_INTERNAL_H
#include "gamepad/linux_auxiliary.h"
#include "event_reader_internal.h"

typedef struct {
    gp_auxiliary_kind kind;
    union { gp_motion_stream motion; gp_touch_stream touch; } stream;
} gp_auxiliary_decoder;
typedef gp_snapshot_result (*gp_auxiliary_resnapshot_fn)(void *,gp_auxiliary_sample *);
bool gp_auxiliary_decoder_init(gp_auxiliary_decoder *,const gp_auxiliary_sample *);
bool gp_auxiliary_decoder_snapshot(const gp_auxiliary_decoder *,gp_auxiliary_sample *);
void gp_auxiliary_decoder_disconnect(gp_auxiliary_decoder *);
gp_snapshot_result gp_auxiliary_pump(gp_auxiliary_decoder *,gp_read_events_fn,
    gp_auxiliary_resnapshot_fn,void *,gp_auxiliary_frame_fn,void *);
#endif

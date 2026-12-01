#ifndef GAMEPAD_AUXILIARY_OBSERVATION_H
#define GAMEPAD_AUXILIARY_OBSERVATION_H
#include "gamepad/linux_auxiliary.h"

typedef struct {
    gp_auxiliary_sample sample;
    unsigned frames,changed_frames,lost,resyncs;
    bool valid,failed;
} gp_auxiliary_observation;
/* A malformed callback or exceeded window budget is terminal until init.
 * Multiple loss notifications may share a single successful rebaseline. */
bool gp_auxiliary_observation_init(gp_auxiliary_observation *,const gp_auxiliary_sample *);
void gp_auxiliary_observation_frame(void *,gp_event_result,const gp_auxiliary_sample *);
bool gp_auxiliary_observation_json(FILE *,const gp_auxiliary_observation *);
/* One short, independent read-only window; up to four 50ms waits and
 * 1024 records. No assertion about events between windows. */
gp_snapshot_result gp_linux_auxiliary_observe(const gp_device *,gp_auxiliary_kind,gp_auxiliary_observation *);
#endif

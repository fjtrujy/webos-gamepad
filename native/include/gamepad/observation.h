#ifndef GAMEPAD_OBSERVATION_H
#define GAMEPAD_OBSERVATION_H
#include "gamepad/event_reader.h"

typedef struct {
    gp_snapshot state;
    unsigned frames, changed_frames, button_transitions, lost;
    bool valid, failed;
} gp_observation;
/* Loss may be recovered by a matching resync; a malformed callback or
 * exceeded window budget latches failed until the next init. */
bool gp_observation_init(gp_observation *observation, const gp_snapshot *initial);
void gp_observation_frame(void *context, gp_event_result kind, const gp_snapshot *state);
bool gp_observation_json(FILE *out, const gp_observation *observation);
/* Short independent window: up to four 50ms waits, 1024 events total.
 * Not a persistent stream, no claim of observing events between windows. */
gp_snapshot_result gp_linux_observe(const gp_device *device, gp_observation *out);
#endif

#ifndef GAMEPAD_EVENT_READER_INTERNAL_H
#define GAMEPAD_EVENT_READER_INTERNAL_H
#include "gamepad/event_reader.h"

/* Returns 1..capacity records, 0 for EAGAIN, negative for permanent failure.
 * A resnapshot is requested only after the dropped frame boundary AND
 * draining queued records, avoiding replay of the discarded batch. */
typedef int (*gp_read_events_fn)(void *context, gp_event *events, size_t capacity);
typedef gp_snapshot_result (*gp_resnapshot_fn)(void *context, gp_snapshot *out);
gp_snapshot_result gp_event_pump(gp_event_stream *stream, gp_read_events_fn read_events,
    gp_resnapshot_fn resnapshot, void *io, gp_frame_fn callback, void *context);
/* Check the existing pinned primary instance without consuming events. */
bool gp_linux_event_current(const gp_linux_event_reader *);
#endif

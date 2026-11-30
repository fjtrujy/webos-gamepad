#ifndef GAMEPAD_EVENTS_H
#define GAMEPAD_EVENTS_H
#include "gamepad/snapshot.h"

/* Portable evdev event vocabulary, independent of struct input_event ABI. */
enum { GP_EV_SYN = 0, GP_EV_KEY = 1, GP_EV_ABS = 3 };
enum { GP_SYN_REPORT = 0, GP_SYN_DROPPED = 3 };
typedef struct { uint16_t type, code; int32_t value; } gp_event;
typedef enum {
    GP_EVENT_IGNORED, GP_EVENT_PENDING, GP_EVENT_FRAME,
    GP_EVENT_LOST, GP_EVENT_RESYNC_REQUIRED
} gp_event_result;

typedef struct {
    gp_snapshot current, pending;
    uint64_t frames, lost;
    bool valid, dropping, needs_resync;
} gp_event_stream;

/* Each stream belongs to one verified device instance. A caller must
 * discard it on removal, not transfer state to a reused event number. */
bool gp_event_stream_init(gp_event_stream *stream, const gp_snapshot *initial);
gp_event_result gp_event_stream_feed(gp_event_stream *stream, gp_event event);
/* Only after SYN_REPORT following SYN_DROPPED; replace state from a fresh
 * verified ioctl snapshot. Capability changes invalidate this stream. */
bool gp_event_stream_resync(gp_event_stream *stream, const gp_snapshot *fresh);
void gp_event_stream_disconnect(gp_event_stream *stream);
bool gp_event_stream_snapshot(const gp_event_stream *stream, gp_snapshot *out);
#endif

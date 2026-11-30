#include "event_reader_internal.h"

gp_snapshot_result gp_event_pump(gp_event_stream *stream, gp_read_events_fn read_events,
    gp_resnapshot_fn resnapshot, void *io, gp_frame_fn callback, void *context)
{
    unsigned batch;
    gp_event events[32];
    if (!stream || !stream->valid || !read_events || !resnapshot) return GP_SNAPSHOT_INVALID;
    for (batch = 0; batch < 8; ++batch) {
        int n = read_events(io, events, 32);
        int i;
        if (n < 0 || n > 32) goto lost;
        if (n == 0) {
            if (stream->needs_resync) {
                gp_snapshot fresh;
                gp_snapshot_result result = resnapshot(io, &fresh);
                if (result != GP_SNAPSHOT_OK) {
                    gp_event_stream_disconnect(stream);
                    return result;
                }
                if (!gp_event_stream_resync(stream, &fresh)) return GP_SNAPSHOT_GONE;
                if (callback) callback(context, GP_EVENT_RESYNC_REQUIRED, &stream->current);
            }
            return GP_SNAPSHOT_OK;
        }
        for (i = 0; i < n; ++i) {
            gp_event_result result = gp_event_stream_feed(stream, events[i]);
            if (callback && result == GP_EVENT_FRAME)
                callback(context, result, &stream->current);
            else if (callback && result == GP_EVENT_LOST)
                callback(context, result, NULL);
        }
    }
    return GP_SNAPSHOT_OK;
lost:
    gp_event_stream_disconnect(stream);
    return GP_SNAPSHOT_GONE;
}

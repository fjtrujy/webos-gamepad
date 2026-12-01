#include "gamepad/observation.h"
#include <string.h>

bool gp_observation_init(gp_observation *o, const gp_snapshot *s)
{
    gp_event_stream check;
    if (!o) return false;
    memset(o, 0, sizeof(*o));
    if (!gp_event_stream_init(&check, s)) { o->failed = true; return false; }
    o->state = *s;
    o->valid = true;
    return true;
}

void gp_observation_frame(void *context, gp_event_result kind, const gp_snapshot *s)
{
    gp_observation *o = context;
    bool changed = false;
    size_t i;
    unsigned transitions = 0;
    if (!o || o->failed) return;
    if (kind == GP_EVENT_LOST) {
        if (s || o->lost >= 1024) goto fail;
        ++o->lost; o->valid = false; return;
    }
    if (kind != GP_EVENT_FRAME && kind != GP_EVENT_RESYNC_REQUIRED) goto fail;
    if (!s || s->button_count > GP_MAX_BUTTONS || s->axis_count > GP_MAX_AXES ||
        s->button_count != o->state.button_count || s->axis_count != o->state.axis_count) goto fail;
    for (i = 0; i < s->button_count; ++i) {
        if (s->buttons[i].code != o->state.buttons[i].code) goto fail;
        if (s->buttons[i].pressed != o->state.buttons[i].pressed) { ++transitions; changed = true; }
    }
    for (i = 0; i < s->axis_count; ++i) {
        const gp_axis *a = &s->axes[i], *b = &o->state.axes[i];
        if (a->code != b->code || a->minimum != b->minimum || a->maximum != b->maximum || a->flat != b->flat) goto fail;
        if (a->value != b->value) changed = true;
    }
    if (kind == GP_EVENT_RESYNC_REQUIRED) {
        if (o->valid || !o->lost) goto fail;
        o->state = *s; o->valid = true; return;
    }
    if (!o->valid || o->frames >= 1024) goto fail;
    ++o->frames;
    o->button_transitions += transitions;
    if (changed) ++o->changed_frames;
    o->state = *s;
    return;
fail:
    o->failed = true; o->valid = false;
}

bool gp_observation_json(FILE *out, const gp_observation *o)
{
    if (!out || !o || !o->valid || o->failed || o->frames > 1024 || o->changed_frames > o->frames ||
        o->lost > 1024 || o->button_transitions > o->changed_frames * GP_MAX_BUTTONS) return false;
    fprintf(out, "{\"returnValue\":true,\"frames\":%u,\"changedFrames\":%u,\"buttonTransitions\":%u,\"lost\":%u,\"state\":",
        o->frames, o->changed_frames, o->button_transitions, o->lost);
    if (!gp_snapshot_json(out, &o->state)) return false;
    fputs("}\n", out);
    return !ferror(out);
}

#ifdef GAMEPAD_HAVE_EVDEV
#include <poll.h>
gp_snapshot_result gp_linux_observe(const gp_device *device, gp_observation *out)
{
    gp_linux_event_reader *reader = NULL;
    gp_snapshot state;
    struct pollfd fd;
    unsigned i;
    gp_snapshot_result result;
    if (!out) return GP_SNAPSHOT_INVALID;
    memset(out, 0, sizeof(*out));
    result = gp_linux_event_open(device, &reader);
    if (result != GP_SNAPSHOT_OK) return result;
    if (!gp_linux_event_snapshot(reader, &state) || !gp_observation_init(out, &state)) {
        result = GP_SNAPSHOT_IO; goto done;
    }
    fd.fd = gp_linux_event_fd(reader); fd.events = POLLIN; fd.revents = 0;
    for (i = 0; i < 4; ++i) {
        if (poll(&fd, 1, 50) < 0 || (fd.revents & (POLLERR | POLLHUP | POLLNVAL))) {
            result = GP_SNAPSHOT_IO; goto done;
        }
        result = gp_linux_event_pump(reader, gp_observation_frame, out);
        if (result != GP_SNAPSHOT_OK) goto done;
    }
    if (!out->valid || !gp_linux_event_snapshot(reader, &state)) result = GP_SNAPSHOT_IO;
done:
    gp_linux_event_close(reader);
    if (result != GP_SNAPSHOT_OK) memset(out, 0, sizeof(*out));
    return result;
}
#else
gp_snapshot_result gp_linux_observe(const gp_device *device, gp_observation *out)
{
    (void)device;
    if (out) memset(out, 0, sizeof(*out));
    return GP_SNAPSHOT_UNSUPPORTED;
}
#endif

#include "gamepad/events.h"
#include <string.h>

static bool valid(const gp_snapshot *s)
{
    gp_snapshot checked = {0};
    size_t i;
    if (!s || s->button_count > GP_MAX_BUTTONS || s->axis_count > GP_MAX_AXES) return false;
    for (i = 0; i < s->button_count; ++i)
        if (!gp_snapshot_add_button(&checked, s->buttons[i].code, s->buttons[i].pressed)) return false;
    for (i = 0; i < s->axis_count; ++i) {
        const gp_axis *a = &s->axes[i];
        if (!gp_snapshot_add_axis(&checked, a->code, a->value, a->minimum, a->maximum, a->flat)) return false;
    }
    return true;
}

bool gp_event_stream_init(gp_event_stream *s, const gp_snapshot *initial)
{
    if (!s) return false;
    if (!valid(initial)) { memset(s, 0, sizeof(*s)); return false; }
    /* Copy first in case the caller supplied a member of s. */
    gp_snapshot copy = *initial;
    memset(s, 0, sizeof(*s));
    s->current = s->pending = copy;
    s->valid = true;
    return true;
}

gp_event_result gp_event_stream_feed(gp_event_stream *s, gp_event e)
{
    size_t i;
    if (!s || !s->valid) return GP_EVENT_IGNORED;
    if (e.type == GP_EV_SYN && e.code == GP_SYN_DROPPED) {
        s->pending = s->current;
        s->dropping = true;
        s->needs_resync = false;
        ++s->lost;
        return GP_EVENT_LOST;
    }
    if (s->dropping) {
        if (e.type == GP_EV_SYN && e.code == GP_SYN_REPORT) {
            s->dropping = false;
            s->needs_resync = true;
            return GP_EVENT_RESYNC_REQUIRED;
        }
        return GP_EVENT_IGNORED;
    }
    if (s->needs_resync) return GP_EVENT_RESYNC_REQUIRED;
    if (e.type == GP_EV_SYN && e.code == GP_SYN_REPORT) {
        s->current = s->pending;
        ++s->frames;
        return GP_EVENT_FRAME;
    }
    if (e.type == GP_EV_KEY && (e.value == 0 || e.value == 1)) {
        for (i = 0; i < s->pending.button_count; ++i)
            if (s->pending.buttons[i].code == e.code) {
                s->pending.buttons[i].pressed = e.value != 0;
                return GP_EVENT_PENDING;
            }
    } else if (e.type == GP_EV_ABS) {
        for (i = 0; i < s->pending.axis_count; ++i)
            if (s->pending.axes[i].code == e.code) {
                s->pending.axes[i].value = e.value;
                return GP_EVENT_PENDING;
            }
    }
    return GP_EVENT_IGNORED;
}

bool gp_event_stream_resync(gp_event_stream *s, const gp_snapshot *fresh)
{
    size_t i;
    if (!s || !s->valid || !s->needs_resync || s->dropping) return false;
    if (!valid(fresh) || fresh->button_count != s->current.button_count ||
        fresh->axis_count != s->current.axis_count) goto changed;
    for (i = 0; i < fresh->button_count; ++i)
        if (fresh->buttons[i].code != s->current.buttons[i].code) goto changed;
    for (i = 0; i < fresh->axis_count; ++i) {
        const gp_axis *a = &fresh->axes[i], *b = &s->current.axes[i];
        if (a->code != b->code || a->minimum != b->minimum ||
            a->maximum != b->maximum || a->flat != b->flat) goto changed;
    }
    s->current = s->pending = *fresh;
    s->needs_resync = false;
    return true;
changed:
    gp_event_stream_disconnect(s);
    return false;
}

void gp_event_stream_disconnect(gp_event_stream *s)
{
    if (s) memset(s, 0, sizeof(*s));
}

bool gp_event_stream_snapshot(const gp_event_stream *s, gp_snapshot *out)
{
    if (!s || !out || !s->valid || s->dropping || s->needs_resync) return false;
    *out = s->current;
    return true;
}

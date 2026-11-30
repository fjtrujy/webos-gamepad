#include "event_reader_internal.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
typedef struct {
    gp_event events[300];
    size_t count, offset, batch;
    unsigned frames, losses, resyncs;
    gp_snapshot fresh;
    bool fail;
    int observed[8];
} fixture;
static int read_events(void *ctx, gp_event *out, size_t capacity)
{
    fixture *f = ctx;
    size_t n = f->count - f->offset;
    if (f->fail) return -1;
    if (n > capacity) n = capacity;
    if (n > f->batch) n = f->batch;
    memcpy(out, f->events + f->offset, n * sizeof(*out));
    f->offset += n;
    return (int)n;
}
static gp_snapshot_result resnapshot(void *ctx, gp_snapshot *out)
{
    fixture *f = ctx;
    *out = f->fresh;
    return GP_SNAPSHOT_OK;
}
static void frame(void *ctx, gp_event_result kind, const gp_snapshot *state)
{
    fixture *f = ctx;
    if (kind == GP_EVENT_LOST) { CHECK(!state); ++f->losses; }
    else if (kind == GP_EVENT_RESYNC_REQUIRED) { CHECK(state); ++f->resyncs; }
    else { CHECK(kind == GP_EVENT_FRAME && state); CHECK(f->frames < 8); f->observed[f->frames++] = state->buttons[0].pressed; }
}
int main(void)
{
    fixture f = {0};
    gp_event_stream stream;
    gp_snapshot out;
    unsigned i;
    CHECK(gp_snapshot_add_button(&f.fresh, 304, false));
    CHECK(gp_event_stream_init(&stream, &f.fresh));
    f.batch = 3;
    f.events[f.count++] = (gp_event){GP_EV_KEY,304,1};
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_REPORT,0};
    f.events[f.count++] = (gp_event){GP_EV_KEY,304,0};
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_REPORT,0};
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_DROPPED,0};
    f.events[f.count++] = (gp_event){GP_EV_KEY,304,1};
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_REPORT,0};
    f.events[f.count++] = (gp_event){GP_EV_KEY,304,1};
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_REPORT,0};
    CHECK(gp_event_pump(&stream, read_events, resnapshot, &f, frame, &f) == GP_SNAPSHOT_OK);
    CHECK(f.frames == 2 && f.observed[0] == 1 && f.observed[1] == 0 && f.losses == 1 && f.resyncs == 1);
    CHECK(gp_event_stream_snapshot(&stream, &out) && !out.buttons[0].pressed);
    f.count = f.offset = 0;
    f.batch = 32;
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_DROPPED,0};
    f.events[f.count++] = (gp_event){GP_EV_SYN,GP_SYN_REPORT,0};
    for (i = 0; i < 298; ++i) f.events[f.count++] = (gp_event){GP_EV_KEY,304,1};
    CHECK(gp_event_pump(&stream, read_events, resnapshot, &f, frame, &f) == GP_SNAPSHOT_OK);
    CHECK(f.offset == 256 && !gp_event_stream_snapshot(&stream, &out) && f.resyncs == 1);
    CHECK(gp_event_pump(&stream, read_events, resnapshot, &f, frame, &f) == GP_SNAPSHOT_OK);
    CHECK(f.resyncs == 2 && gp_event_stream_snapshot(&stream, &out) && !out.buttons[0].pressed);
    f.fail = true;
    CHECK(gp_event_pump(&stream, read_events, resnapshot, &f, frame, &f) == GP_SNAPSHOT_GONE);
    CHECK(!gp_event_stream_snapshot(&stream, &out));
    puts("Bounded event reader: brief transitions, overflow drain and disconnect passed");
    return 0;
}

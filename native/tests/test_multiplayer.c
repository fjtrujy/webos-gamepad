#include "multiplayer_internal.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
typedef struct { gp_snapshot state; int index; bool lost; } fake_reader;
typedef struct {
    unsigned opens, closes, live, fail_index, lose_index, sequence[4], count;
    unsigned disconnected, lost;
    bool fail_open;
} fixture;
static gp_snapshot_result open_reader(void *ctx, const gp_device *d, void **out)
{
    fixture *f = ctx;
    fake_reader *r;
    if (f->fail_open) return GP_SNAPSHOT_PERMISSION;
    r = calloc(1, sizeof(*r)); CHECK(r);
    r->index = atoi(d->event + 5);
    CHECK(gp_snapshot_add_button(&r->state, 304, false));
    ++f->opens; ++f->live; *out = r;
    return GP_SNAPSHOT_OK;
}
static void close_reader(void *ctx, void *r) { fixture *f = ctx; ++f->closes; --f->live; free(r); }
static int fd(void *ctx, void *r) { (void)ctx; return ((fake_reader *)r)->index; }
static bool snapshot(void *ctx, void *r, gp_snapshot *out)
{ (void)ctx; if (((fake_reader *)r)->lost) return false; *out = ((fake_reader *)r)->state; return true; }
static gp_snapshot_result pump(void *ctx, void *reader, gp_frame_fn cb, void *user)
{
    fixture *f = ctx;
    fake_reader *r = reader;
    if ((unsigned)r->index == f->fail_index) return GP_SNAPSHOT_GONE;
    if ((unsigned)r->index == f->lose_index) {
        r->lost = true; cb(user, GP_EVENT_LOST, NULL); return GP_SNAPSHOT_OK;
    }
    r->state.buttons[0].pressed = !r->state.buttons[0].pressed;
    cb(user, r->lost ? GP_EVENT_RESYNC_REQUIRED : GP_EVENT_FRAME, &r->state);
    r->lost = false; return GP_SNAPSHOT_OK;
}
static void notify(void *ctx, unsigned player, gp_player_status status, const gp_snapshot *s)
{
    fixture *f = ctx;
    if (status == GP_PLAYER_READY) { CHECK(s && f->count < 4); f->sequence[f->count++] = player; }
    else { CHECK(!s); if (status == GP_PLAYER_DISCONNECTED) ++f->disconnected; else ++f->lost; }
}
static gp_device device(unsigned i)
{
    gp_device d = {0};
    d.bus = 5; d.vendor = 1356; d.product = 616;
    snprintf(d.event, sizeof(d.event), "event%u", i);
    snprintf(d.sysfs, sizeof(d.sysfs), "/devices/pad%u/input/input%u", i, i);
    snprintf(d.unique, sizeof(d.unique), "02:00:00:00:00:%02X", i);
    return d;
}
int main(void)
{
    fixture f = {0};
    gp_multiplayer_io io = {&f, open_reader, close_reader, fd, snapshot, pump};
    gp_multiplayer *m = gp_multiplayer_create_with_io(&io);
    gp_device d[4], replacement, duplicate;
    gp_snapshot state;
    unsigned i, n;
    CHECK(m);
    for (i = 0; i < 4; ++i) { d[i] = device(i + 1); CHECK(gp_multiplayer_assign(m, i, &d[i]) == GP_SNAPSHOT_OK); }
    CHECK(f.live == 4 && gp_multiplayer_fd(m, 3) == 4);
    CHECK(gp_multiplayer_assign(m, 1, &d[0]) == GP_SNAPSHOT_INVALID);
    duplicate = d[0]; duplicate.bus = 3; strcpy(duplicate.event, "event9"); strcpy(duplicate.sysfs, "/devices/usb/input/input9");
    CHECK(gp_multiplayer_assign(m, 1, &duplicate) == GP_SNAPSHOT_INVALID);
    f.fail_open = true; replacement = device(7);
    CHECK(gp_multiplayer_assign(m, 0, &replacement) == GP_SNAPSHOT_PERMISSION && f.live == 4);
    f.fail_open = false;
    for (n = 0; n < 10000; ++n) {
        f.count = 0; gp_multiplayer_pump(m, notify, &f);
        CHECK(f.count == 4 && f.sequence[0] == n % 4);
        for (i = 0; i < 4; ++i) CHECK(gp_multiplayer_snapshot(m, i, &state) && state.buttons[0].pressed == ((n & 1) == 0));
    }
    f.lose_index = 2; f.count = 0; gp_multiplayer_pump(m, notify, &f);
    CHECK(f.lost == 1 && gp_multiplayer_status(m, 1) == GP_PLAYER_INPUT_LOST);
    CHECK(!gp_multiplayer_snapshot(m, 1, &state) && !state.button_count);
    f.lose_index = 0; f.count = 0; gp_multiplayer_pump(m, notify, &f);
    CHECK(gp_multiplayer_snapshot(m, 1, &state));
    f.fail_index = 3; f.count = 0; gp_multiplayer_pump(m, notify, &f);
    CHECK(f.disconnected == 1 && f.live == 3 && gp_multiplayer_fd(m, 2) == -1);
    CHECK(!gp_multiplayer_snapshot(m, 2, &state));
    f.fail_index = 0;
    d[0] = device(9); strcpy(d[0].event, "event1"); /* reused event number */
    CHECK(gp_multiplayer_reconcile(m, d, 4, notify, &f));
    CHECK(gp_multiplayer_status(m, 0) == GP_PLAYER_DISCONNECTED && f.live == 2);
    CHECK(gp_multiplayer_assign(m, 0, &d[0]) == GP_SNAPSHOT_OK && f.live == 3);
    CHECK(gp_multiplayer_snapshot(m, 0, &state) && !state.buttons[0].pressed);
    gp_multiplayer_suspend(m, notify, &f);
    CHECK(!f.live && !gp_multiplayer_snapshot(m, 3, &state));
    CHECK(gp_multiplayer_assign(m, 3, &d[3]) == GP_SNAPSHOT_OK);
    /* Deterministic hotplug churn: release, reassign, suspend and
     * reconcile without borrowing an old handle or leaking readers. */
    {
        uint32_t random = 1234567;
        for (n = 0; n < 20000; ++n) {
            unsigned p, action, live = 0;
            random = random * UINT32_C(1664525) + UINT32_C(1013904223);
            p = (random >> 16) % 4;
            action = (random >> 24) % 5;
            if (action == 0) gp_multiplayer_release(m, p);
            else if (action == 1) CHECK(gp_multiplayer_assign(m, p, &d[p]) == GP_SNAPSHOT_OK);
            else if (action == 2) gp_multiplayer_suspend(m, NULL, NULL);
            else if (action == 3) CHECK(gp_multiplayer_reconcile(m, d, 4, NULL, NULL));
            else gp_multiplayer_pump(m, NULL, NULL);
            for (i = 0; i < 4; ++i) {
                if (gp_multiplayer_fd(m, i) >= 0) ++live;
                else CHECK(!gp_multiplayer_snapshot(m, i, &state));
            }
            CHECK(f.live == live && f.opens - f.closes == live);
        }
    }
    gp_multiplayer_destroy(m);
    CHECK(f.opens == f.closes && !f.live);
    puts("Four-player ownership, fairness, 40,000 pumps, hotplug and cleanup passed");
    return 0;
}

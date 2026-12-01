#include "multiplayer_internal.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    gp_device device;
    void *reader;
    gp_player_status status;
} slot;
struct gp_multiplayer {
    gp_multiplayer_io io;
    slot players[GP_PLAYER_COUNT];
    unsigned first;
};

static bool selected_valid(const gp_device *d)
{
    size_t i;
    if (!d || (d->bus != 3 && d->bus != 5) ||
        !memchr(d->name, 0, sizeof(d->name)) ||
        !memchr(d->unique, 0, sizeof(d->unique)) ||
        !memchr(d->physical, 0, sizeof(d->physical)) ||
        !memchr(d->sysfs, 0, sizeof(d->sysfs)) ||
        strncmp(d->sysfs, "/devices/", 9) ||
        !memchr(d->event, 0, sizeof(d->event)) ||
        strncmp(d->event, "event", 5) || !d->event[5]) return false;
    for (i = 5; d->event[i]; ++i)
        if (d->event[i] < '0' || d->event[i] > '9') return false;
    return true;
}

static bool same_address(const char *a, const char *b)
{
    size_t i;
    bool nonzero = false, nonff = false;
    for (i = 0; i < 17; ++i) {
        char x = a[i], y = b[i];
        if (x >= 'a' && x <= 'f') x -= 'a' - 'A';
        if (y >= 'a' && y <= 'f') y -= 'a' - 'A';
        if (!x || x != y) return false;
        if (i % 3 == 2) { if (x != ':') return false; }
        else {
            if (!((x >= '0' && x <= '9') || (x >= 'A' && x <= 'F'))) return false;
            if (x != '0') nonzero = true;
            if (x != 'F') nonff = true;
        }
    }
    return a[17] == 0 && b[17] == 0 && nonzero && nonff;
}

static bool same_controller(const gp_device *a, const gp_device *b)
{
    const char *ap, *bp;
    if (!strcmp(a->event, b->event) || !strcmp(a->sysfs, b->sysfs) ||
        same_address(a->unique, b->unique)) return true;
    /* Reject two input interfaces of one HID parent even if no MAC. */
    ap = strstr(a->sysfs, "/input/input");
    bp = strstr(b->sysfs, "/input/input");
    return ap && bp && ap - a->sysfs == bp - b->sysfs &&
        !memcmp(a->sysfs, b->sysfs, (size_t)(ap - a->sysfs));
}

gp_multiplayer *gp_multiplayer_create_with_io(const gp_multiplayer_io *io)
{
    gp_multiplayer *m;
    if (!io || !io->open || !io->close || !io->fd || !io->snapshot || !io->pump) return NULL;
    m = calloc(1, sizeof(*m));
    if (m) m->io = *io;
    return m;
}

static gp_snapshot_result real_open(void *ctx, const gp_device *d, void **out)
{
    gp_linux_event_reader *r = NULL;
    gp_snapshot_result result;
    (void)ctx;
    result = gp_linux_event_open(d, &r);
    *out = r;
    return result;
}
static void real_close(void *ctx, void *r) { (void)ctx; gp_linux_event_close(r); }
static int real_fd(void *ctx, void *r) { (void)ctx; return gp_linux_event_fd(r); }
static bool real_snapshot(void *ctx, void *r, gp_snapshot *s) { (void)ctx; return gp_linux_event_snapshot(r, s); }
static gp_snapshot_result real_pump(void *ctx, void *r, gp_frame_fn cb, void *user)
{ (void)ctx; return gp_linux_event_pump(r, cb, user); }

gp_multiplayer *gp_multiplayer_create(void)
{
    const gp_multiplayer_io io = {NULL, real_open, real_close, real_fd, real_snapshot, real_pump};
    return gp_multiplayer_create_with_io(&io);
}

static void close_slot(gp_multiplayer *m, slot *s)
{
    if (s->reader) m->io.close(m->io.context, s->reader);
    s->reader = NULL;
}
void gp_multiplayer_release(gp_multiplayer *m, unsigned player)
{
    if (!m || player >= GP_PLAYER_COUNT) return;
    close_slot(m, &m->players[player]);
    memset(&m->players[player], 0, sizeof(slot));
}
void gp_multiplayer_destroy(gp_multiplayer *m)
{
    unsigned i;
    if (!m) return;
    for (i = 0; i < GP_PLAYER_COUNT; ++i) gp_multiplayer_release(m, i);
    free(m);
}
gp_snapshot_result gp_multiplayer_assign(gp_multiplayer *m, unsigned player, const gp_device *d)
{
    unsigned i;
    void *reader = NULL;
    gp_snapshot initial;
    gp_snapshot_result result;
    slot *s;
    if (!m || player >= GP_PLAYER_COUNT || !selected_valid(d)) return GP_SNAPSHOT_INVALID;
    s = &m->players[player];
    for (i = 0; i < GP_PLAYER_COUNT; ++i)
        if (i != player && m->players[i].status != GP_PLAYER_EMPTY &&
            same_controller(d, &m->players[i].device)) return GP_SNAPSHOT_INVALID;
    if (s->reader && gp_device_matches(d, &s->device)) return GP_SNAPSHOT_OK;
    /* Failed replacement must not discard a working existing slot. */
    result = m->io.open(m->io.context, d, &reader);
    if (result != GP_SNAPSHOT_OK || !reader ||
        !m->io.snapshot(m->io.context, reader, &initial)) {
        if (reader) m->io.close(m->io.context, reader);
        return result == GP_SNAPSHOT_OK ? GP_SNAPSHOT_IO : result;
    }
    close_slot(m, s);
    s->device = *d;
    s->reader = reader;
    s->status = GP_PLAYER_READY;
    return GP_SNAPSHOT_OK;
}

static void disconnect(gp_multiplayer *m, unsigned i, gp_player_frame_fn cb, void *ctx)
{
    slot *s = &m->players[i];
    if (!s->reader) return;
    close_slot(m, s);
    s->status = GP_PLAYER_DISCONNECTED;
    if (cb) cb(ctx, i, s->status, NULL);
}
bool gp_multiplayer_reconcile(gp_multiplayer *m, const gp_device *devices,
    size_t count, gp_player_frame_fn cb, void *ctx)
{
    unsigned i;
    size_t j;
    if (!m || count > GP_MAX_DEVICES || (count && !devices)) return false;
    for (j = 0; j < count; ++j) if (!selected_valid(&devices[j])) return false;
    for (i = 0; i < GP_PLAYER_COUNT; ++i) {
        slot *s = &m->players[i];
        size_t exact = 0;
        bool conflict = false;
        if (!s->reader) continue;
        for (j = 0; j < count; ++j) {
            if (gp_device_matches(&s->device, &devices[j])) ++exact;
            else if (same_controller(&s->device, &devices[j])) conflict = true;
        }
        if (exact != 1 || conflict) disconnect(m, i, cb, ctx);
    }
    return true;
}
void gp_multiplayer_suspend(gp_multiplayer *m, gp_player_frame_fn cb, void *ctx)
{
    unsigned i;
    if (m) for (i = 0; i < GP_PLAYER_COUNT; ++i) disconnect(m, i, cb, ctx);
}
typedef struct { slot *s; unsigned player; gp_player_frame_fn cb; void *ctx; } dispatch;
static void frame(void *context, gp_event_result kind, const gp_snapshot *snapshot)
{
    dispatch *d = context;
    d->s->status = kind == GP_EVENT_LOST || !snapshot ? GP_PLAYER_INPUT_LOST : GP_PLAYER_READY;
    if (d->cb) d->cb(d->ctx, d->player, d->s->status,
        d->s->status == GP_PLAYER_READY ? snapshot : NULL);
}
void gp_multiplayer_pump_ready(gp_multiplayer *m,unsigned mask,gp_player_frame_fn cb,void *ctx)
{
    unsigned n;
    if (!m || !(mask&15u)) return;
    for (n = 0; n < GP_PLAYER_COUNT; ++n) {
        unsigned i = (m->first + n) % GP_PLAYER_COUNT;
        slot *s = &m->players[i];
        dispatch d = {s, i, cb, ctx};
        if ((mask&(1u<<i)) && s->reader && m->io.pump(m->io.context, s->reader, frame, &d) != GP_SNAPSHOT_OK)
            disconnect(m, i, cb, ctx);
    }
    m->first = (m->first + 1) % GP_PLAYER_COUNT;
}
void gp_multiplayer_pump(gp_multiplayer *m,gp_player_frame_fn cb,void *ctx)
{gp_multiplayer_pump_ready(m,15u,cb,ctx);}
gp_player_status gp_multiplayer_status(const gp_multiplayer *m, unsigned player)
{
    return m && player < GP_PLAYER_COUNT ? m->players[player].status : GP_PLAYER_EMPTY;
}
bool gp_multiplayer_snapshot(const gp_multiplayer *m, unsigned player, gp_snapshot *out)
{
    gp_snapshot state;
    if (!out) return false;
    memset(out, 0, sizeof(*out));
    if (!m || player >= GP_PLAYER_COUNT || m->players[player].status != GP_PLAYER_READY ||
        !m->io.snapshot(m->io.context, m->players[player].reader, &state)) return false;
    *out = state;
    return true;
}
int gp_multiplayer_fd(const gp_multiplayer *m, unsigned player)
{
    return m && player < GP_PLAYER_COUNT && m->players[player].reader ?
        m->io.fd(m->io.context, m->players[player].reader) : -1;
}

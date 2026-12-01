#include "multiplayer_internal.h"
#include "auxiliary_reader_internal.h"
#include <stdlib.h>
#include <string.h>

typedef struct {
    void *reader;
    gp_player_status status;
    gp_auxiliary_sample schema;
} aux_slot;
typedef struct {
    gp_device device;
    void *reader;
    gp_player_status status;
    gp_snapshot schema;
    aux_slot aux[2];
} slot;
struct gp_multiplayer {
    gp_multiplayer_io io;
    gp_multiplayer_aux_io aux_io;
    slot players[GP_PLAYER_COUNT];
    unsigned first,aux_first;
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

/* A reader may change values, but never the capabilities of an assigned
 * instance. Compare against the validated opening schema even after loss. */
static bool primary_schema(const gp_snapshot *a,const gp_snapshot *b)
{
    size_t i;
    if(!b||a->button_count!=b->button_count||a->axis_count!=b->axis_count||
       b->button_count>GP_MAX_BUTTONS||b->axis_count>GP_MAX_AXES)return false;
    for(i=0;i<b->button_count;i++)if(a->buttons[i].code!=b->buttons[i].code)return false;
    for(i=0;i<b->axis_count;i++){
        const gp_axis *x=&a->axes[i],*y=&b->axes[i];
        if(x->code!=y->code||x->minimum!=y->minimum||x->maximum!=y->maximum||x->flat!=y->flat)return false;
    }
    return true;
}
static bool canonical_aux(const gp_auxiliary_sample *s,gp_auxiliary_sample *out)
{
    gp_auxiliary_decoder decoder;
    return gp_auxiliary_decoder_init(&decoder,s)&&gp_auxiliary_decoder_snapshot(&decoder,out);
}
static bool aux_schema(const gp_auxiliary_sample *a,const gp_auxiliary_sample *b)
{
    unsigned i;
    if(a->kind!=b->kind)return false;
    if(a->kind==GP_AUX_MOTION){
        if(a->state.motion.mask!=b->state.motion.mask)return false;
        for(i=0;i<GP_MOTION_AXES;i++){
            const gp_motion_axis *x=&a->state.motion.axes[i],*y=&b->state.motion.axes[i];
            if(x->minimum!=y->minimum||x->maximum!=y->maximum||x->resolution!=y->resolution)return false;
        }
        return true;
    }
    if(a->kind==GP_AUX_TOUCH){
        const gp_touch_state *x=&a->state.touch,*y=&b->state.touch;
        return x->slots==y->slots&&x->xmin==y->xmin&&x->xmax==y->xmax&&x->ymin==y->ymin&&x->ymax==y->ymax;
    }
    return false;
}

gp_multiplayer *gp_multiplayer_create_with_aux_io(const gp_multiplayer_io *io,const gp_multiplayer_aux_io *aux)
{
    gp_multiplayer *m;
    if (!io || !io->open || !io->close || !io->fd || !io->snapshot || !io->pump) return NULL;
    if (aux && (!aux->open || !aux->close || !aux->fd || !aux->snapshot || !aux->pump || !aux->primary_current)) return NULL;
    m = calloc(1, sizeof(*m));
    if (m) { m->io = *io; if (aux) m->aux_io = *aux; }
    return m;
}
gp_multiplayer *gp_multiplayer_create_with_io(const gp_multiplayer_io *io)
{ return gp_multiplayer_create_with_aux_io(io,NULL); }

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
gp_multiplayer *gp_multiplayer_create_platform(const gp_multiplayer_aux_io *aux)
{
    const gp_multiplayer_io io = {NULL, real_open, real_close, real_fd, real_snapshot, real_pump};
    return gp_multiplayer_create_with_aux_io(&io,aux);
}
gp_multiplayer *gp_multiplayer_create(void)
{return gp_multiplayer_create_platform(NULL);}

static void close_aux(gp_multiplayer *m,aux_slot *a,gp_player_status next)
{
    if(a->reader)m->aux_io.close(m->aux_io.context,a->reader);
    a->reader=NULL;
    memset(&a->schema,0,sizeof a->schema);
    if(a->status!=GP_PLAYER_EMPTY)a->status=next;
}
static void close_slot(gp_multiplayer *m, slot *s)
{
    unsigned i;
    for(i=0;i<2;i++)close_aux(m,&s->aux[i],GP_PLAYER_DISCONNECTED);
    if (s->reader) m->io.close(m->io.context, s->reader);
    s->reader = NULL;
    memset(&s->schema,0,sizeof s->schema);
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
    gp_event_stream validation;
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
        !m->io.snapshot(m->io.context, reader, &initial) ||
        !gp_event_stream_init(&validation,&initial)) {
        if (reader) m->io.close(m->io.context, reader);
        return result == GP_SNAPSHOT_OK ? GP_SNAPSHOT_IO : result;
    }
    close_slot(m, s);
    memset(s->aux,0,sizeof s->aux);
    s->device = *d;
    s->reader = reader;
    s->schema = initial;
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
typedef struct { slot *s; unsigned player; gp_player_frame_fn cb; void *ctx; bool failed; } dispatch;
static void frame(void *context, gp_event_result kind, const gp_snapshot *snapshot)
{
    dispatch *d = context;
    if(d->failed)return;
    if(kind==GP_EVENT_LOST&&!snapshot)d->s->status=GP_PLAYER_INPUT_LOST;
    else if(primary_schema(&d->s->schema,snapshot)&&
            ((kind==GP_EVENT_FRAME&&d->s->status==GP_PLAYER_READY)||
             (kind==GP_EVENT_RESYNC_REQUIRED&&d->s->status==GP_PLAYER_INPUT_LOST)))d->s->status=GP_PLAYER_READY;
    else {d->failed=true;return;}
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
        dispatch d = {s, i, cb, ctx,false};
        if ((mask&(1u<<i)) && s->reader) {
            if(m->io.pump(m->io.context, s->reader, frame, &d) != GP_SNAPSHOT_OK||d.failed)
                disconnect(m, i, cb, ctx);
        }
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
        !m->io.snapshot(m->io.context, m->players[player].reader, &state)||
        !primary_schema(&m->players[player].schema,&state)) return false;
    *out = state;
    return true;
}
int gp_multiplayer_fd(const gp_multiplayer *m, unsigned player)
{
    return m && player < GP_PLAYER_COUNT && m->players[player].reader ?
        m->io.fd(m->io.context, m->players[player].reader) : -1;
}

static bool valid_aux(unsigned player,gp_auxiliary_kind kind)
{return player<GP_PLAYER_COUNT&&(kind==GP_AUX_MOTION||kind==GP_AUX_TOUCH);}

gp_snapshot_result gp_multiplayer_aux_enable(gp_multiplayer *m,unsigned player,gp_auxiliary_kind kind)
{
    slot *s;aux_slot *a;void *reader=NULL;gp_auxiliary_sample initial,canonical;
    gp_snapshot_result rc;
    if(!m||!valid_aux(player,kind))return GP_SNAPSHOT_INVALID;
    s=&m->players[player];a=&s->aux[kind-1];
    if(!s->reader||s->status!=GP_PLAYER_READY)return GP_SNAPSHOT_GONE;
    if(!m->aux_io.open)return GP_SNAPSHOT_UNSUPPORTED;
    if(!m->aux_io.primary_current(m->aux_io.context,s->reader)){
        disconnect(m,player,NULL,NULL);return GP_SNAPSHOT_GONE;
    }
    if(a->reader)return GP_SNAPSHOT_OK;
    rc=m->aux_io.open(m->aux_io.context,&s->device,kind,&reader);
    if(!m->aux_io.primary_current(m->aux_io.context,s->reader)){
        if(reader)m->aux_io.close(m->aux_io.context,reader);
        disconnect(m,player,NULL,NULL);return GP_SNAPSHOT_GONE;
    }
    if(rc!=GP_SNAPSHOT_OK||!reader||m->aux_io.fd(m->aux_io.context,reader)<0||
       !m->aux_io.snapshot(m->aux_io.context,reader,&initial)||initial.kind!=kind||!canonical_aux(&initial,&canonical)){
        if(reader)m->aux_io.close(m->aux_io.context,reader);
        return rc==GP_SNAPSHOT_OK?GP_SNAPSHOT_IO:rc;
    }
    a->reader=reader;a->status=GP_PLAYER_READY;a->schema=canonical;return GP_SNAPSHOT_OK;
}
void gp_multiplayer_aux_disable(gp_multiplayer *m,unsigned player,gp_auxiliary_kind kind)
{
    if(m&&valid_aux(player,kind))close_aux(m,&m->players[player].aux[kind-1],GP_PLAYER_EMPTY);
}
gp_player_status gp_multiplayer_aux_status(const gp_multiplayer *m,unsigned player,gp_auxiliary_kind kind)
{
    return m&&valid_aux(player,kind)?m->players[player].aux[kind-1].status:GP_PLAYER_EMPTY;
}
int gp_multiplayer_aux_fd(const gp_multiplayer *m,unsigned player,gp_auxiliary_kind kind)
{
    const aux_slot *a;
    if(!m||!valid_aux(player,kind))return -1;
    a=&m->players[player].aux[kind-1];
    return a->reader?m->aux_io.fd(m->aux_io.context,a->reader):-1;
}
bool gp_multiplayer_aux_snapshot(const gp_multiplayer *m,unsigned player,gp_auxiliary_kind kind,gp_auxiliary_sample *out)
{
    const aux_slot *a;gp_auxiliary_sample state,canonical;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!m||!valid_aux(player,kind))return false;
    a=&m->players[player].aux[kind-1];
    if(!a->reader||a->status!=GP_PLAYER_READY||!m->aux_io.snapshot(m->aux_io.context,a->reader,&state)||
       state.kind!=kind||!canonical_aux(&state,&canonical)||!aux_schema(&a->schema,&canonical))return false;
    *out=canonical;return true;
}
typedef struct {
    aux_slot *a;unsigned player;gp_auxiliary_kind kind;gp_player_aux_frame_fn cb;void *ctx;
    bool failed;
} aux_dispatch;
static void aux_frame(void *context,gp_event_result event,const gp_auxiliary_sample *sample)
{
    aux_dispatch *d=context;
    gp_auxiliary_sample canonical;
    if(d->failed)return;
    if(event==GP_EVENT_LOST&&!sample)d->a->status=GP_PLAYER_INPUT_LOST;
    else if(sample&&sample->kind==d->kind&&canonical_aux(sample,&canonical)&&aux_schema(&d->a->schema,&canonical)&&
            ((event==GP_EVENT_FRAME&&d->a->status==GP_PLAYER_READY)||
             (event==GP_EVENT_RESYNC_REQUIRED&&d->a->status==GP_PLAYER_INPUT_LOST)))d->a->status=GP_PLAYER_READY;
    else {d->failed=true;return;}
    if(d->cb)d->cb(d->ctx,d->player,d->kind,d->a->status,event==GP_EVENT_LOST?NULL:&canonical);
}
void gp_multiplayer_aux_pump_ready(gp_multiplayer *m,unsigned mask,gp_player_aux_frame_fn cb,void *ctx)
{
    unsigned n;
    if(!m||!(mask&((1u<<GP_PLAYER_AUX_COUNT)-1u)))return;
    for(n=0;n<GP_PLAYER_AUX_COUNT;n++){
        unsigned index=(m->aux_first+n)%GP_PLAYER_AUX_COUNT,player=index/2;
        gp_auxiliary_kind kind=(gp_auxiliary_kind)(1+index%2);
        aux_slot *a=&m->players[player].aux[kind-1];
        aux_dispatch d={a,player,kind,cb,ctx,false};
        if(!(mask&(1u<<index))||!a->reader)continue;
        if(m->aux_io.pump(m->aux_io.context,a->reader,aux_frame,&d)!=GP_SNAPSHOT_OK||d.failed){
            close_aux(m,a,GP_PLAYER_DISCONNECTED);
            if(cb)cb(ctx,player,kind,a->status,NULL);
        }
    }
    m->aux_first=(m->aux_first+1)%GP_PLAYER_AUX_COUNT;
}
void gp_multiplayer_aux_pump(gp_multiplayer *m,gp_player_aux_frame_fn cb,void *ctx)
{gp_multiplayer_aux_pump_ready(m,(1u<<GP_PLAYER_AUX_COUNT)-1u,cb,ctx);}

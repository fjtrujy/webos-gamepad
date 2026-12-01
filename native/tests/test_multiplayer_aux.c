#include "multiplayer_internal.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"%d: %s\n",__LINE__,#x); exit(1); } } while (0)

typedef struct {
    unsigned primary_opens,primary_closes,aux_opens,aux_closes;
    unsigned fail_primary,fail_aux,lose_aux,bad_aux,fail_after_frame,bad_open;
    unsigned stale_primary,stale_during_open,bad_schema,bad_initial;
    unsigned sequence[GP_PLAYER_AUX_COUNT],count,losses,disconnects;
} fixture;
typedef struct { unsigned index; bool lost; gp_auxiliary_sample sample; } reader;
static gp_device device(unsigned i)
{
    gp_device d={.bus=5,.vendor=0x054c,.product=0x0ce6};
    snprintf(d.event,sizeof d.event,"event%u",i);
    snprintf(d.sysfs,sizeof d.sysfs,"/devices/pad%u/input/input%u",i,i);
    snprintf(d.unique,sizeof d.unique,"02:00:00:00:00:%02X",i);
    return d;
}
static gp_snapshot_result primary_open(void *ctx,const gp_device *d,void **out)
{
    fixture *f=ctx;reader *r=calloc(1,sizeof *r);CHECK(r);
    r->index=(unsigned)atoi(d->event+5);f->primary_opens++;*out=r;return GP_SNAPSHOT_OK;
}
static void primary_close(void *ctx,void *r){((fixture *)ctx)->primary_closes++;free(r);}
static int fd(void *ctx,void *r){(void)ctx;return (int)((reader *)r)->index;}
static bool primary_snapshot(void *ctx,void *r,gp_snapshot *s)
{(void)ctx;(void)r;memset(s,0,sizeof *s);return gp_snapshot_add_button(s,304,false);}
static gp_snapshot_result primary_pump(void *ctx,void *r,gp_frame_fn cb,void *user)
{
    fixture *f=ctx;gp_snapshot s;
    if(((reader *)r)->index==f->fail_primary)return GP_SNAPSHOT_GONE;
    CHECK(primary_snapshot(ctx,r,&s));cb(user,GP_EVENT_FRAME,&s);return GP_SNAPSHOT_OK;
}
static gp_snapshot_result aux_open(void *ctx,const gp_device *d,gp_auxiliary_kind kind,void **out)
{
    fixture *f=ctx;reader *r=calloc(1,sizeof *r);unsigned i;CHECK(r);
    r->index=100+2*(unsigned)atoi(d->event+5)+(unsigned)kind-1;
    r->sample.kind=kind;
    if(kind==GP_AUX_MOTION){
        r->sample.state.motion.mask=7;
        for(i=0;i<3;i++)r->sample.state.motion.axes[i]=(gp_motion_axis){0,-100,100,10};
    }else{
        r->sample.state.touch=(gp_touch_state){.slots=1,.xmax=1919,.ymax=1079};
        r->sample.state.touch.contacts[0].tracking_id=-1;
    }
    f->aux_opens++;*out=r;
    if(r->index==f->bad_initial)r->sample.state.motion.mask=1;
    if(r->index==f->stale_during_open)f->stale_primary=(unsigned)atoi(d->event+5);
    if(r->index==f->bad_open)return GP_SNAPSHOT_PERMISSION;
    return GP_SNAPSHOT_OK;
}
static void aux_close(void *ctx,void *r){((fixture *)ctx)->aux_closes++;free(r);}
static bool primary_current(void *ctx,void *p)
{return ((fixture *)ctx)->stale_primary!=((reader *)p)->index;}
static bool aux_snapshot(void *ctx,void *p,gp_auxiliary_sample *s)
{reader *r=p;(void)ctx;if(r->lost)return false;*s=r->sample;return true;}
static gp_snapshot_result aux_pump(void *ctx,void *p,gp_auxiliary_frame_fn cb,void *user)
{
    fixture *f=ctx;reader *r=p;
    if(r->index==f->fail_aux)return GP_SNAPSHOT_GONE;
    if(r->index==f->lose_aux){r->lost=true;cb(user,GP_EVENT_LOST,NULL);return GP_SNAPSHOT_OK;}
    if(r->index==f->bad_aux){cb(user,GP_EVENT_FRAME,NULL);return GP_SNAPSHOT_OK;}
    if(r->index==f->bad_schema){
        gp_auxiliary_sample invalid=r->sample;
        if(invalid.kind==GP_AUX_MOTION)invalid.state.motion.axes[0].resolution++;
        else invalid.state.touch.xmax++;
        cb(user,GP_EVENT_FRAME,&invalid);cb(user,GP_EVENT_FRAME,&r->sample);return GP_SNAPSHOT_OK;
    }
    if(r->sample.kind==GP_AUX_MOTION)r->sample.state.motion.axes[0].value++;
    else r->sample.state.touch.clicked=!r->sample.state.touch.clicked;
    cb(user,r->lost?GP_EVENT_RESYNC_REQUIRED:GP_EVENT_FRAME,&r->sample);r->lost=false;
    return r->index==f->fail_after_frame?GP_SNAPSHOT_GONE:GP_SNAPSHOT_OK;
}
static void notify(void *ctx,unsigned player,gp_auxiliary_kind kind,gp_player_status status,const gp_auxiliary_sample *s)
{
    fixture *f=ctx;
    if(status==GP_PLAYER_READY){CHECK(s&&s->kind==kind&&f->count<GP_PLAYER_AUX_COUNT);f->sequence[f->count++]=2*player+kind-1;}
    else{CHECK(!s);if(status==GP_PLAYER_INPUT_LOST)f->losses++;else{CHECK(status==GP_PLAYER_DISCONNECTED);f->disconnects++;}}
}
int main(void)
{
    fixture f={0};gp_device d[4],replacement;
    const gp_multiplayer_io io={&f,primary_open,primary_close,fd,primary_snapshot,primary_pump};
    const gp_multiplayer_aux_io aux={&f,aux_open,aux_close,fd,aux_snapshot,aux_pump,primary_current};
    gp_multiplayer *m=gp_multiplayer_create_with_aux_io(&io,&aux);
    gp_auxiliary_sample sample;unsigned i,j,n;
    CHECK(m&&gp_multiplayer_aux_enable(m,0,GP_AUX_MOTION)==GP_SNAPSHOT_GONE);
    CHECK(gp_multiplayer_aux_enable(m,4,GP_AUX_MOTION)==GP_SNAPSHOT_INVALID);
    CHECK(gp_multiplayer_aux_enable(m,0,(gp_auxiliary_kind)3)==GP_SNAPSHOT_INVALID);
    for(i=0;i<4;i++){
        d[i]=device(i+1);CHECK(gp_multiplayer_assign(m,i,&d[i])==GP_SNAPSHOT_OK);
        for(j=1;j<=2;j++){
            gp_auxiliary_kind kind=(gp_auxiliary_kind)j;
            CHECK(gp_multiplayer_aux_status(m,i,kind)==GP_PLAYER_EMPTY);
            CHECK(gp_multiplayer_aux_enable(m,i,kind)==GP_SNAPSHOT_OK);
            CHECK(gp_multiplayer_aux_enable(m,i,kind)==GP_SNAPSHOT_OK);
            CHECK(gp_multiplayer_aux_fd(m,i,kind)==(int)(102+2*i+j-1));
        }
    }
    CHECK(f.primary_opens==4&&f.aux_opens==8);
    for(n=0;n<10000;n++){
        f.count=0;gp_multiplayer_pump(m,NULL,NULL);gp_multiplayer_aux_pump(m,notify,&f);
        CHECK(f.count==8);
        for(i=0;i<8;i++)CHECK(f.sequence[i]==(n+i)%8);
        for(i=0;i<4;i++){
            CHECK(gp_multiplayer_aux_snapshot(m,i,GP_AUX_MOTION,&sample)&&sample.state.motion.axes[0].value==(int32_t)n+1);
            CHECK(gp_multiplayer_aux_snapshot(m,i,GP_AUX_TOUCH,&sample)&&sample.state.touch.clicked==((n&1)==0));
        }
    }
    f.count=0;gp_multiplayer_aux_pump_ready(m,1u<<3,notify,&f);
    CHECK(f.count==1&&f.sequence[0]==3);
    f.lose_aux=102;f.count=0;gp_multiplayer_aux_pump(m,notify,&f);
    CHECK(f.losses==1&&f.count==7&&gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_INPUT_LOST);
    CHECK(!gp_multiplayer_aux_snapshot(m,0,GP_AUX_MOTION,&sample)&&!sample.kind);
    CHECK(gp_multiplayer_aux_snapshot(m,0,GP_AUX_TOUCH,&sample));
    f.lose_aux=0;f.count=0;gp_multiplayer_aux_pump(m,notify,&f);
    CHECK(f.count==8&&gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_READY);
    f.fail_aux=105;f.bad_aux=106;f.fail_after_frame=109;f.count=0;gp_multiplayer_aux_pump(m,notify,&f);
    CHECK(f.disconnects==3&&f.count==6&&f.aux_closes==3);
    CHECK(gp_multiplayer_status(m,1)==GP_PLAYER_READY&&gp_multiplayer_aux_status(m,1,GP_AUX_MOTION)==GP_PLAYER_READY);
    CHECK(gp_multiplayer_aux_status(m,1,GP_AUX_TOUCH)==GP_PLAYER_DISCONNECTED);
    f.bad_open=105;CHECK(gp_multiplayer_aux_enable(m,1,GP_AUX_TOUCH)==GP_SNAPSHOT_PERMISSION&&f.aux_closes==4);
    f.bad_open=f.fail_aux=f.bad_aux=f.fail_after_frame=0;
    CHECK(gp_multiplayer_aux_enable(m,1,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
    CHECK(gp_multiplayer_aux_enable(m,2,GP_AUX_MOTION)==GP_SNAPSHOT_OK);
    CHECK(gp_multiplayer_aux_enable(m,3,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
    f.fail_primary=1;gp_multiplayer_pump(m,NULL,NULL);
    CHECK(gp_multiplayer_status(m,0)==GP_PLAYER_DISCONNECTED);
    CHECK(gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_DISCONNECTED);
    CHECK(gp_multiplayer_aux_fd(m,0,GP_AUX_TOUCH)==-1);
    CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_MOTION)==GP_SNAPSHOT_GONE);
    CHECK(gp_multiplayer_assign(m,0,&d[0])==GP_SNAPSHOT_OK);
    CHECK(gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_EMPTY);
    /* A reused primary event number must never acquire a new sensor for
     * the stale primary handle, including during an otherwise successful open. */
    f.stale_during_open=102;
    CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_MOTION)==GP_SNAPSHOT_GONE);
    CHECK(gp_multiplayer_status(m,0)==GP_PLAYER_DISCONNECTED&&gp_multiplayer_aux_fd(m,0,GP_AUX_MOTION)==-1);
    f.stale_during_open=0;f.stale_primary=0;
    CHECK(gp_multiplayer_assign(m,0,&d[0])==GP_SNAPSHOT_OK);
    CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_MOTION)==GP_SNAPSHOT_OK);
    f.stale_primary=1;
    CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_TOUCH)==GP_SNAPSHOT_GONE);
    CHECK(gp_multiplayer_status(m,0)==GP_PLAYER_DISCONNECTED&&gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_DISCONNECTED);
    f.stale_primary=0;
    replacement=device(9);CHECK(gp_multiplayer_assign(m,1,&replacement)==GP_SNAPSHOT_OK);
    CHECK(gp_multiplayer_aux_status(m,1,GP_AUX_TOUCH)==GP_PLAYER_EMPTY);
    gp_multiplayer_aux_disable(m,2,GP_AUX_MOTION);CHECK(gp_multiplayer_aux_status(m,2,GP_AUX_MOTION)==GP_PLAYER_EMPTY);
    CHECK(gp_multiplayer_reconcile(m,d,3,NULL,NULL));
    CHECK(gp_multiplayer_aux_status(m,3,GP_AUX_TOUCH)==GP_PLAYER_DISCONNECTED);
    gp_multiplayer_suspend(m,NULL,NULL);
    CHECK(f.primary_opens==f.primary_closes&&f.aux_opens==f.aux_closes);
    CHECK(gp_multiplayer_assign(m,0,&d[0])==GP_SNAPSHOT_OK);
    f.bad_initial=102;CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_MOTION)==GP_SNAPSHOT_IO);
    CHECK(gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_EMPTY);
    f.bad_initial=0;CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_MOTION)==GP_SNAPSHOT_OK);
    CHECK(gp_multiplayer_aux_enable(m,0,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
    f.bad_schema=102;f.count=0;gp_multiplayer_aux_pump(m,notify,&f);
    CHECK(f.count==1&&f.sequence[0]==1&&gp_multiplayer_aux_status(m,0,GP_AUX_MOTION)==GP_PLAYER_DISCONNECTED);
    CHECK(gp_multiplayer_status(m,0)==GP_PLAYER_READY&&gp_multiplayer_aux_status(m,0,GP_AUX_TOUCH)==GP_PLAYER_READY);
    gp_multiplayer_suspend(m,NULL,NULL);
    CHECK(f.primary_opens==f.primary_closes&&f.aux_opens==f.aux_closes);
    gp_multiplayer_destroy(m);
    puts("Four-player auxiliary ownership, 80000 callbacks, isolated loss/failure, explicit reopen and cleanup passed");return 0;
}

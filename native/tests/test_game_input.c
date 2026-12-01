#include "gamepad/game_input.h"
#include "multiplayer_internal.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {unsigned id;gp_snapshot snapshot;gp_auxiliary_sample aux;bool lost;} reader;
typedef struct {
    unsigned opens,closes,fail_primary,lose_primary,invalid_hat,fail_aux,lose_aux,template_device;
    unsigned primary_pumps[4],aux_pumps[8];
} fixture;
static gp_device device(unsigned i)
{
    gp_device d={.bus=5,.vendor=1356,.product=3302,.version=1};
    snprintf(d.event,sizeof d.event,"event%u",i+1);
    snprintf(d.sysfs,sizeof d.sysfs,"/devices/pad%u/input/input%u",i,i);
    snprintf(d.unique,sizeof d.unique,"02:00:00:00:00:%02X",i+1);return d;
}
static unsigned index_of(const gp_device *d){unsigned i=(unsigned)atoi(d->event+5);CHECK(i>=1&&i<=4);return i-1;}
static gp_controller_profile profile(const gp_device *d)
{
    gp_controller_profile p;char text[256];
    int n=snprintf(text,sizeof text,"WGP-PAD-2\n%s/5/1356/3302/1/304\nP 0\nB 0 304\nA 6 16 -1 1 0 0 0\nEND\n",d->unique);
    CHECK(n>0&&n<(int)sizeof text&&gp_controller_profile_parse(text,(size_t)n,&p));return p;
}
static gp_snapshot_result primary_open(void *ctx,const gp_device *d,void **out)
{
    fixture *f=ctx;reader *r=calloc(1,sizeof *r);CHECK(r);r->id=index_of(d)+1;
    CHECK(gp_snapshot_add_button(&r->snapshot,304,false)&&gp_snapshot_add_axis(&r->snapshot,16,0,-1,1,0));
    if(f->template_device==r->id)CHECK(gp_snapshot_add_button(&r->snapshot,305,false)&&gp_snapshot_add_button(&r->snapshot,307,false)&&gp_snapshot_add_button(&r->snapshot,308,false));
    f->opens++;*out=r;return GP_SNAPSHOT_OK;
}
static gp_snapshot_result aux_open(void *ctx,const gp_device *d,gp_auxiliary_kind kind,void **out)
{
    fixture *f=ctx;reader *r=calloc(1,sizeof *r);unsigned i;CHECK(r);r->id=1+2*index_of(d)+kind-1;r->aux.kind=kind;
    if(kind==GP_AUX_MOTION){r->aux.state.motion.mask=7;for(i=0;i<3;i++)r->aux.state.motion.axes[i]=(gp_motion_axis){0,-100,100,1};}
    else {r->aux.state.touch=(gp_touch_state){.slots=1,.xmax=10,.ymax=10};r->aux.state.touch.contacts[0].tracking_id=-1;}
    f->opens++;*out=r;return GP_SNAPSHOT_OK;
}
static void close_reader(void *ctx,void *r){((fixture *)ctx)->closes++;free(r);}
static int fd(void *ctx,void *r){(void)ctx;return (int)((reader *)r)->id;}
static bool current(void *ctx,void *r){return ((fixture *)ctx)->fail_primary!=((reader *)r)->id;}
static bool primary_snapshot(void *ctx,void *p,gp_snapshot *s){reader *r=p;(void)ctx;if(r->lost)return false;*s=r->snapshot;return true;}
static bool aux_snapshot(void *ctx,void *p,gp_auxiliary_sample *s){reader *r=p;(void)ctx;if(r->lost)return false;*s=r->aux;return true;}
static gp_snapshot_result primary_pump(void *ctx,void *p,gp_frame_fn cb,void *user)
{
    fixture *f=ctx;reader *r=p;f->primary_pumps[r->id-1]++;
    if(f->fail_primary==r->id)return GP_SNAPSHOT_GONE;
    if(f->lose_primary==r->id){r->lost=true;cb(user,GP_EVENT_LOST,NULL);return GP_SNAPSHOT_OK;}
    if(r->lost){r->lost=false;r->snapshot.buttons[0].pressed=true;cb(user,GP_EVENT_RESYNC_REQUIRED,&r->snapshot);return GP_SNAPSHOT_OK;}
    if(f->invalid_hat==r->id){r->snapshot.axes[0].value=2;cb(user,GP_EVENT_FRAME,&r->snapshot);return GP_SNAPSHOT_OK;}
    r->snapshot.axes[0].value=0;r->snapshot.buttons[0].pressed=true;cb(user,GP_EVENT_FRAME,&r->snapshot);
    r->snapshot.buttons[0].pressed=false;cb(user,GP_EVENT_FRAME,&r->snapshot);return GP_SNAPSHOT_OK;
}
static gp_snapshot_result aux_pump(void *ctx,void *p,gp_auxiliary_frame_fn cb,void *user)
{
    fixture *f=ctx;reader *r=p;f->aux_pumps[r->id-1]++;
    if(f->fail_aux==r->id)return GP_SNAPSHOT_GONE;
    if(f->lose_aux==r->id){r->lost=true;cb(user,GP_EVENT_LOST,NULL);return GP_SNAPSHOT_OK;}
    if(r->lost){r->lost=false;cb(user,GP_EVENT_RESYNC_REQUIRED,&r->aux);return GP_SNAPSHOT_OK;}
    if(r->aux.kind==GP_AUX_MOTION){r->aux.state.motion.axes[0].value=100;cb(user,GP_EVENT_FRAME,&r->aux);r->aux.state.motion.axes[0].value=-100;}
    else{
        gp_touch_state *s=&r->aux.state.touch;s->contacts[0]=(gp_touch_contact){1,2,3,true,true};s->clicked=true;cb(user,GP_EVENT_FRAME,&r->aux);
        s->contacts[0].tracking_id=-1;s->clicked=false;
    }
    cb(user,GP_EVENT_FRAME,&r->aux);return GP_SNAPSHOT_OK;
}
int main(void)
{
    fixture f={0};gp_device d[4];gp_controller_profile profiles[4];gp_game_frame frame;
    const gp_multiplayer_io io={&f,primary_open,close_reader,fd,primary_snapshot,primary_pump};
    const gp_multiplayer_aux_io aux={&f,aux_open,close_reader,fd,aux_snapshot,aux_pump,current};
    gp_multiplayer *m=gp_multiplayer_create_with_aux_io(&io,&aux);gp_game_input *g;unsigned i,n;
    CHECK(m&&!gp_game_input_create(NULL));
    for(i=0;i<4;i++){d[i]=device(i);profiles[i]=profile(&d[i]);}
    CHECK(gp_multiplayer_assign(m,0,&d[0])==GP_SNAPSHOT_OK&&!gp_game_input_create(m));gp_multiplayer_release(m,0);
    g=gp_game_input_create(m);CHECK(g);
    CHECK(!gp_game_input_take(g,4,&frame)&&!frame.actions.ready);
    CHECK(gp_game_input_assign(g,0,&d[0],&profiles[1])==GP_SNAPSHOT_INVALID);
    CHECK(gp_game_input_take(g,0,&frame)&&frame.primary_status==GP_PLAYER_EMPTY&&!frame.actions.ready);
    for(i=0;i<4;i++){
        CHECK(gp_game_input_assign(g,i,&d[i],&profiles[i])==GP_SNAPSHOT_OK);
        CHECK(gp_game_input_aux_enable(g,i,GP_AUX_MOTION)==GP_SNAPSHOT_OK);
        CHECK(gp_game_input_aux_enable(g,i,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
        CHECK(gp_game_input_take(g,i,&frame)&&frame.actions.ready&&frame.motion.ready&&frame.touch.ready&&!frame.actions.presses[0]);
    }
    CHECK(gp_game_input_assign(g,0,&d[0],&profiles[0])==GP_SNAPSHOT_INVALID);
    /* Explicit masks and 4 independent tick consumers. */
    gp_game_input_pump_ready(g,(gp_multiplayer_ready){4,1u<<5});
    CHECK(gp_game_input_take(g,2,&frame)&&frame.actions.presses[0]==1&&frame.actions.releases[0]==1&&frame.touch.begins[0]==1);
    CHECK(gp_game_input_take(g,0,&frame)&&!frame.actions.presses[0]&&!frame.touch.begins[0]);
    for(n=0;n<10000;n++)gp_game_input_pump(g);
    for(i=0;i<4;i++){
        CHECK(gp_game_input_take(g,i,&frame)&&frame.actions.presses[0]==10000&&frame.actions.releases[0]==10000);
        CHECK(frame.motion.samples==20000&&frame.motion.minimum[0]==-32767&&frame.motion.maximum[0]==32767);
        CHECK(frame.touch.begins[0]==10000&&frame.touch.ends[0]==10000&&frame.touch.click_presses==10000&&frame.touch.click_releases==10000);
        CHECK(gp_game_input_take(g,i,&frame)&&!frame.actions.presses[0]&&!frame.motion.samples&&!frame.touch.click_presses);
    }
    f.lose_primary=1;f.lose_aux=3;gp_game_input_pump(g);
    CHECK(gp_game_input_take(g,0,&frame)&&frame.primary_status==GP_PLAYER_INPUT_LOST&&!frame.actions.ready&&frame.actions.discontinuity&&frame.motion.ready);
    CHECK(gp_game_input_take(g,1,&frame)&&frame.primary_status==GP_PLAYER_READY&&frame.motion_status==GP_PLAYER_INPUT_LOST&&!frame.motion.ready&&frame.touch.ready);
    {gp_multiplayer_ready lost=gp_game_input_lost(g);CHECK(lost.primary==1&&lost.auxiliary==4);}
    f.lose_primary=f.lose_aux=0;gp_game_input_pump_ready(g,gp_game_input_lost(g));
    CHECK(gp_game_input_take(g,0,&frame)&&frame.actions.ready&&!frame.actions.presses[0]&&frame.actions.state.buttons_pressed&1);
    CHECK(gp_game_input_take(g,1,&frame)&&frame.motion.ready&&!frame.motion.samples);
    f.invalid_hat=2;gp_game_input_pump(g);
    CHECK(gp_game_input_take(g,1,&frame)&&frame.primary_status==GP_PLAYER_READY&&!frame.actions.ready&&frame.actions.discontinuity);
    f.invalid_hat=0;gp_game_input_pump(g);
    CHECK(gp_game_input_take(g,1,&frame)&&frame.actions.ready&&!frame.actions.presses[0]&&frame.actions.releases[0]==1);
    f.fail_aux=8;gp_game_input_pump(g);
    CHECK(gp_game_input_take(g,3,&frame)&&frame.actions.ready&&frame.motion.ready&&frame.touch_status==GP_PLAYER_DISCONNECTED&&!frame.touch.ready&&frame.touch.discontinuity);
    f.fail_aux=0;CHECK(gp_game_input_aux_enable(g,3,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
    CHECK(gp_game_input_take(g,3,&frame)&&frame.touch.ready&&!frame.touch.begins[0]);
    f.fail_primary=3;n=f.aux_pumps[4];gp_game_input_pump(g);
    CHECK(f.aux_pumps[4]==n&&gp_game_input_take(g,2,&frame)&&frame.primary_status==GP_PLAYER_DISCONNECTED&&!frame.actions.ready&&!frame.touch.ready&&!frame.motion.ready);
    CHECK(gp_game_input_assign(g,2,&d[2],&profiles[2])==GP_SNAPSHOT_INVALID);
    gp_game_input_release(g,2);f.fail_primary=0;
    CHECK(gp_game_input_assign(g,2,&d[2],&profiles[2])==GP_SNAPSHOT_OK);
    CHECK(gp_game_input_take(g,2,&frame)&&frame.actions.ready&&frame.actions.discontinuity&&!frame.actions.presses[0]&&frame.touch_status==GP_PLAYER_EMPTY);
    gp_game_input_aux_disable(g,0,GP_AUX_TOUCH);
    CHECK(gp_game_input_take(g,0,&frame)&&frame.touch_status==GP_PLAYER_EMPTY&&!frame.touch.ready&&frame.touch.discontinuity);
    CHECK(!gp_game_input_reconcile(g,NULL,1));
    for(i=0;i<4;i++)CHECK(gp_game_input_take(g,i,&frame)&&frame.primary_status==GP_PLAYER_DISCONNECTED&&!frame.actions.ready&&!frame.motion.ready&&!frame.touch.ready);
    /* A generic controller can use a manually chosen, nonpersistent map. */
    gp_game_input_release(g,0);d[0].unique[0]=0;d[0].vendor=1;d[0].product=2;
    {
        gp_mapping map={0};
        map.button_count=1;map.buttons[0]=(gp_button_binding){305,GP_SOUTH};
        CHECK(gp_game_input_assign_mapping(g,0,&d[0],&map)==GP_SNAPSHOT_INVALID);
        CHECK(gp_game_input_take(g,0,&frame)&&frame.primary_status==GP_PLAYER_EMPTY);
        map.buttons[0].code=304;
        CHECK(gp_game_input_assign_mapping(g,0,&d[0],&map)==GP_SNAPSHOT_OK);
        map.buttons[0].action=GP_EAST; /* owner copies the selected mapping */
        gp_game_input_pump(g);
        CHECK(gp_game_input_take(g,0,&frame)&&frame.actions.ready&&frame.actions.presses[GP_SOUTH]==1&&!frame.actions.presses[GP_EAST]);
    }
    gp_game_input_release(g,0);
    {
        gp_session_profile session;
        const char text[]="WGP-SESSION-1\n5/1/2/1\nK 304\nS 16 -1 1 0\nB 0 304\nEND\n";
        CHECK(gp_session_profile_parse(text,sizeof text-1,&session));
        f.template_device=1; /* Opening schema contains unexpected buttons. */
        CHECK(gp_game_input_assign_session(g,0,&d[0],&session)==GP_SNAPSHOT_INVALID);
        CHECK(gp_game_input_take(g,0,&frame)&&frame.primary_status==GP_PLAYER_EMPTY);
        f.template_device=0;
        CHECK(gp_game_input_assign_session(g,0,&d[0],&session)==GP_SNAPSHOT_OK);
        gp_game_input_pump(g);
        CHECK(gp_game_input_take(g,0,&frame)&&frame.actions.ready&&frame.actions.presses[GP_SOUTH]==1);
        gp_game_input_release(g,0);
    }
    {
        gp_mapping_template kind=GP_TEMPLATE_STANDARD_LINUX;
        f.template_device=1;
        CHECK(gp_game_input_assign_suggested(g,0,&d[0],&kind)==GP_SNAPSHOT_INVALID&&kind==GP_TEMPLATE_NONE);
        CHECK(gp_game_input_take(g,0,&frame)&&frame.primary_status==GP_PLAYER_EMPTY);
        d[0].vendor=1356;d[0].product=3302;
        CHECK(gp_game_input_assign_suggested(g,0,&d[0],&kind)==GP_SNAPSHOT_OK&&kind==GP_TEMPLATE_STANDARD_LINUX);
        gp_game_input_pump(g);
        CHECK(gp_game_input_take(g,0,&frame)&&frame.actions.ready&&(frame.actions.state.buttons_available&15)==15&&frame.actions.presses[GP_SOUTH]==1);
    }
    gp_game_input_destroy(g);CHECK(f.opens==f.closes);gp_multiplayer_destroy(m);
    puts("Game tick input owner: 4 players, 240000 callbacks, independent loss/failure, explicit replacement and cleanup passed");return 0;
}

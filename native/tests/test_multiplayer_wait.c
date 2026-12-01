#define _POSIX_C_SOURCE 200809L
#include "multiplayer_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
enum { CHANNELS=GP_PLAYER_COUNT+GP_PLAYER_AUX_COUNT };
typedef struct {int pipes[2];gp_auxiliary_kind kind;bool lost;unsigned pumps;} reader;
typedef struct {reader channels[CHANNELS];unsigned closes;} fixture;
static gp_device device(unsigned i)
{
    gp_device d={.bus=5,.vendor=0x054c,.product=0x0ce6};
    snprintf(d.event,sizeof d.event,"event%u",i+1);
    snprintf(d.sysfs,sizeof d.sysfs,"/devices/pad%u/input/input%u",i+1,i+1);
    return d;
}
static unsigned index_of(const gp_device *d){unsigned n=(unsigned)atoi(d->event+5);CHECK(n>=1&&n<=4);return n-1;}
static gp_snapshot_result primary_open(void *ctx,const gp_device *d,void **out)
{fixture *f=ctx;*out=&f->channels[index_of(d)];return GP_SNAPSHOT_OK;}
static gp_snapshot_result aux_open(void *ctx,const gp_device *d,gp_auxiliary_kind k,void **out)
{fixture *f=ctx;reader *r=&f->channels[GP_PLAYER_COUNT+2*index_of(d)+k-1];r->kind=k;*out=r;return GP_SNAPSHOT_OK;}
static void close_reader(void *ctx,void *p)
{fixture *f=ctx;reader *r=p;CHECK(r->pipes[0]>=0);close(r->pipes[0]);r->pipes[0]=-1;f->closes++;}
static int fd(void *ctx,void *p){(void)ctx;return ((reader *)p)->pipes[0];}
static bool current(void *ctx,void *p){return fd(ctx,p)>=0;}
static bool primary_snapshot(void *ctx,void *p,gp_snapshot *s)
{(void)ctx;if(((reader *)p)->lost)return false;memset(s,0,sizeof *s);return gp_snapshot_add_button(s,304,false);}
static bool aux_snapshot(void *ctx,void *p,gp_auxiliary_sample *s)
{
    reader *r=p;unsigned i;(void)ctx;if(r->lost)return false;
    memset(s,0,sizeof *s);s->kind=r->kind;
    if(r->kind==GP_AUX_MOTION){s->state.motion.mask=7;for(i=0;i<3;i++)s->state.motion.axes[i]=(gp_motion_axis){0,-100,100,1};}
    else{s->state.touch=(gp_touch_state){.slots=1,.xmax=10,.ymax=10};s->state.touch.contacts[0].tracking_id=-1;}
    return true;
}
static int next(reader *r)
{
    char ch;ssize_t n=read(r->pipes[0],&ch,1);r->pumps++;
    if(n==1)return ch;
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return 0;
    return -1;
}
static gp_snapshot_result primary_pump(void *ctx,void *p,gp_frame_fn cb,void *user)
{
    reader *r=p;gp_snapshot s;int n=next(r);bool was_lost=r->lost;
    if(n<0)return GP_SNAPSHOT_GONE;
    if(n=='L'){r->lost=true;cb(user,GP_EVENT_LOST,NULL);}
    else if(n||was_lost){r->lost=false;CHECK(primary_snapshot(ctx,p,&s));cb(user,was_lost?GP_EVENT_RESYNC_REQUIRED:GP_EVENT_FRAME,&s);}
    return GP_SNAPSHOT_OK;
}
static gp_snapshot_result aux_pump(void *ctx,void *p,gp_auxiliary_frame_fn cb,void *user)
{
    reader *r=p;gp_auxiliary_sample s;int n=next(r);bool was_lost=r->lost;
    if(n<0)return GP_SNAPSHOT_GONE;
    if(n=='L'){r->lost=true;cb(user,GP_EVENT_LOST,NULL);}
    else if(n||was_lost){r->lost=false;CHECK(aux_snapshot(ctx,p,&s));cb(user,was_lost?GP_EVENT_RESYNC_REQUIRED:GP_EVENT_FRAME,&s);}
    return GP_SNAPSHOT_OK;
}
static void send(fixture *f,unsigned i,char ch){CHECK(write(f->channels[i].pipes[1],&ch,1)==1);}
static void service(gp_multiplayer *m,gp_multiplayer_ready r)
{gp_multiplayer_pump_ready(m,r.primary,NULL,NULL);gp_multiplayer_aux_pump_ready(m,r.auxiliary,NULL,NULL);}
int main(void)
{
    fixture f={0};const gp_multiplayer_io io={&f,primary_open,close_reader,fd,primary_snapshot,primary_pump};
    const gp_multiplayer_aux_io aux={&f,aux_open,close_reader,fd,aux_snapshot,aux_pump,current};
    gp_multiplayer *m=gp_multiplayer_create_with_aux_io(&io,&aux);
    gp_multiplayer_ready r={15,255};unsigned i;
    CHECK(m&&gp_multiplayer_wait(NULL,0,&r)==-1&&errno==EINVAL&&!r.primary&&!r.auxiliary);
    CHECK(gp_multiplayer_wait(m,-1,&r)==-1&&errno==EINVAL);
    CHECK(gp_multiplayer_wait(m,GP_PLAYER_WAIT_MAX_MS+1,&r)==-1&&errno==EINVAL);
    CHECK(gp_multiplayer_wait(m,0,NULL)==-1&&errno==EINVAL);
    CHECK(gp_multiplayer_wait(m,0,&r)==0&&!r.primary&&!r.auxiliary);
    for(i=0;i<CHANNELS;i++)CHECK(pipe(f.channels[i].pipes)==0&&fcntl(f.channels[i].pipes[0],F_SETFL,O_NONBLOCK)==0);
    for(i=0;i<GP_PLAYER_COUNT;i++){
        gp_device d=device(i);CHECK(gp_multiplayer_assign(m,i,&d)==GP_SNAPSHOT_OK);
        CHECK(gp_multiplayer_aux_enable(m,i,GP_AUX_MOTION)==GP_SNAPSHOT_OK);
        CHECK(gp_multiplayer_aux_enable(m,i,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
    }
    send(&f,2,'F');send(&f,5,'F');send(&f,11,'F');
    CHECK(gp_multiplayer_wait(m,100,&r)==3&&r.primary==4&&r.auxiliary==130);
    service(m,r);CHECK(gp_multiplayer_wait(m,0,&r)==0&&!r.primary&&!r.auxiliary);
    for(i=0;i<CHANNELS;i++)CHECK(f.channels[i].pumps==((i==2||i==5||i==11)?1u:0u));
    for(i=0;i<CHANNELS;i++)send(&f,i,'F');
    CHECK(gp_multiplayer_wait(m,100,&r)==CHANNELS&&r.primary==15&&r.auxiliary==255);service(m,r);
    send(&f,1,'L');send(&f,8,'L');
    CHECK(gp_multiplayer_wait(m,100,&r)==2&&r.primary==2&&r.auxiliary==16);service(m,r);
    CHECK(gp_multiplayer_wait(m,0,&r)==0&&!r.primary&&!r.auxiliary);
    r=gp_multiplayer_lost(m);CHECK(r.primary==2&&r.auxiliary==16);service(m,r);
    r=gp_multiplayer_lost(m);CHECK(!r.primary&&!r.auxiliary);
    /* HUP on one sensor is serviced, not mistaken for idle. */
    close(f.channels[7].pipes[1]);f.channels[7].pipes[1]=-1;
    CHECK(gp_multiplayer_wait(m,100,&r)==1&&!r.primary&&r.auxiliary==8);service(m,r);
    CHECK(gp_multiplayer_aux_status(m,1,GP_AUX_TOUCH)==GP_PLAYER_DISCONNECTED&&gp_multiplayer_status(m,1)==GP_PLAYER_READY);
    /* Primary and sensor both readable, but primary removal is handled first. */
    close(f.channels[0].pipes[1]);f.channels[0].pipes[1]=-1;send(&f,4,'F');send(&f,5,'F');
    CHECK(gp_multiplayer_wait(m,100,&r)==3&&r.primary==1&&r.auxiliary==3);
    i=f.channels[4].pumps;service(m,r);CHECK(f.channels[4].pumps==i&&gp_multiplayer_aux_fd(m,0,GP_AUX_MOTION)==-1);
    CHECK(gp_multiplayer_wait(m,0,&r)==0&&!r.primary&&!r.auxiliary);
    gp_multiplayer_destroy(m);CHECK(f.closes==CHANNELS);
    for(i=0;i<CHANNELS;i++)if(f.channels[i].pipes[1]>=0)close(f.channels[i].pipes[1]);
    puts("Combined wait: twelve nonblocking pipes, selective readiness, loss-only retry, isolated HUP and primary-first teardown passed");return 0;
}

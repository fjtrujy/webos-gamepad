#define _POSIX_C_SOURCE 200809L
#include "capture_session.h"
#include "capture_wait.h"
#include "multiplayer_internal.h"
#include "event_reader_internal.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {int fd;gp_event_stream stream;unsigned pumps,resyncs;} reader;
typedef struct {int pipes[4][2];reader r[4];unsigned sequence[64],count,closes;} fixture;
static gp_snapshot_result open_reader(void *ctx,const gp_device *d,void **out)
{
    fixture *f=ctx;unsigned i=(unsigned)(d->event[5]-'1');gp_snapshot s={0};
    CHECK(i<4);reader *r=&f->r[i];r->fd=f->pipes[i][0];
    CHECK(gp_snapshot_add_button(&s,304,false)&&gp_event_stream_init(&r->stream,&s));
    *out=r;return GP_SNAPSHOT_OK;
}
static void close_reader(void *ctx,void *ptr){fixture *f=ctx;reader *r=ptr;close(r->fd);r->fd=-1;f->closes++;}
static int fd(void *ctx,void *ptr){(void)ctx;return ((reader *)ptr)->fd;}
static bool snapshot(void *ctx,void *ptr,gp_snapshot *s){(void)ctx;return gp_event_stream_snapshot(&((reader *)ptr)->stream,s);}
static int read_events(void *ctx,gp_event *out,size_t cap)
{
    reader *r=ctx;ssize_t n=read(r->fd,out,cap*sizeof(*out));
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return 0;
    if(n<=0||(size_t)n%sizeof(*out))return -1;
    return (int)((size_t)n/sizeof(*out));
}
static gp_snapshot_result resnapshot(void *ctx,gp_snapshot *out)
{
    reader *r=ctx;memset(out,0,sizeof *out);++r->resyncs;
    return gp_snapshot_add_button(out,304,false)?GP_SNAPSHOT_OK:GP_SNAPSHOT_IO;
}
static gp_snapshot_result pump(void *ctx,void *ptr,gp_frame_fn cb,void *user)
{
    fixture *f=ctx;reader *r=ptr;CHECK(f->count<64);f->sequence[f->count++]=(unsigned)(r-f->r);
    ++r->pumps;return gp_event_pump(&r->stream,read_events,resnapshot,r,cb,user);
}
static void send_frame(fixture *f,unsigned i)
{
    gp_event e[]={{GP_EV_KEY,304,1},{GP_EV_SYN,GP_SYN_REPORT,0},
                  {GP_EV_KEY,304,0},{GP_EV_SYN,GP_SYN_REPORT,0}};
    CHECK(write(f->pipes[i][1],e,sizeof e)==(ssize_t)sizeof e);
}
int main(void)
{
    fixture f={0};gp_multiplayer_io io={&f,open_reader,close_reader,fd,snapshot,pump};
    gp_multiplayer *m=gp_multiplayer_create_with_io(&io);
    gp_capture_session s={0};gp_device d[4]={{0}};const gp_device *selected[4];
    unsigned i,mask;short ctrl;int p[2];char byte;
    const char token[]="0123456789abcdef0123456789abcdef";
    CHECK(m&&pipe(p)==0);
    for(i=0;i<4;i++){
        CHECK(pipe(f.pipes[i])==0&&fcntl(f.pipes[i][0],F_SETFL,O_NONBLOCK)==0);
        d[i].bus=3;snprintf(d[i].event,sizeof d[i].event,"event%u",i+1);
        snprintf(d[i].sysfs,sizeof d[i].sysfs,"/devices/pad%u/input/input%u",i+1,i+1);selected[i]=&d[i];
    }
    CHECK(gp_capture_session_begin(&s,m,selected,token,100)==GP_SNAPSHOT_OK);
    CHECK(gp_capture_wait(m,p[0],POLLIN,0,&ctrl,&mask)==0&&!ctrl&&!mask);
    CHECK(gp_capture_session_tick_ready(&s,101,mask)&&!f.count);
    send_frame(&f,2);CHECK(write(p[1],"r",1)==1);
    CHECK(gp_capture_wait(m,p[0],POLLIN,100,&ctrl,&mask)==2&&(ctrl&POLLIN)&&mask==4);
    CHECK(gp_capture_session_tick_ready(&s,102,mask)&&f.count==1&&f.sequence[0]==2);
    CHECK(read(p[0],&byte,1)==1);
    CHECK(s.capture.players[2].frames==2&&s.capture.players[2].button_transitions==2);
    for(i=0;i<4;i++)send_frame(&f,i);
    CHECK(gp_capture_wait(m,p[0],POLLIN,100,&ctrl,&mask)==4&&!ctrl&&mask==15);
    CHECK(gp_capture_session_tick_ready(&s,103,mask)&&f.count==5);
    for(i=0;i<4;i++)CHECK(f.sequence[i+1]==(i+1)%4);
    /* Exactly one bounded 256-event batch ends with needs_resync and no
     * readable bytes. The loss-only recovery timer must resnapshot. */
    {gp_event e[256];
     e[0]=(gp_event){GP_EV_SYN,GP_SYN_DROPPED,0};e[1]=(gp_event){GP_EV_SYN,GP_SYN_REPORT,0};
     for(i=2;i<256;i++)e[i]=(gp_event){GP_EV_KEY,304,1};
     CHECK(write(f.pipes[0][1],e,sizeof e)==(ssize_t)sizeof e);}
    CHECK(gp_capture_wait(m,p[0],POLLIN,100,&ctrl,&mask)==1&&mask==1);
    CHECK(gp_capture_session_tick_ready(&s,104,mask));
    CHECK(s.capture.players[0].status==GP_PLAYER_INPUT_LOST&&s.capture.players[0].lost==1&&!f.r[0].resyncs);
    CHECK(gp_capture_wait(m,p[0],POLLIN,0,&ctrl,&mask)==0&&!mask);
    CHECK(gp_capture_session_next_wake(&s)==114);
    i=f.count;
    CHECK(gp_capture_session_tick_ready(&s,113,0)&&f.count==i);
    CHECK(gp_capture_session_tick_ready(&s,114,0)&&f.count==i+1&&f.sequence[i]==0&&f.r[0].resyncs==1&&s.capture.players[0].status==GP_PLAYER_READY);
    CHECK(gp_capture_session_next_wake(&s)==5100);
    CHECK(s.capture.players[0].frames==2&&s.capture.players[0].button_transitions==2);
    close(f.pipes[1][1]);CHECK(gp_capture_wait(m,p[0],POLLIN,100,&ctrl,&mask)==1&&mask==2);
    CHECK(gp_capture_session_tick_ready(&s,351,mask)&&s.capture.players[1].status==GP_PLAYER_DISCONNECTED&&f.closes==1);
    CHECK(gp_capture_wait(m,p[0],POLLIN,0,&ctrl,&mask)==0&&!mask);
    send_frame(&f,3);
    CHECK(gp_capture_wait(m,p[0],POLLIN,100,&ctrl,&mask)==1&&mask==8);
    i=f.count;
    CHECK(!gp_capture_session_tick_ready(&s,5100,mask)&&f.closes==4&&f.count==i);
    for(i=0;i<4;i++)if(i!=1)close(f.pipes[i][1]);
    close(p[0]);close(p[1]);gp_multiplayer_destroy(m);
    puts("Capture readiness: simultaneous control, selective fairness, loss-only retry, HUP and lease expiry verified");
    return 0;
}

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
typedef struct {
    int rd,wr;
    gp_event_stream stream;
    unsigned pumps,resyncs;
} reader;
typedef struct {
    reader readers[4];
    unsigned opens,closes,live,fail_slot;
} fixture;
typedef struct {
    gp_player_status status;
    uint32_t frames,changed,transitions,lost;
    int32_t axis;
    bool pressed;
} expected;

static gp_snapshot_result open_reader(void *ctx,const gp_device *d,void **out)
{
    fixture *f=ctx;
    unsigned i=(unsigned)(d->event[5]-'1');
    int p[2];gp_snapshot s={0};
    CHECK(i<4);*out=NULL;
    if(f->fail_slot==i+1)return GP_SNAPSHOT_PERMISSION;
    reader *r=&f->readers[i];CHECK(r->rd==-1&&r->wr==-1);
    CHECK(pipe(p)==0&&fcntl(p[0],F_SETFL,O_NONBLOCK)==0&&fcntl(p[1],F_SETFL,O_NONBLOCK)==0);
    r->rd=p[0];r->wr=p[1];r->pumps=r->resyncs=0;
    CHECK(gp_snapshot_add_button(&s,304,false)&&gp_snapshot_add_axis(&s,0,0,-32768,32767,0)&&gp_event_stream_init(&r->stream,&s));
    ++f->opens;++f->live;*out=r;return GP_SNAPSHOT_OK;
}
static void close_reader(void *ctx,void *ptr)
{
    fixture *f=ctx;reader *r=ptr;int rd=r->rd;
    CHECK(rd>=0&&close(rd)==0);
    CHECK(fcntl(rd,F_GETFD)==-1&&errno==EBADF);
    if(r->wr>=0)CHECK(close(r->wr)==0);
    r->rd=r->wr=-1;++f->closes;CHECK(f->live);--f->live;
}
static int fd(void *ctx,void *ptr){(void)ctx;return ((reader *)ptr)->rd;}
static bool snapshot(void *ctx,void *ptr,gp_snapshot *s){(void)ctx;return gp_event_stream_snapshot(&((reader *)ptr)->stream,s);}
static int read_events(void *ctx,gp_event *out,size_t cap)
{
    reader *r=ctx;ssize_t n=read(r->rd,out,cap*sizeof *out);
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return 0;
    if(n<=0||(size_t)n%sizeof *out)return -1;
    return (int)((size_t)n/sizeof *out);
}
static gp_snapshot_result resnapshot(void *ctx,gp_snapshot *out)
{
    reader *r=ctx;memset(out,0,sizeof *out);++r->resyncs;
    return gp_snapshot_add_button(out,304,false)&&gp_snapshot_add_axis(out,0,0,-32768,32767,0)?GP_SNAPSHOT_OK:GP_SNAPSHOT_IO;
}
static gp_snapshot_result pump(void *ctx,void *ptr,gp_frame_fn cb,void *user)
{
    reader *r=ptr;(void)ctx;++r->pumps;
    return gp_event_pump(&r->stream,read_events,resnapshot,r,cb,user);
}
static void send(reader *r,const gp_event *e,size_t n)
{CHECK(write(r->wr,e,n*sizeof *e)==(ssize_t)(n*sizeof *e));}
static uint32_t random_next(uint32_t *state){*state=*state*UINT32_C(1664525)+UINT32_C(1013904223);return *state;}
static void check_model(const gp_capture_session *s,const expected *model,const fixture *f)
{
    unsigned i,live=0;
    for(i=0;i<4;i++){
        const expected *e=&model[i];const gp_capture_player *p=&s->capture.players[i];
        CHECK(p->status==e->status&&p->frames==e->frames&&p->changed_frames==e->changed&&p->button_transitions==e->transitions&&p->lost==e->lost&&!p->saturated);
        CHECK(p->button_count==(e->status==GP_PLAYER_EMPTY?0u:1u));
        if(p->button_count)CHECK(p->button_codes[0]==304&&p->presses[0]==e->transitions/2&&p->releases[0]==e->transitions/2);
        if(e->status==GP_PLAYER_READY){
            CHECK(p->state.button_count==1&&p->state.axis_count==1&&p->state.buttons[0].pressed==e->pressed&&p->state.axes[0].value==e->axis);
        }else CHECK(!p->state.button_count&&!p->state.axis_count);
        if(e->status==GP_PLAYER_READY||e->status==GP_PLAYER_INPUT_LOST){CHECK(f->readers[i].rd>=0);++live;}
        else CHECK(f->readers[i].rd==-1&&f->readers[i].wr==-1);
    }
    CHECK(live==f->live&&f->opens-f->closes==live);
}
int main(void)
{
    fixture f={0};gp_multiplayer_io io={&f,open_reader,close_reader,fd,snapshot,pump};
    gp_multiplayer *m=gp_multiplayer_create_with_io(&io);
    gp_capture_session s={0};gp_device d[4]={{0}};const gp_device *selected[4];
    uint32_t rng=UINT32_C(0xcafa71e1);unsigned cycle,step,i,slots,mask;
    uint64_t frames=0,losses=0,disconnects=0,renewals=0,failures=0;
    char token[33],previous[33]="ffffffffffffffffffffffffffffffff";
    FILE *sink=fopen("/dev/null","w");
    CHECK(m&&sink);
    for(i=0;i<4;i++){
        f.readers[i].rd=f.readers[i].wr=-1;
        d[i].bus=3;d[i].vendor=1356;d[i].product=616;
        snprintf(d[i].event,sizeof d[i].event,"event%u",i+1);
        snprintf(d[i].sysfs,sizeof d[i].sysfs,"/devices/pad%u/input/input%u",i+1,i+1);
    }
    for(cycle=1;cycle<=1500;cycle++){
        expected model[4]={{0}};int64_t now=10000;
        slots=2+cycle%3;
        for(i=0;i<4;i++){selected[i]=i<slots?&d[i]:NULL;model[i].status=i<slots?GP_PLAYER_READY:GP_PLAYER_EMPTY;}
        CHECK(snprintf(token,sizeof token,"%032x",cycle)==32);
        if(cycle%17==0){
            f.fail_slot=1+cycle%slots;
            CHECK(gp_capture_session_begin(&s,m,selected,token,now)==GP_SNAPSHOT_PERMISSION&&!s.capture.manager&&!f.live);
            f.fail_slot=0;++failures;
        }
        CHECK(gp_capture_session_begin(&s,m,selected,token,now)==GP_SNAPSHOT_OK);
        CHECK(!gp_capture_session_read(&s,previous,now,sink)&&!gp_capture_session_stop(&s,previous));
        CHECK(s.deadline==now+GP_CAPTURE_LEASE_MS);
        for(step=0;step<64;step++){
            unsigned ready=0;short control;uint32_t r=random_next(&rng);
            now+=10+(r%13);
            for(i=0;i<slots;i++){
                expected *e=&model[i];reader *reader=&f.readers[i];
                unsigned action=(r>>(i*8))&31u;
                if(e->status!=GP_PLAYER_READY)continue;
                if(action==0&&step>32){
                    CHECK(close(reader->wr)==0);reader->wr=-1;ready|=1u<<i;e->status=GP_PLAYER_DISCONNECTED;++disconnects;
                }else if(action<=2){
                    gp_event drop[]={{GP_EV_SYN,GP_SYN_DROPPED,0},{GP_EV_KEY,304,1},{GP_EV_SYN,GP_SYN_REPORT,0}};
                    send(reader,drop,3);ready|=1u<<i;e->lost++;e->axis=0;e->pressed=false;++losses;
                }else if(action<=16){
                    gp_event pulse[]={{GP_EV_KEY,304,1},{GP_EV_SYN,GP_SYN_REPORT,0},{GP_EV_KEY,304,0},{GP_EV_SYN,GP_SYN_REPORT,0}};
                    CHECK(!e->pressed);send(reader,pulse,4);ready|=1u<<i;e->frames+=2;e->changed+=2;e->transitions+=2;frames+=2;
                }else if(action<=24){
                    int32_t value=(int32_t)(step*100u+i+1u);
                    gp_event events[]={{GP_EV_ABS,0,value},{GP_EV_SYN,GP_SYN_REPORT,0}};
                    send(reader,events,2);ready|=1u<<i;e->frames++;if(e->axis!=value)e->changed++;e->axis=value;++frames;
                }
            }
            CHECK(gp_capture_wait(m,-1,0,0,&control,&mask)>=0&&!control&&mask==ready);
            CHECK(gp_capture_session_tick_ready(&s,now,mask));check_model(&s,model,&f);
            if(step%9==0){
                int64_t deadline=s.deadline;
                CHECK(!gp_capture_session_read_compact(&s,previous,now,sink)&&s.deadline==deadline);
                CHECK(gp_capture_session_read_compact(&s,token,now,sink)&&s.deadline==now+GP_CAPTURE_LEASE_MS);++renewals;
                check_model(&s,model,&f);
            }
            if(step==40&&cycle%5==0){
                gp_device inventory[4];size_t count=0;unsigned removed=cycle%slots;
                for(i=0;i<slots;i++)if(i!=removed)inventory[count++]=d[i];
                CHECK(gp_capture_reconcile(&s.capture,inventory,count));
                if(model[removed].status==GP_PLAYER_READY){model[removed].status=GP_PLAYER_DISCONNECTED;++disconnects;}
                check_model(&s,model,&f);
            }
        }
        if(cycle%3==0)CHECK(gp_capture_session_stop(&s,token));
        else if(cycle%3==1)CHECK(!gp_capture_session_tick_ready(&s,s.deadline,15));
        else CHECK(!gp_capture_session_tick_ready(&s,s.last_ms-1,15));
        CHECK(!s.capture.manager&&!f.live&&f.opens==f.closes);
        CHECK(!gp_capture_session_read(&s,token,now,sink)&&!gp_capture_session_stop(&s,token));
        memcpy(previous,token,sizeof previous);
    }
    CHECK(!fflush(sink)&&!fclose(sink));gp_multiplayer_destroy(m);
    printf("1500 sessions, %llu frames, %llu losses, %llu disconnections, %llu renewals, %llu failed starts, %u readers opened/closed\n",
        (unsigned long long)frames,(unsigned long long)losses,(unsigned long long)disconnects,
        (unsigned long long)renewals,(unsigned long long)failures,f.opens);
    return 0;
}

#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "multiplayer_internal.h"
#include "gamepad/auxiliary_tracker.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

/* Synthetic committed samples on private pipes, not evdev or a TV. */
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define NS_MS INT64_C(1000000)
#define PERIOD (8*NS_MS)
enum { CHANNELS=GP_PLAYER_COUNT+GP_PLAYER_AUX_COUNT,MAX_CYCLES=10000 };
typedef struct {int64_t sent;unsigned sequence;} packet;
typedef struct {
    int pipe[2];gp_auxiliary_kind kind;
    unsigned pumps,empty,frames;
    int64_t latency[MAX_CYCLES];
    gp_snapshot primary;gp_auxiliary_sample aux;
} reader;
typedef struct {reader r[CHANNELS];gp_touch_tracker touch[4];gp_motion_tracker motion[4];} fixture;
static int64_t now_ns(void)
{struct timespec t;CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);return (int64_t)t.tv_sec*1000000000+t.tv_nsec;}
static void until(int64_t target)
{
    int64_t ns;while((ns=target-now_ns())>0){struct timespec t={(time_t)(ns/1000000000),(long)(ns%1000000000)};
        if(nanosleep(&t,NULL)&&errno!=EINTR)_exit(2);}
}
static unsigned index_of(const gp_device *d)
{unsigned n=(unsigned)(d->event[5]-'1');CHECK(n<4);return n;}
static gp_snapshot_result primary_open(void *ctx,const gp_device *d,void **out)
{
    reader *r=&((fixture *)ctx)->r[index_of(d)];
    CHECK(gp_snapshot_add_button(&r->primary,304,false));*out=r;return GP_SNAPSHOT_OK;
}
static gp_snapshot_result aux_open(void *ctx,const gp_device *d,gp_auxiliary_kind k,void **out)
{
    reader *r=&((fixture *)ctx)->r[4+2*index_of(d)+k-1];unsigned i;
    r->kind=k;r->aux.kind=k;
    if(k==GP_AUX_MOTION){r->aux.state.motion.mask=63;for(i=0;i<6;i++)r->aux.state.motion.axes[i]=(gp_motion_axis){0,-32768,32767,1};}
    else{r->aux.state.touch=(gp_touch_state){.slots=1,.xmax=1919,.ymax=1079};r->aux.state.touch.contacts[0].tracking_id=-1;}
    *out=r;return GP_SNAPSHOT_OK;
}
static void close_reader(void *ctx,void *p){reader *r=p;(void)ctx;close(r->pipe[0]);r->pipe[0]=-1;}
static int fd(void *ctx,void *p){(void)ctx;return ((reader *)p)->pipe[0];}
static bool current(void *ctx,void *p){return fd(ctx,p)>=0;}
static bool primary_snapshot(void *ctx,void *p,gp_snapshot *s){(void)ctx;*s=((reader *)p)->primary;return true;}
static bool aux_snapshot(void *ctx,void *p,gp_auxiliary_sample *s){(void)ctx;*s=((reader *)p)->aux;return true;}
static int receive(reader *r,packet *p)
{
    ssize_t n=read(r->pipe[0],p,sizeof *p);
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK))return 0;
    if(n!=(ssize_t)sizeof *p)return -1;
    CHECK(p->sequence==r->frames&&r->frames<MAX_CYCLES);return 1;
}
static void sample(reader *r,const packet *p){r->latency[r->frames++]=now_ns()-p->sent;}
static gp_snapshot_result primary_pump(void *ctx,void *ptr,gp_frame_fn cb,void *user)
{
    reader *r=ptr;unsigned n;packet p;int rc;(void)ctx;r->pumps++;
    for(n=0;n<256;n++){
        rc=receive(r,&p);if(rc<0)return GP_SNAPSHOT_IO;if(!rc){if(!n)r->empty++;break;}
        r->primary.buttons[0].pressed=(p.sequence&1)==0;cb(user,GP_EVENT_FRAME,&r->primary);sample(r,&p);
    }
    return GP_SNAPSHOT_OK;
}
static gp_snapshot_result aux_pump(void *ctx,void *ptr,gp_auxiliary_frame_fn cb,void *user)
{
    reader *r=ptr;unsigned n;packet p;int rc;(void)ctx;r->pumps++;
    for(n=0;n<256;n++){
        rc=receive(r,&p);if(rc<0)return GP_SNAPSHOT_IO;if(!rc){if(!n)r->empty++;break;}
        if(r->kind==GP_AUX_MOTION)r->aux.state.motion.axes[0].value=(int32_t)p.sequence;
        else{
            gp_touch_state *s=&r->aux.state.touch;
            s->contacts[0]=(gp_touch_contact){.tracking_id=(p.sequence&1)?-1:(int32_t)p.sequence,.x=100,.y=100,.x_known=true,.y_known=true};
            s->clicked=(p.sequence&1)==0;
        }
        cb(user,GP_EVENT_FRAME,&r->aux);sample(r,&p);
    }
    return GP_SNAPSHOT_OK;
}
static void primary_frame(void *ctx,unsigned player,gp_player_status status,const gp_snapshot *s)
{(void)ctx;(void)player;CHECK(status==GP_PLAYER_READY&&s);}
static void aux_frame(void *ctx,unsigned player,gp_auxiliary_kind kind,gp_player_status status,const gp_auxiliary_sample *s)
{
    fixture *f=ctx;CHECK(status==GP_PLAYER_READY&&s&&s->kind==kind);
    if(kind==GP_AUX_MOTION)CHECK(gp_motion_tracker_feed(&f->motion[player],&s->state.motion));
    else CHECK(gp_touch_tracker_feed(&f->touch[player],&s->state.touch));
}
static void produce(fixture *f,int ack,int64_t start,unsigned cycles,unsigned workload)
{
    unsigned n,i,seq[CHANNELS]={0};char byte;
    for(n=0;n<cycles;n++){
        until(start+(int64_t)n*PERIOD);
        if(!workload)continue;
        for(i=0;i<CHANNELS;i++){
            packet p;
            /* Mixed workload: primary+motion 125 Hz, touch 25 Hz. */
            if(workload==2&&i>=4&&(i&1)&&n%5)continue;
            if(workload==2)until(start+(int64_t)n*PERIOD+(int64_t)i*PERIOD/CHANNELS);
            p=(packet){now_ns(),seq[i]++};
            if(write(f->r[i].pipe[1],&p,sizeof p)!=(ssize_t)sizeof p)_exit(2);
        }
    }
    if(read(ack,&byte,1)!=1)_exit(2);
    _exit(0);
}
static unsigned expected(unsigned i,unsigned cycles,unsigned workload)
{return !workload?0:workload==2&&i>=4&&(i&1)?(cycles+4)/5:cycles;}
static int compare(const void *a,const void *b)
{int64_t x=*(const int64_t *)a,y=*(const int64_t *)b;return x<y?-1:x>y;}
static double cpu(const struct rusage *r)
{return r->ru_utime.tv_sec+r->ru_stime.tv_sec+(r->ru_utime.tv_usec+r->ru_stime.tv_usec)/1e6;}
int main(int argc,char **argv)
{
    static fixture f;static int64_t latency[CHANNELS*MAX_CYCLES];
    const gp_multiplayer_io io={&f,primary_open,close_reader,fd,primary_snapshot,primary_pump};
    const gp_multiplayer_aux_io aux={&f,aux_open,close_reader,fd,aux_snapshot,aux_pump,current};
    gp_multiplayer *m;unsigned cycles=500,workload,i,count=0,pumps=0,empty=0,polls=0;
    bool ready;int ack[2],status;pid_t child;int64_t start,end,finish,sweep;struct rusage before,after;
    if(argc<3||argc>4||(strcmp(argv[1],"tick")&&strcmp(argv[1],"ready"))||
        (strcmp(argv[2],"idle")&&strcmp(argv[2],"active")&&strcmp(argv[2],"mixed"))){
        fputs("Usage: gamepad-multiplayer-benchmark tick|ready idle|active|mixed [cycles:1..10000]\n",stderr);return 2;}
    if(argc==4){char *endp;unsigned long n;errno=0;n=strtoul(argv[3],&endp,10);if(errno||*endp||n<1||n>MAX_CYCLES)return 2;cycles=(unsigned)n;}
    ready=!strcmp(argv[1],"ready");workload=!strcmp(argv[2],"idle")?0:!strcmp(argv[2],"active")?1:2;
    CHECK(pipe(ack)==0);
    for(i=0;i<CHANNELS;i++){CHECK(pipe(f.r[i].pipe)==0);CHECK(fcntl(f.r[i].pipe[0],F_SETFL,O_NONBLOCK)==0);CHECK(fcntl(f.r[i].pipe[1],F_SETFL,O_NONBLOCK)==0);}
    m=gp_multiplayer_create_with_aux_io(&io,&aux);CHECK(m);
    for(i=0;i<4;i++){
        gp_device d={.bus=5,.vendor=0x054c,.product=0x0ce6};gp_auxiliary_sample s;
        snprintf(d.event,sizeof d.event,"event%u",i+1);snprintf(d.sysfs,sizeof d.sysfs,"/devices/pad%u/input/input%u",i+1,i+1);
        CHECK(gp_multiplayer_assign(m,i,&d)==GP_SNAPSHOT_OK);
        CHECK(gp_multiplayer_aux_enable(m,i,GP_AUX_MOTION)==GP_SNAPSHOT_OK&&gp_multiplayer_aux_enable(m,i,GP_AUX_TOUCH)==GP_SNAPSHOT_OK);
        CHECK(gp_multiplayer_aux_snapshot(m,i,GP_AUX_MOTION,&s)&&gp_motion_tracker_feed(&f.motion[i],&s.state.motion));
        CHECK(gp_multiplayer_aux_snapshot(m,i,GP_AUX_TOUCH,&s)&&gp_touch_tracker_feed(&f.touch[i],&s.state.touch));
    }
    start=now_ns()+100*NS_MS;end=start+(int64_t)cycles*PERIOD;sweep=start;
    child=fork();CHECK(child>=0);
    if(!child){close(ack[1]);for(i=0;i<CHANNELS;i++)close(f.r[i].pipe[0]);produce(&f,ack[0],start,cycles,workload);}
    close(ack[0]);for(i=0;i<CHANNELS;i++)close(f.r[i].pipe[1]);
    until(start);CHECK(getrusage(RUSAGE_SELF,&before)==0);
    for(;;){
        gp_multiplayer_ready masks={15,255};int64_t now=now_ns();bool complete=true;
        if(now>=end){for(i=0;i<CHANNELS;i++)if(f.r[i].frames!=expected(i,cycles,workload))complete=false;if(complete)break;}
        CHECK(now<end+2000*NS_MS);
        if(ready){
            if(now>=sweep)sweep=now+250*NS_MS;
            else{
                int64_t deadline=now<end&&end<sweep?end:sweep;
                int wait=(int)((deadline-now+NS_MS-1)/NS_MS),rc=gp_multiplayer_wait(m,wait,&masks);
                if(rc<0&&errno==EINTR)continue;
                CHECK(rc>=0);polls++;
            }
        }else{until(now+10*NS_MS);polls++;}
        gp_multiplayer_pump_ready(m,masks.primary,primary_frame,&f);
        gp_multiplayer_aux_pump_ready(m,masks.auxiliary,aux_frame,&f);
    }
    finish=now_ns();CHECK(getrusage(RUSAGE_SELF,&after)==0);
    for(i=0;i<CHANNELS;i++){reader *r=&f.r[i];CHECK(r->frames==expected(i,cycles,workload));memcpy(latency+count,r->latency,r->frames*sizeof(*latency));count+=r->frames;pumps+=r->pumps;empty+=r->empty;}
    for(i=0;i<4;i++){
        gp_touch_frame t;gp_motion_frame g;unsigned touch=expected(5+2*i,cycles,workload);
        CHECK(gp_touch_tracker_take(&f.touch[i],&t)&&t.ready&&!t.discontinuity&&!t.saturated&&t.begins[0]==(touch+1)/2&&t.ends[0]==touch/2&&t.click_presses==t.begins[0]&&t.click_releases==t.ends[0]);
        CHECK(gp_motion_tracker_take(&f.motion[i],&g)&&g.ready&&!g.discontinuity&&!g.saturated&&g.samples==expected(4+2*i,cycles,workload));
    }
    CHECK(write(ack[1],"q",1)==1);close(ack[1]);CHECK(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);gp_multiplayer_destroy(m);
    qsort(latency,count,sizeof(*latency),compare);
    printf("%s %s channels=12 frames=%u polls=%u pumps=%u empty=%u wall_ms=%.2f cpu_ms=%.3f",argv[1],argv[2],count,polls,pumps,empty,(finish-start)/1e6,(cpu(&after)-cpu(&before))*1000);
    if(count)printf(" p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f",latency[(count-1)*50/100]/1e6,latency[(count-1)*95/100]/1e6,latency[(count-1)*99/100]/1e6,latency[count-1]/1e6);
    puts("");return 0;
}

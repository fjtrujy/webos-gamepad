#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#define _POSIX_C_SOURCE 200809L
#include "gamepad/capture.h"
#include "multiplayer_internal.h"
#include "event_reader_internal.h"
#include "capture_wait.h"
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define NS_MS INT64_C(1000000)
#define PERIOD (8*NS_MS)
#define MAX_SAMPLES 10000
typedef struct {gp_event event;int64_t sent;} record;
typedef struct {
    int fd;
    gp_event_stream stream;
    int64_t timestamps[256];
    unsigned used,consumed,pumps,empty,frames;
    int64_t latency[MAX_SAMPLES];
    gp_frame_fn callback;void *user;
} reader;
typedef struct {reader readers[4];int pipes[4][2];unsigned players;} fixture;
static int64_t now_ns(void)
{
    struct timespec t;CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (int64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static void until(int64_t target)
{
    int64_t ns;
    while((ns=target-now_ns())>0){
        struct timespec t={(time_t)(ns/1000000000),(long)(ns%1000000000)};
        if(nanosleep(&t,NULL)&&errno!=EINTR)_exit(2);
    }
}
static gp_snapshot_result open_reader(void *ctx,const gp_device *d,void **out)
{
    fixture *f=ctx;unsigned i=(unsigned)(d->event[5]-'1');gp_snapshot s={0};
    CHECK(i<f->players);
    reader *r=&f->readers[i];r->fd=f->pipes[i][0];
    CHECK(gp_snapshot_add_button(&s,304,false));
    CHECK(gp_snapshot_add_axis(&s,0,0,-32768,32767,0));
    CHECK(gp_event_stream_init(&r->stream,&s));*out=r;return GP_SNAPSHOT_OK;
}
static void close_reader(void *ctx,void *ptr)
{reader *r=ptr;(void)ctx;close(r->fd);r->fd=-1;}
static int fd(void *ctx,void *ptr){(void)ctx;return ((reader *)ptr)->fd;}
static bool snapshot(void *ctx,void *ptr,gp_snapshot *s)
{(void)ctx;return gp_event_stream_snapshot(&((reader *)ptr)->stream,s);}
static int read_events(void *ctx,gp_event *out,size_t cap)
{
    reader *r=ctx;record events[32];ssize_t n;size_t i,count;
    CHECK(cap<=32);
    n=read(r->fd,events,cap*sizeof(record));
    if(n<0&&(errno==EAGAIN||errno==EWOULDBLOCK)){if(!r->used)r->empty++;return 0;}
    if(n<=0||(size_t)n%sizeof(record))return -1;
    count=(size_t)n/sizeof(record);
    for(i=0;i<count;i++){
        out[i]=events[i].event;
        if(out[i].type==GP_EV_SYN&&out[i].code==GP_SYN_REPORT){
            CHECK(r->used<256);r->timestamps[r->used++]=events[i].sent;
        }
    }
    return (int)count;
}
static gp_snapshot_result resnapshot(void *ctx,gp_snapshot *s)
{(void)ctx;(void)s;return GP_SNAPSHOT_IO;}
static void frame(void *ctx,gp_event_result kind,const gp_snapshot *s)
{
    reader *r=ctx;CHECK(kind==GP_EVENT_FRAME&&r->consumed<r->used&&r->frames<MAX_SAMPLES);
    r->latency[r->frames++]=now_ns()-r->timestamps[r->consumed++];
    r->callback(r->user,kind,s);
}
static gp_snapshot_result pump(void *ctx,void *ptr,gp_frame_fn cb,void *user)
{
    reader *r=ptr;(void)ctx;
    r->used=r->consumed=0;r->callback=cb;r->user=user;r->pumps++;
    return gp_event_pump(&r->stream,read_events,resnapshot,r,frame,r);
}
static int compare(const void *a,const void *b)
{int64_t x=*(const int64_t *)a,y=*(const int64_t *)b;return x<y?-1:x>y;}
static double cpu(const struct rusage *r)
{return r->ru_utime.tv_sec+r->ru_stime.tv_sec+(r->ru_utime.tv_usec+r->ru_stime.tv_usec)/1e6;}
static void produce(fixture *f,int control,int ack,int64_t start,unsigned cycles,bool active,bool stagger)
{
    unsigned n,i;char byte;
    for(n=0;n<cycles;n++){
        until(start+(int64_t)n*PERIOD);
        if(n%31==0&&write(control,"r",1)!=1)_exit(2);
        if(active)for(i=0;i<f->players;i++){
            record events[3]={{{GP_EV_KEY,304,(int32_t)(1u^(n&1u))},0},
                {{GP_EV_ABS,0,(int32_t)(n%32767u)},0},{{GP_EV_SYN,GP_SYN_REPORT,0},0}};
            if(stagger)until(start+(int64_t)n*PERIOD+(int64_t)i*PERIOD/f->players);
            events[2].sent=now_ns();
            if(write(f->pipes[i][1],events,sizeof events)!=(ssize_t)sizeof events)_exit(2);
        }
    }
    until(start+(int64_t)cycles*PERIOD);
    if(write(control,"q",1)!=1)_exit(2);
    /* Keep pipes alive until the consumer has checked all counters. */
    if(read(ack,&byte,1)!=1)_exit(2);
    _exit(0);
}
static int encode_benchmark(void)
{
    gp_capture c={0};unsigned i,j,mode,n;FILE *out;
    const unsigned rounds=10000;
    long bytes[2];double elapsed[2];
    c.manager=gp_multiplayer_create();CHECK(c.manager);
    for(i=0;i<4;i++){
        gp_capture_player *p=&c.players[i];p->status=GP_PLAYER_READY;p->frames=123456;p->changed_frames=2345;p->button_transitions=1234;
        for(j=0;j<16;j++)CHECK(gp_snapshot_add_button(&p->state,304+j,(j&1)!=0));
        for(j=0;j<6;j++)CHECK(gp_snapshot_add_axis(&p->state,j,123,-32768,32767,16));
    }
    for(mode=0;mode<2;mode++){
        bool (*encode)(FILE *,const gp_capture *)=mode?gp_capture_json_compact:gp_capture_json;
        clock_t start,finish;
        out=tmpfile();CHECK(out&&encode(out,&c));bytes[mode]=ftell(out);CHECK(bytes[mode]>0);fclose(out);
        out=fopen("/dev/null","w");CHECK(out);
        start=clock();CHECK(start!=(clock_t)-1);
        for(n=0;n<rounds;n++)CHECK(encode(out,&c));
        CHECK(fflush(out)==0);finish=clock();CHECK(finish>start);fclose(out);
        elapsed[mode]=(double)(finish-start)*1e6/CLOCKS_PER_SEC/rounds;
        printf("%s: 4 players, 16 buttons and 6 axes each, %ld bytes/read, %.3f CPU us/read\n",mode?"compact":"legacy",bytes[mode],elapsed[mode]);
    }
    CHECK(bytes[1]<bytes[0]);gp_multiplayer_destroy(c.manager);return 0;
}
int main(int argc,char **argv)
{
    static fixture f;
    static int64_t latency[GP_PLAYER_COUNT*MAX_SAMPLES];
    gp_multiplayer_io io={&f,open_reader,close_reader,fd,snapshot,pump};
    gp_multiplayer *m;gp_capture c={0};gp_device devices[4]={{0}};
    const gp_device *selected[4]={0};
    unsigned i,cycles=500,wakes=0,controls=0,count=0,pumps=0,empty=0;
    bool readiness,batch,active,stagger=false,done=false;
    int ctrl[2],ack[2],status;int64_t start,finish,maintenance;
    struct rusage before,after;pid_t child;FILE *sink;
    if(argc==2&&!strcmp(argv[1],"encode"))return encode_benchmark();
    if(argc<3||argc>5||(strcmp(argv[1],"tick")&&strcmp(argv[1],"ready")&&strcmp(argv[1],"batch"))||
       (strcmp(argv[2],"idle")&&strcmp(argv[2],"active")&&strcmp(argv[2],"staggered"))){
        fputs("Usage: gamepad-capture-benchmark tick|ready|batch idle|active|staggered [2|3|4] [cycles:1..10000]\n",stderr);return 2;
    }
    batch=!strcmp(argv[1],"batch");readiness=batch||!strcmp(argv[1],"ready");active=strcmp(argv[2],"idle")!=0;stagger=!strcmp(argv[2],"staggered");
    f.players=argc>=4?(unsigned)atoi(argv[3]):4;
    if(argc==5)cycles=(unsigned)atoi(argv[4]);
    CHECK(f.players>=2&&f.players<=4&&cycles>0&&cycles<=MAX_SAMPLES);
    CHECK(pipe(ctrl)==0&&pipe(ack)==0);
    for(i=0;i<f.players;i++){
        CHECK(pipe(f.pipes[i])==0);
        CHECK(fcntl(f.pipes[i][0],F_SETFL,O_NONBLOCK)==0);
        CHECK(fcntl(f.pipes[i][1],F_SETFL,O_NONBLOCK)==0);
        devices[i].bus=3;
        snprintf(devices[i].event,sizeof devices[i].event,"event%u",i+1);
        snprintf(devices[i].sysfs,sizeof devices[i].sysfs,"/devices/pad%u/input/input%u",i+1,i+1);
        selected[i]=&devices[i];
    }
    m=gp_multiplayer_create_with_io(&io);CHECK(m&&gp_capture_begin(&c,m,selected)==GP_SNAPSHOT_OK);
    sink=fopen("/dev/null","w");CHECK(sink);
    start=now_ns()+100*NS_MS;maintenance=start;
    child=fork();CHECK(child>=0);
    if(child==0){
        close(ctrl[0]);close(ack[1]);
        for(i=0;i<f.players;i++)close(f.pipes[i][0]);
        produce(&f,ctrl[1],ack[0],start,cycles,active,stagger);
    }
    close(ctrl[1]);close(ack[0]);
    for(i=0;i<f.players;i++)close(f.pipes[i][1]);
    until(start);CHECK(getrusage(RUSAGE_SELF,&before)==0);
    while(!done){
        struct pollfd p={ctrl[0],POLLIN,0};unsigned mask=0;int n,wait=10;int64_t now=now_ns();
        CHECK(now<start+(int64_t)cycles*PERIOD+2000*NS_MS);
        if(readiness){
            if(now>=maintenance){gp_capture_pump(&c);maintenance=now+250*NS_MS;}
            wait=(int)((maintenance-now+NS_MS-1)/NS_MS);
            n=gp_capture_wait(m,ctrl[0],POLLIN,wait,&p.revents,&mask);
        }else n=poll(&p,1,wait);
        if(n<0&&errno==EINTR)continue;
        CHECK(n>=0);wakes++;
        /* Benchmark-only alternative: coalesce for at most 3 ms after
         * partial readiness, unless control or maintenance is due. */
        if(batch&&mask&&mask!=(1u<<f.players)-1u&&!p.revents){
            unsigned extra;short events;
            int64_t left=maintenance-now_ns();
            if(left>=3*NS_MS){
                n=poll(&p,1,3);CHECK(n>=0);wakes++;
                CHECK(gp_capture_wait(m,ctrl[0],POLLIN,0,&events,&extra)>=0);wakes++;
                p.revents|=events;mask|=extra;
            }
        }
        if(readiness)gp_capture_pump_ready(&c,mask);else gp_capture_pump(&c);
        if(p.revents&POLLIN){
            char cmd;CHECK(read(ctrl[0],&cmd,1)==1);
            gp_capture_pump(&c);
            if(cmd=='q')done=true;
            else {CHECK(cmd=='r');CHECK(gp_capture_json(sink,&c));controls++;}
        }else CHECK(!(p.revents&(POLLERR|POLLHUP|POLLNVAL)));
    }
    finish=now_ns();CHECK(getrusage(RUSAGE_SELF,&after)==0);
    for(i=0;i<f.players;i++){
        reader *r=&f.readers[i];gp_capture_player *p=&c.players[i];
        CHECK(p->status==GP_PLAYER_READY&&p->frames==(active?cycles:0)&&p->lost==0);
        CHECK(r->frames==p->frames&&p->button_transitions==p->frames);
        memcpy(latency+count,r->latency,r->frames*sizeof(*latency));
        count+=r->frames;pumps+=r->pumps;empty+=r->empty;
    }
    CHECK(write(ack[1],"q",1)==1);close(ack[1]);close(ctrl[0]);
    CHECK(waitpid(child,&status,0)==child&&WIFEXITED(status)&&WEXITSTATUS(status)==0);
    gp_capture_end(&c);gp_multiplayer_destroy(m);fclose(sink);
    qsort(latency,count,sizeof(*latency),compare);
    printf("%s %s players=%u frames=%u expected=%u lost=0 polls=%u pumps=%u empty=%u control=%u wall_ms=%.2f cpu_ms=%.3f cpu_pct=%.3f rss_kib=%.1f",
        argv[1],argv[2],f.players,count,active?cycles*f.players:0,wakes,pumps,empty,controls,
        (finish-start)/1e6,(cpu(&after)-cpu(&before))*1000,(cpu(&after)-cpu(&before))*1e11/(finish-start),
#ifdef __APPLE__
        (double)after.ru_maxrss/1024
#else
        (double)after.ru_maxrss
#endif
    );
    if(count)printf(" p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f",
        latency[(count-1)*50/100]/1e6,latency[(count-1)*95/100]/1e6,latency[(count-1)*99/100]/1e6,latency[count-1]/1e6);
    puts("");return 0;
}

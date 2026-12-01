#define _POSIX_C_SOURCE 200809L
#include "gamepad/linux_auxiliary.h"
#include <inttypes.h>
#include <errno.h>
#include <limits.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    gp_auxiliary_kind kind;
    gp_linux_auxiliary_reader *reader;
    uint64_t frames,lost,resyncs;
} channel;

static const char *kind_name(gp_auxiliary_kind kind)
{return kind==GP_AUX_MOTION?"motion":"touch";}
static bool event_name(const char *s)
{
    size_t i,n=strlen(s);
    if(n<6||n>=GP_HANDLER_SIZE||strncmp(s,"event",5))return false;
    for(i=5;i<n;i++)if(s[i]<'0'||s[i]>'9')return false;
    return true;
}
static bool print_sample(const gp_auxiliary_sample *s)
{
    unsigned i;
    printf("%s:",kind_name(s->kind));
    if(s->kind==GP_AUX_MOTION){
        static const char *names[]={"X","Y","Z","RX","RY","RZ"};
        for(i=0;i<6;i++)if(s->state.motion.mask&(1u<<i))
            printf(" %s=%" PRId32,names[i],s->state.motion.axes[i].value);
    }else{
        const gp_touch_state *t=&s->state.touch;
        printf(" click=%u",t->clicked?1u:0u);
        for(i=0;i<t->slots;i++){
            const gp_touch_contact *c=&t->contacts[i];
            if(c->tracking_id<0)printf(" slot%u=inactive",i+1);
            else printf(" slot%u=(%" PRId32 ",%" PRId32 ")",i+1,c->x,c->y);
        }
    }
    putchar('\n');return !ferror(stdout);
}
static void frame(void *ctx,gp_event_result kind,const gp_auxiliary_sample *s)
{
    channel *c=ctx;
    if(kind==GP_EVENT_LOST){c->lost++;printf("%s: loss notification\n",kind_name(c->kind));}
    else if(kind==GP_EVENT_RESYNC_REQUIRED){c->resyncs++;printf("%s: resynchronized\n",kind_name(c->kind));}
    else if(kind==GP_EVENT_FRAME)c->frames++;
    else return;
    if(s)(void)print_sample(s);
}
static int64_t ms(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts))return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static void usage(void)
{
    puts("Usage: gamepad-aux-monitor eventN motion|touch|both [seconds:1..60]\n"
         "Read-only separate PlayStation sensor interfaces selected through the primary gamepad.\n"
         "No grabs, writes, automatic reconnect or physical-unit conversion.");
}
int main(int argc,char **argv)
{
    gp_device devices[GP_MAX_DEVICES],selected;
    channel channels[2]={{.kind=GP_AUX_MOTION},{.kind=GP_AUX_TOUCH}};
    struct pollfd fds[2]={{.fd=-1,.events=POLLIN},{.fd=-1,.events=POLLIN}};
    size_t count=0,i,index=0,matches=0;
    unsigned long seconds=10;
    unsigned mask,turn=0;
    int64_t start,now;
    int result=1;
    FILE *inventory;
    char *end;
    if(argc==2&&!strcmp(argv[1],"--help")){usage();return 0;}
    if(argc<3||argc>4||!event_name(argv[1]))return 2;
    if(!strcmp(argv[2],"motion"))mask=1;
    else if(!strcmp(argv[2],"touch"))mask=2;
    else if(!strcmp(argv[2],"both"))mask=3;
    else return 2;
    if(argc==4){
        errno=0;seconds=strtoul(argv[3],&end,10);
        if(errno||*end||seconds<1||seconds>60)return 2;
    }
    inventory=fopen("/proc/bus/input/devices","r");
    if(!inventory)return 1;
    if(gp_inventory_read(inventory,sizeof(unsigned long)*CHAR_BIT,devices,GP_MAX_DEVICES,&count)!=GP_OK){
        fclose(inventory);return 1;
    }
    fclose(inventory);
    for(i=0;i<count;i++)if(!strcmp(devices[i].event,argv[1])){index=i;matches++;}
    if(matches!=1||!gp_inventory_unique_match(&devices[index],devices,count,&selected))return 1;
    for(i=0;i<2;i++)if(mask&(1u<<i)){
        gp_snapshot_result rc=gp_linux_auxiliary_open(&selected,channels[i].kind,&channels[i].reader);
        if(rc!=GP_SNAPSHOT_OK){
            fprintf(stderr,"%s unavailable (%u)\n",kind_name(channels[i].kind),(unsigned)rc);goto done;
        }
        fds[i].fd=gp_linux_auxiliary_fd(channels[i].reader);
    }
    /* For both, publish neither until both readers are available. */
    for(i=0;i<2;i++)if(channels[i].reader){
        gp_auxiliary_sample initial;
        if(!gp_linux_auxiliary_snapshot(channels[i].reader,&initial)||!print_sample(&initial))goto done;
    }
    start=ms();if(start<0)goto done;
    while((now=ms())>=start&&now-start<(int64_t)seconds*1000){
        int ready=poll(fds,2,50);
        if(ready<0&&errno==EINTR)continue;
        if(ready<0)goto done;
        /* Pump both channels in rotating order, including idle/loss recovery. */
        for(i=0;i<2;i++){
            unsigned j=(unsigned)(turn+i)%2;
            if(!channels[j].reader)continue;
            if((fds[j].revents&(POLLERR|POLLHUP|POLLNVAL))||
               gp_linux_auxiliary_pump(channels[j].reader,frame,&channels[j])!=GP_SNAPSHOT_OK||ferror(stdout))goto done;
        }
        turn^=1;
    }
    if(now>=start)result=0;
done:
    for(i=0;i<2;i++)if(channels[i].reader){
        fprintf(stderr,"%s: frames=%llu loss_notifications=%llu resyncs=%llu\n",
            kind_name(channels[i].kind),(unsigned long long)channels[i].frames,
            (unsigned long long)channels[i].lost,(unsigned long long)channels[i].resyncs);
        gp_linux_auxiliary_close(channels[i].reader);
    }
    return result;
}

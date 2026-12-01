#define _POSIX_C_SOURCE 200809L
#include "gamepad/multiplayer.h"
#include <errno.h>
#include <limits.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {uint64_t frames,lost,resyncs;gp_player_status status;} stats;
typedef struct {stats primary[GP_PLAYER_COUNT],aux[GP_PLAYER_AUX_COUNT];} monitor;
static void record(stats *s,gp_player_status status)
{
    if(status==GP_PLAYER_READY){if(s->status==GP_PLAYER_INPUT_LOST)s->resyncs++;else s->frames++;}
    else if(status==GP_PLAYER_INPUT_LOST)s->lost++;
    s->status=status;
}
static void primary_frame(void *ctx,unsigned player,gp_player_status status,const gp_snapshot *sample)
{(void)sample;record(&((monitor *)ctx)->primary[player],status);}
static void aux_frame(void *ctx,unsigned player,gp_auxiliary_kind kind,gp_player_status status,const gp_auxiliary_sample *sample)
{(void)sample;record(&((monitor *)ctx)->aux[2*player+kind-1],status);}
static bool inventory(gp_device *d,size_t *count)
{
    FILE *f=fopen("/proc/bus/input/devices","r");gp_result rc;
    if(!f)return false;
    rc=gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,d,GP_MAX_DEVICES,count);
    fclose(f);return rc==GP_OK;
}
static bool event_name(const char *s)
{
    size_t i,n=strlen(s);
    if(n<6||n>=GP_HANDLER_SIZE||strncmp(s,"event",5))return false;
    for(i=5;i<n;i++)if(s[i]<'0'||s[i]>'9')return false;
    return true;
}
static bool duration(const char *s,unsigned *seconds)
{
    unsigned n=0;
    if(!*s)return false;
    for(;*s;s++){
        if(*s<'0'||*s>'9'||n>6)return false;
        n=n*10+(unsigned)(*s-'0');
    }
    if(n<1||n>60)return false;
    *seconds=n;return true;
}
static int64_t ms(void)
{
    struct timespec ts;
    if(clock_gettime(CLOCK_MONOTONIC,&ts)||ts.tv_sec<0)return -1;
    return (int64_t)ts.tv_sec*1000+ts.tv_nsec/1000000;
}
static int64_t min(int64_t a,int64_t b){return a<b?a:b;}
static const char *status_name(gp_player_status status)
{
    switch(status){
    case GP_PLAYER_READY:return "ready";
    case GP_PLAYER_INPUT_LOST:return "lost";
    case GP_PLAYER_DISCONNECTED:return "disconnected";
    default:return "disabled";
    }
}
static void report(unsigned i,const char *label,const stats *s,gp_player_status status)
{
    printf("P%u %s: %s frames=%" PRIu64 " loss_notifications=%" PRIu64 " resyncs=%" PRIu64 "\n",
        i+1,label,status_name(status),s->frames,s->lost,s->resyncs);
}
static void usage(void)
{
    puts("Usage: gamepad-multiplayer-monitor seconds eventN none|motion|touch|both [eventN mode ...]\n"
         "1..60 seconds; one to four explicitly selected primary gamepads.\n"
         "Only requested sensor channels open; no fallback, grabs, writes or automatic reconnect.\n"
         "Reports frame/loss/resync counts, not sensor values or physical timing.");
}
int main(int argc,char **argv)
{
    gp_device *devices=NULL;gp_multiplayer *m=NULL;monitor stats_all={0};
    unsigned seconds,players,i,j,modes[GP_PLAYER_COUNT]={0};size_t count,k,index,matches;
    int64_t start,now,previous,deadline,full,loss,wake;int rc,result=1;
    if(argc==2&&!strcmp(argv[1],"--help")){usage();return 0;}
    if(argc<4||argc>10||argc%2||!duration(argv[1],&seconds))return 2;
    players=(unsigned)(argc-2)/2;
    for(i=0;i<players;i++){
        const char *event=argv[2+2*i],*mode=argv[3+2*i];
        if(!event_name(event))return 2;
        for(j=0;j<i;j++)if(!strcmp(event,argv[2+2*j]))return 2;
        if(!strcmp(mode,"motion"))modes[i]=1;
        else if(!strcmp(mode,"touch"))modes[i]=2;
        else if(!strcmp(mode,"both"))modes[i]=3;
        else if(strcmp(mode,"none"))return 2;
    }
    devices=calloc(GP_MAX_DEVICES,sizeof *devices);m=gp_multiplayer_create_with_auxiliary();
    if(!devices||!m||!inventory(devices,&count))goto done;
    for(i=0;i<players;i++){
        index=matches=0;
        for(k=0;k<count;k++)if(!strcmp(devices[k].event,argv[2+2*i])){index=k;matches++;}
        if(matches!=1||gp_multiplayer_assign(m,i,&devices[index])!=GP_SNAPSHOT_OK)goto done;
        stats_all.primary[i].status=GP_PLAYER_READY;
        for(j=0;j<2;j++)if(modes[i]&(1u<<j)){
            gp_auxiliary_kind kind=(gp_auxiliary_kind)(j+1);
            if(gp_multiplayer_aux_enable(m,i,kind)!=GP_SNAPSHOT_OK)goto done;
            stats_all.aux[2*i+j].status=GP_PLAYER_READY;
        }
    }
    /* A failed inventory check invalidates the entire selection; no empty
     * synthetic inventory and no output until all requested opens succeed. */
    if(!inventory(devices,&count)||!gp_multiplayer_reconcile(m,devices,count,primary_frame,&stats_all))goto done;
    for(i=0;i<players;i++)if(gp_multiplayer_status(m,i)!=GP_PLAYER_READY)goto done;
    start=ms();if(start<0)goto done;
    previous=start;deadline=start+(int64_t)seconds*1000;full=start+GP_PLAYER_WAIT_MAX_MS;loss=start+GP_PLAYER_LOSS_RETRY_MS;
    for(;;){
        gp_multiplayer_ready ready,pending;
        now=ms();if(now<previous)goto done;previous=now;
        if(now>=deadline)break;
        pending=gp_multiplayer_lost(m);wake=min(deadline,full);
        if(pending.primary||pending.auxiliary)wake=min(wake,loss);
        rc=gp_multiplayer_wait(m,wake>now?(int)(wake-now):0,&ready);
        if(rc<0){if(errno==EINTR)continue;goto done;}
        now=ms();if(now<previous)goto done;previous=now;
        if(now>=deadline)break;
        if(now>=full){
            if(!inventory(devices,&count)||!gp_multiplayer_reconcile(m,devices,count,primary_frame,&stats_all))goto done;
            now=ms();if(now<previous)goto done;previous=now;
            if(now>=deadline)break;
            ready.primary|=(1u<<GP_PLAYER_COUNT)-1u;ready.auxiliary|=(1u<<GP_PLAYER_AUX_COUNT)-1u;
            full=now+GP_PLAYER_WAIT_MAX_MS;
        }
        if(now>=loss){
            pending=gp_multiplayer_lost(m);ready.primary|=pending.primary;ready.auxiliary|=pending.auxiliary;
            loss=now+GP_PLAYER_LOSS_RETRY_MS;
        }
        gp_multiplayer_pump_ready(m,ready.primary,primary_frame,&stats_all);
        gp_multiplayer_aux_pump_ready(m,ready.auxiliary,aux_frame,&stats_all);
    }
    for(i=0;i<players;i++){
        report(i,"gamepad",&stats_all.primary[i],gp_multiplayer_status(m,i));
        for(j=0;j<2;j++)if(modes[i]&(1u<<j))report(i,j?"touch":"motion",&stats_all.aux[2*i+j],
            gp_multiplayer_aux_status(m,i,(gp_auxiliary_kind)(j+1)));
    }
    if(!ferror(stdout))result=0;
done:
    if(result)fputs("Unable to initialize or continue selected monitoring session\n",stderr);
    gp_multiplayer_destroy(m);free(devices);return result;
}

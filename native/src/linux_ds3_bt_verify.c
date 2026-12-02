#define _POSIX_C_SOURCE 200809L
#include "ds3_bt_recovery.h"

#ifdef GAMEPAD_HAVE_EVDEV
#include <limits.h>
#include <poll.h>
#include <time.h>

static int64_t monotonic_ms(void)
{
    struct timespec now;
    if(clock_gettime(CLOCK_MONOTONIC,&now))return -1;
    return (int64_t)now.tv_sec*1000+now.tv_nsec/1000000;
}
static bool resolve(const gp_ds3_bt_candidate *selected,gp_device *out)
{
    gp_ds3_bt_candidate candidates[GP_DS3_BT_MAX],found;gp_device devices[GP_MAX_DEVICES];
    size_t n=0,count=0;FILE *f;gp_result rc;
    if(!selected||gp_linux_ds3_bt_scan(candidates,GP_DS3_BT_MAX,&n)!=GP_OK||
       !gp_ds3_bt_select(candidates,n,&selected->physical,false,&found)||
       found.driver!=GP_DS3_BT_GENERIC||!gp_ds3_bt_same(selected,&found))return false;
    f=fopen("/proc/bus/input/devices","r");if(!f)return false;
    rc=gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,devices,GP_MAX_DEVICES,&count);
    fclose(f);
    return rc==GP_OK&&gp_ds3_bt_match_input(&found,devices,count,out);
}
bool gp_linux_ds3_bt_verify_press(void *context,const gp_ds3_bt_candidate *selected,bool *pressed)
{
    gp_device opening,ending;gp_capture capture={0};gp_multiplayer *manager=NULL;
    const gp_device *devices[GP_PLAYER_COUNT]={&opening,NULL,NULL,NULL};
    int64_t start,now;bool result=false,observed=false;
    (void)context;
    if(!pressed)return false;
    *pressed=false;
    if(!selected||!resolve(selected,&opening))return false;
    manager=gp_multiplayer_create();if(!manager)return false;
    if(gp_capture_begin(&capture,manager,devices)!=GP_SNAPSHOT_OK||
       !gp_ds3_bt_press_evidence(&capture.players[0],&observed))goto done;
    start=monotonic_ms();if(start<0)goto done;
    for(;;){
        struct pollfd fd={gp_multiplayer_fd(manager,0),POLLIN,0};int wait;
        now=monotonic_ms();if(now<start)goto done;
        if(now-start>=500)break;
        wait=(int)(500-(now-start));if(wait>50)wait=50;
        if(fd.fd<0||poll(&fd,1,wait)<0||(fd.revents&(POLLERR|POLLHUP|POLLNVAL)))goto done;
        gp_capture_pump(&capture);
        if(!gp_ds3_bt_press_evidence(&capture.players[0],&observed))goto done;
    }
    if(!resolve(selected,&ending)||!gp_device_matches(&opening,&ending)||
       !gp_linux_capture_reconcile(&capture)||!gp_ds3_bt_press_evidence(&capture.players[0],&observed))goto done;
    *pressed=observed;result=true;
done:
    gp_capture_end(&capture);gp_multiplayer_destroy(manager);return result;
}
#else
bool gp_linux_ds3_bt_verify_press(void *context,const gp_ds3_bt_candidate *selected,bool *pressed)
{
    (void)context;(void)selected;if(pressed)*pressed=false;return false;
}
#endif

#define _POSIX_C_SOURCE 200809L
#include "gamepad/capture.h"
#ifdef GAMEPAD_HAVE_EVDEV
#include <errno.h>
#include <poll.h>
#include <time.h>
#include <limits.h>

static int64_t monotonic_ms(void)
{
    struct timespec t;
    if(clock_gettime(CLOCK_MONOTONIC,&t))return -1;
    return (int64_t)t.tv_sec*1000+t.tv_nsec/1000000;
}
bool gp_linux_capture_reconcile(gp_capture *capture)
{
    gp_device devices[GP_MAX_DEVICES];
    size_t count=0;
    FILE *f=fopen("/proc/bus/input/devices","r");
    gp_result rc;
    if(!f)return false;
    rc=gp_inventory_read(f,sizeof(unsigned long)*CHAR_BIT,devices,GP_MAX_DEVICES,&count);
    fclose(f);
    if(rc!=GP_OK)return false;
    /* A final inventory mismatch must invalidate the exported snapshot.
     * Suspend all selected slots if the complete inventory is uncertain. */
    if(!gp_capture_reconcile(capture,devices,count))return false;
    return true;
}
gp_snapshot_result gp_linux_capture_window(const gp_device *const selected[GP_PLAYER_COUNT],FILE *out)
{
    gp_capture c={0};
    gp_multiplayer *m=gp_multiplayer_create();
    gp_snapshot_result rc=GP_SNAPSHOT_IO;
    int64_t start,now;
    unsigned i;
    if(!m)return rc;
    rc=gp_capture_begin(&c,m,selected);
    if(rc!=GP_SNAPSHOT_OK)goto done;
    start=monotonic_ms();
    if(start<0){rc=GP_SNAPSHOT_IO;goto done;}
    do{
        struct pollfd fds[GP_PLAYER_COUNT];
        int n,wait;
        now=monotonic_ms();
        if(now<start){rc=GP_SNAPSHOT_IO;goto done;}
        if(now-start>=500)break;
        wait=(int)(500-(now-start));if(wait>20)wait=20;
        for(i=0;i<GP_PLAYER_COUNT;i++){
            fds[i].fd=gp_multiplayer_fd(m,i);fds[i].events=POLLIN;fds[i].revents=0;
        }
        n=poll(fds,GP_PLAYER_COUNT,wait);
        if(n<0){if(errno==EINTR)continue;rc=GP_SNAPSHOT_IO;goto done;}
        gp_capture_pump(&c);
    }while(true);
    if(!gp_linux_capture_reconcile(&c)){gp_capture_suspend(&c);}
    /* Reconcile may have disconnected a slot without a notification. */
    for(i=0;i<GP_PLAYER_COUNT;i++){
        gp_player_status status=gp_multiplayer_status(m,i);
        if(status!=GP_PLAYER_READY){c.players[i].status=status;c.players[i].state=(gp_snapshot){0};}
    }
    rc=gp_capture_json(out,&c)?GP_SNAPSHOT_OK:GP_SNAPSHOT_IO;
done:
    gp_capture_end(&c);gp_multiplayer_destroy(m);return rc;
}
#else
bool gp_linux_capture_reconcile(gp_capture *capture){(void)capture;return false;}
gp_snapshot_result gp_linux_capture_window(const gp_device *const selected[GP_PLAYER_COUNT],FILE *out)
{
    (void)selected;(void)out;return GP_SNAPSHOT_UNSUPPORTED;
}
#endif

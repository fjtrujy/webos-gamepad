#include "linux_feedback_provider.h"
#include "linux_ff_internal.h"
#include "linux_leds_internal.h"
#include <string.h>
static gp_snapshot_result acquire(void *context,const gp_device *d,gp_feedback_feature feature,gp_feedback_handle *h)
{
    gp_snapshot_result rc;
    (void)context;
    if(!h)return GP_SNAPSHOT_INVALID;
    memset(h,0,sizeof *h);h->caps=(gp_feedback){GP_RUMBLE_UNKNOWN,-1};
    if(feature==GP_FEATURE_RUMBLE){
        gp_linux_ff *ff=NULL;
        rc=gp_linux_ff_open(d,&ff,&h->caps,&h->io);h->handle=ff;return rc;
    }
    if(feature==GP_FEATURE_LEDS){
        gp_linux_leds *leds=NULL;
        rc=gp_linux_leds_open(d,&leds,&h->io);h->handle=leds;
        if(rc==GP_SNAPSHOT_OK)h->led_mask=15;
        return rc;
    }
    return GP_SNAPSHOT_INVALID;
}
static void release(void *context,gp_feedback_feature feature,void *handle)
{
    (void)context;
    if(feature==GP_FEATURE_RUMBLE)gp_linux_ff_close(handle);
    if(feature==GP_FEATURE_LEDS)gp_linux_leds_close(handle);
}
gp_feedback_provider gp_linux_feedback_provider(void)
{
    return (gp_feedback_provider){NULL,acquire,release};
}

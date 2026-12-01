#include "gamepad/auxiliary_mapping.h"
#include <string.h>

/* For full int32 endpoints, span <= 2^32-1. The largest product
 * (2^32-1)*65535 + span/2 is safely below 2^48. */
static uint32_t scale(int32_t value,int32_t min,int32_t max,uint32_t range)
{
    uint64_t span=(uint64_t)((int64_t)max-min),delta;
    if(value<=min)return 0;
    if(value>=max)return range;
    delta=(uint64_t)((int64_t)value-min);
    return (uint32_t)((delta*range+span/2)/span);
}
bool gp_normalize_motion(const gp_motion_state *s,gp_normalized_motion *out)
{
    gp_motion_stream decoder;
    gp_normalized_motion result={0};
    unsigned i;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!gp_motion_init(&decoder,s))return false;
    result.available=s->mask;
    for(i=0;i<GP_MOTION_AXES;i++)if(s->mask&(1u<<i)){
        const gp_motion_axis *a=&s->axes[i];
        result.axes[i]=(int16_t)((int32_t)scale(a->value,a->minimum,a->maximum,65534)-32767);
    }
    *out=result;return true;
}
bool gp_normalize_touch(const gp_touch_state *s,gp_normalized_touch *out)
{
    gp_touch_stream decoder;
    gp_normalized_touch result={0};
    unsigned i;
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!gp_touch_init(&decoder,s))return false;
    result.slots=s->slots;result.clicked=s->clicked;
    for(i=0;i<s->slots;i++){
        const gp_touch_contact *c=&s->contacts[i];
        if(c->tracking_id<0)continue;
        result.active|=1u<<i;
        result.x[i]=(uint16_t)scale(c->x,s->xmin,s->xmax,65535);
        result.y[i]=(uint16_t)scale(c->y,s->ymin,s->ymax,65535);
    }
    *out=result;return true;
}

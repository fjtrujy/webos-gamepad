#include "gamepad/auxiliary_stream.h"
#include <string.h>

static void increment(uint64_t *n){if(*n!=UINT64_MAX)++*n;}
static gp_event_result loss(gp_aux_sync *s,bool boundary)
{
    s->phase=boundary?GP_AUX_RESYNC:GP_AUX_DROPPING;
    increment(&s->lost);return GP_EVENT_LOST;
}
/* Returns true when the decoder may consume this event. Otherwise the
 * result describes the common loss/resync state machine. */
static bool ready(gp_aux_sync *s,gp_event e,gp_event_result *out)
{
    *out=GP_EVENT_IGNORED;
    if(s->phase==GP_AUX_CLOSED)return false;
    if(e.type==GP_EV_SYN&&e.code==GP_SYN_DROPPED){*out=loss(s,false);return false;}
    if(s->phase==GP_AUX_DROPPING){
        if(e.type==GP_EV_SYN&&e.code==GP_SYN_REPORT){s->phase=GP_AUX_RESYNC;*out=GP_EVENT_RESYNC_REQUIRED;}
        return false;
    }
    if(s->phase==GP_AUX_RESYNC){*out=GP_EVENT_RESYNC_REQUIRED;return false;}
    return s->phase==GP_AUX_READY;
}
static bool motion_valid(const gp_motion_state *s)
{
    unsigned i;
    if(!s||(s->mask!=GP_MOTION_ACCEL_MASK&&s->mask!=GP_MOTION_GYRO_MASK&&
            s->mask!=(GP_MOTION_ACCEL_MASK|GP_MOTION_GYRO_MASK)))return false;
    for(i=0;i<GP_MOTION_AXES;i++){
        const gp_motion_axis *a=&s->axes[i];
        if(s->mask&(1u<<i)){
            if(a->minimum>=a->maximum||a->resolution<0)return false;
        }else if(a->value||a->minimum||a->maximum||a->resolution)return false;
    }
    return true;
}
void gp_motion_disconnect(gp_motion_stream *s){if(s)memset(s,0,sizeof *s);}
bool gp_motion_init(gp_motion_stream *s,const gp_motion_state *initial)
{
    gp_motion_state copy;
    if(!s)return false;
    if(!motion_valid(initial)){gp_motion_disconnect(s);return false;}
    copy=*initial;gp_motion_disconnect(s);s->current=s->pending=copy;s->sync.phase=GP_AUX_READY;return true;
}
gp_event_result gp_motion_feed(gp_motion_stream *s,gp_event e)
{
    gp_event_result result;
    if(!s)return GP_EVENT_IGNORED;
    if(!ready(&s->sync,e,&result))return result;
    if(e.type==GP_EV_SYN&&e.code==GP_SYN_REPORT){
        s->current=s->pending;increment(&s->sync.frames);return GP_EVENT_FRAME;
    }
    if(e.type==GP_EV_ABS&&e.code<GP_MOTION_AXES&&(s->pending.mask&(1u<<e.code))){
        /* Preserve raw signed driver values, even outside nominal range. */
        s->pending.axes[e.code].value=e.value;return GP_EVENT_PENDING;
    }
    return GP_EVENT_IGNORED;
}
bool gp_motion_snapshot(const gp_motion_stream *s,gp_motion_state *out)
{
    if(!out)return false;
    if(!s||s->sync.phase!=GP_AUX_READY){memset(out,0,sizeof *out);return false;}
    *out=s->current;return true;
}
bool gp_motion_resync(gp_motion_stream *s,const gp_motion_state *fresh)
{
    unsigned i;
    if(!s||s->sync.phase!=GP_AUX_RESYNC)return false;
    if(!motion_valid(fresh)||fresh->mask!=s->current.mask)goto changed;
    for(i=0;i<GP_MOTION_AXES;i++){
        const gp_motion_axis *a=&fresh->axes[i],*b=&s->current.axes[i];
        if(a->minimum!=b->minimum||a->maximum!=b->maximum||a->resolution!=b->resolution)goto changed;
    }
    s->current=s->pending=*fresh;s->sync.phase=GP_AUX_READY;return true;
changed:
    gp_motion_disconnect(s);return false;
}
static bool touch_valid(const gp_touch_state *s)
{
    unsigned i,j;
    if(!s||!s->slots||s->slots>GP_TOUCH_SLOTS||s->selected>=s->slots||s->xmin>=s->xmax||s->ymin>=s->ymax)return false;
    for(i=0;i<s->slots;i++){
        const gp_touch_contact *c=&s->contacts[i];
        if(c->tracking_id < -1||
           (c->x_known&&(c->x<s->xmin||c->x>s->xmax))||
           (c->y_known&&(c->y<s->ymin||c->y>s->ymax)))return false;
        if(c->tracking_id>=0){
            if(!c->x_known||!c->y_known)return false;
            for(j=0;j<i;j++)if(s->contacts[j].tracking_id==c->tracking_id)return false;
        }
    }
    return true;
}
static void canonical_touch(gp_touch_state *s)
{
    unsigned i;
    for(i=0;i<GP_TOUCH_SLOTS;i++){
        if(i>=s->slots){memset(&s->contacts[i],0,sizeof s->contacts[i]);s->contacts[i].tracking_id=-1;}
        else{
            if(!s->contacts[i].x_known)s->contacts[i].x=0;
            if(!s->contacts[i].y_known)s->contacts[i].y=0;
        }
    }
}
void gp_touch_disconnect(gp_touch_stream *s){if(s)memset(s,0,sizeof *s);}
bool gp_touch_init(gp_touch_stream *s,const gp_touch_state *initial)
{
    gp_touch_state copy;
    if(!s)return false;
    if(!touch_valid(initial)){gp_touch_disconnect(s);return false;}
    copy=*initial;canonical_touch(&copy);gp_touch_disconnect(s);s->current=s->pending=copy;s->sync.phase=GP_AUX_READY;return true;
}
gp_event_result gp_touch_feed(gp_touch_stream *s,gp_event e)
{
    gp_event_result result;
    gp_touch_contact *c;
    if(!s)return GP_EVENT_IGNORED;
    if(!ready(&s->sync,e,&result))return result;
    if(e.type==GP_EV_SYN&&e.code==GP_SYN_REPORT){
        if(!touch_valid(&s->pending))return loss(&s->sync,true);
        s->current=s->pending;increment(&s->sync.frames);return GP_EVENT_FRAME;
    }
    if(e.type==GP_EV_KEY&&e.code==GP_TOUCH_CLICK&&(e.value==0||e.value==1)){
        s->pending.clicked=e.value!=0;return GP_EVENT_PENDING;
    }
    if(e.type!=GP_EV_ABS)return GP_EVENT_IGNORED;
    if(e.code==GP_TOUCH_SLOT){
        if(e.value<0||(unsigned)e.value>=s->pending.slots)return loss(&s->sync,false);
        s->pending.selected=(unsigned)e.value;return GP_EVENT_PENDING;
    }
    c=&s->pending.contacts[s->pending.selected];
    switch(e.code){
    case GP_TOUCH_TRACKING:
        if(e.value < -1)return loss(&s->sync,false);
        c->tracking_id=e.value;break;
    case GP_TOUCH_X:
        if(e.value<s->pending.xmin||e.value>s->pending.xmax)return loss(&s->sync,false);
        c->x=e.value;c->x_known=true;break;
    case GP_TOUCH_Y:
        if(e.value<s->pending.ymin||e.value>s->pending.ymax)return loss(&s->sync,false);
        c->y=e.value;c->y_known=true;break;
    default:return GP_EVENT_IGNORED;
    }
    return GP_EVENT_PENDING;
}
bool gp_touch_snapshot(const gp_touch_stream *s,gp_touch_state *out)
{
    if(!out)return false;
    if(!s||s->sync.phase!=GP_AUX_READY){memset(out,0,sizeof *out);return false;}
    *out=s->current;return true;
}
bool gp_touch_resync(gp_touch_stream *s,const gp_touch_state *fresh)
{
    gp_touch_state copy;
    if(!s||s->sync.phase!=GP_AUX_RESYNC)return false;
    if(!touch_valid(fresh)||fresh->slots!=s->current.slots||
       fresh->xmin!=s->current.xmin||fresh->xmax!=s->current.xmax||
       fresh->ymin!=s->current.ymin||fresh->ymax!=s->current.ymax){
        gp_touch_disconnect(s);return false;
    }
    copy=*fresh;canonical_touch(&copy);s->current=s->pending=copy;s->sync.phase=GP_AUX_READY;return true;
}

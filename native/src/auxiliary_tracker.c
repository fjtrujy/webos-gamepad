#include "gamepad/auxiliary_tracker.h"
#include <string.h>

static void increment(uint32_t *n,bool *saturated)
{if(*n==UINT32_MAX)*saturated=true;else ++*n;}
static void touch_loss(gp_touch_tracker *t)
{memset(t,0,sizeof *t);t->pending.discontinuity=true;}
bool gp_touch_tracker_feed(gp_touch_tracker *t,const gp_touch_state *s)
{
    gp_normalized_touch next;gp_touch_frame *p;unsigned i;
    if(!t)return false;
    p=&t->pending;
    if(!gp_normalize_touch(s,&next)){touch_loss(t);return false;}
    if(p->ready&&(next.slots!=p->state.slots||s->xmin!=t->xmin||s->xmax!=t->xmax||
                 s->ymin!=t->ymin||s->ymax!=t->ymax))touch_loss(t);
    if(p->ready){
        for(i=0;i<next.slots;i++){
            bool before=(p->state.active&(1u<<i))!=0,after=(next.active&(1u<<i))!=0;
            bool replaced=before&&after&&t->tracking[i]!=s->contacts[i].tracking_id;
            if(before&&(!after||replaced))increment(&p->ends[i],&p->saturated);
            if(after&&(!before||replaced))increment(&p->begins[i],&p->saturated);
        }
        if(next.clicked&&!p->state.clicked)increment(&p->click_presses,&p->saturated);
        if(!next.clicked&&p->state.clicked)increment(&p->click_releases,&p->saturated);
    }
    for(i=0;i<GP_TOUCH_SLOTS;i++)t->tracking[i]=(next.active&(1u<<i))?s->contacts[i].tracking_id:-1;
    t->xmin=s->xmin;t->xmax=s->xmax;t->ymin=s->ymin;t->ymax=s->ymax;
    p->state=next;p->ready=true;return true;
}
bool gp_touch_tracker_take(gp_touch_tracker *t,gp_touch_frame *out)
{
    if(!out)return false;
    if(!t){memset(out,0,sizeof *out);return false;}
    if(out==&t->pending)return false;
    *out=t->pending;
    memset(t->pending.begins,0,sizeof t->pending.begins);memset(t->pending.ends,0,sizeof t->pending.ends);
    t->pending.click_presses=t->pending.click_releases=0;t->pending.discontinuity=t->pending.saturated=false;
    return true;
}
static void motion_loss(gp_motion_tracker *t)
{memset(t,0,sizeof *t);t->pending.discontinuity=true;}
static bool same_motion_schema(const gp_motion_tracker *t,const gp_motion_state *s)
{
    unsigned i;
    if(s->mask!=t->pending.state.available)return false;
    for(i=0;i<GP_MOTION_AXES;i++){
        const gp_motion_axis *a=&s->axes[i],*b=&t->schema[i];
        if(a->minimum!=b->minimum||a->maximum!=b->maximum||a->resolution!=b->resolution)return false;
    }
    return true;
}
bool gp_motion_tracker_feed(gp_motion_tracker *t,const gp_motion_state *s)
{
    gp_normalized_motion next;gp_motion_frame *p;unsigned i;
    if(!t)return false;
    p=&t->pending;
    if(!gp_normalize_motion(s,&next)){motion_loss(t);return false;}
    if(p->ready&&!same_motion_schema(t,s))motion_loss(t);
    if(p->ready){
        for(i=0;i<GP_MOTION_AXES;i++)if(next.available&(1u<<i)){
            int16_t value=next.axes[i];
            if(!p->samples||value<p->minimum[i])p->minimum[i]=value;
            if(!p->samples||value>p->maximum[i])p->maximum[i]=value;
        }
        increment(&p->samples,&p->saturated);
    }else{
        for(i=0;i<GP_MOTION_AXES;i++)t->schema[i]=(gp_motion_axis){0,s->axes[i].minimum,s->axes[i].maximum,s->axes[i].resolution};
    }
    p->state=next;p->ready=true;return true;
}
bool gp_motion_tracker_take(gp_motion_tracker *t,gp_motion_frame *out)
{
    if(!out)return false;
    if(!t){memset(out,0,sizeof *out);return false;}
    if(out==&t->pending)return false;
    *out=t->pending;
    memset(t->pending.minimum,0,sizeof t->pending.minimum);memset(t->pending.maximum,0,sizeof t->pending.maximum);
    t->pending.samples=0;t->pending.discontinuity=t->pending.saturated=false;return true;
}

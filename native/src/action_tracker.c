#include "gamepad/action_tracker.h"
#include <string.h>

static bool valid(const gp_mapped_state *s)
{
    size_t i;
    const uint32_t buttons=(UINT32_C(1)<<GP_ACTION_COUNT)-1;
    const uint32_t axes=(UINT32_C(1)<<GP_LOGICAL_AXIS_COUNT)-1;
    if(!s||(s->buttons_available&~buttons)||(s->buttons_pressed&~s->buttons_available)||(s->axes_available&~axes))return false;
    for(i=0;i<GP_LOGICAL_AXIS_COUNT;++i){
        if(!(s->axes_available&(UINT32_C(1)<<i))&&s->axes[i])return false;
        if(s->axes[i]==INT16_MIN||(i>=GP_LEFT_TRIGGER&&s->axes[i]<0))return false;
    }
    return true;
}
static void increment(uint32_t *value,bool *saturated)
{
    if(*value==UINT32_MAX)*saturated=true;
    else ++*value;
}
bool gp_action_tracker_feed(gp_action_tracker *t,const gp_mapped_state *s)
{
    gp_action_frame *p;
    gp_mapped_state next;
    size_t i;
    if(!t)return false;
    p=&t->pending;
    if(!valid(s)){
        memset(p,0,sizeof(*p));
        p->discontinuity=true;
        return false;
    }
    next=*s;
    if(p->ready&&(next.buttons_available!=p->state.buttons_available||next.axes_available!=p->state.axes_available)){
        memset(p,0,sizeof(*p));p->discontinuity=true;
    }
    if(p->ready)for(i=0;i<GP_ACTION_COUNT;++i){
        uint32_t bit=UINT32_C(1)<<i;
        bool before=(p->state.buttons_pressed&bit)!=0,after=(next.buttons_pressed&bit)!=0;
        if(after&&!before)increment(&p->presses[i],&p->saturated);
        else if(before&&!after)increment(&p->releases[i],&p->saturated);
    }
    p->state=next;p->ready=true;
    return true;
}
bool gp_action_tracker_take(gp_action_tracker *t,gp_action_frame *out)
{
    if(!out)return false;
    if(!t||out==&t->pending){if(!t)memset(out,0,sizeof(*out));return false;}
    *out=t->pending;
    memset(t->pending.presses,0,sizeof(t->pending.presses));
    memset(t->pending.releases,0,sizeof(t->pending.releases));
    t->pending.discontinuity=false;t->pending.saturated=false;
    return true;
}

#include "broker_consent.h"
#include <string.h>

void gp_broker_consent_clear(gp_broker_consent *s)
{
    if(s)memset(s,0,sizeof *s);
}

static bool candidate(const gp_device *d)
{
    return d&&d->bus==3&&d->vendor==0x045e&&d->product==0x028e&&d->version==0x0110;
}
static bool available(const gp_xinput_session_info *info)
{
    return info&&!info->attempted&&info->instance[0]&&
        memchr(info->instance,0,sizeof info->instance)!=NULL;
}
static bool current(const gp_broker_consent *s,const gp_device *d,
    const gp_xinput_session_info *info,int64_t now)
{
    return s&&s->pending&&available(info)&&candidate(d)&&
        gp_device_matches(&s->device,d)&&!strcmp(s->instance,info->instance)&&
        now>=s->inspected_at&&now-s->inspected_at<=GP_BROKER_INSPECTION_MS;
}
bool gp_broker_consent_inspect(gp_broker_consent *s,const gp_device *d,
    const gp_xinput_session_info *info,int64_t now)
{
    if(!s)return false;
    gp_broker_consent_clear(s);
    if(now<0||!candidate(d)||!available(info))return false;
    s->device=*d;
    strcpy(s->instance,info->instance);
    s->inspected_at=now;s->pending=true;
    return true;
}

/* Compare every field, not padding or the order of received JSON. Native
 * snapshots are ordered by code. Refuse an inconsistent capability shape. */
static bool same_state(const gp_snapshot *a,const gp_snapshot *b)
{
    size_t i;
    if(a->button_count!=b->button_count||a->axis_count!=b->axis_count)return false;
    for(i=0;i<a->button_count;i++)
        if(a->buttons[i].code!=b->buttons[i].code||a->buttons[i].pressed!=b->buttons[i].pressed)return false;
    for(i=0;i<a->axis_count;i++){
        const gp_axis *x=&a->axes[i],*y=&b->axes[i];
        if(x->code!=y->code||x->value!=y->value||x->minimum!=y->minimum||
           x->maximum!=y->maximum||x->flat!=y->flat)return false;
    }
    return true;
}
bool gp_broker_consent_observe(gp_broker_consent *s,const gp_device *d,
    const gp_xinput_session_info *info,const gp_observation *o,int64_t now)
{
    gp_event_stream validation;
    size_t i;
    if(!current(s,d,info,now)||!o||!o->valid||o->frames>1024||
       o->lost||o->changed_frames||o->button_transitions||!o->state.button_count||
       !gp_event_stream_init(&validation,&o->state)||
       (s->quiet&&(now<s->observed_at||!same_state(&s->baseline,&o->state)))){
        gp_broker_consent_clear(s);return false;
    }
    for(i=0;i<o->state.button_count;i++)if(o->state.buttons[i].pressed){
        gp_broker_consent_clear(s);return false;
    }
    s->baseline=o->state;s->observed_at=now;s->quiet=true;
    return true;
}
bool gp_broker_consent_consume(gp_broker_consent *s,const gp_device *d,
    const gp_xinput_session_info *info,const char *requested_instance,
    bool confirmed,bool actuated,int64_t now)
{
    bool permitted=current(s,d,info,now)&&s->quiet&&requested_instance&&
        !strcmp(s->instance,requested_instance)&&confirmed&&actuated&&
        now>=s->observed_at&&now-s->observed_at<=GP_BROKER_QUIET_MS;
    gp_broker_consent_clear(s);
    return permitted;
}

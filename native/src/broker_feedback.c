#include "broker_feedback.h"
#include <string.h>

/* Deliberately only memory-backed fixtures. No hardware adapter is called
 * from this lab, even in an experimental hardware-feedback build. */
static bool check(void *p){return ((gp_feedback_fixture *)p)->connected;}
static bool pulse(void *p,uint16_t strong,uint16_t weak,unsigned duration)
{
    gp_feedback_fixture *f=p;
    f->rumble=true;f->strong=strong;f->weak=weak;f->duration=duration;return true;
}
static bool stop(void *p)
{
    gp_feedback_fixture *f=p;
    f->rumble=false;f->strong=f->weak=0;f->duration=0;return true;
}
static bool read_leds(void *p,uint8_t *mask){*mask=((gp_feedback_fixture *)p)->leds;return true;}
static bool set_leds(void *p,uint8_t mask){((gp_feedback_fixture *)p)->leds=mask;return true;}

/* The fixture provider uses separate ownership handles for each feature.
 * Its only resources are in-memory fixture state. */
static gp_snapshot_result fixture_open(void *context,const gp_device *d,gp_feedback_feature feature,gp_feedback_handle *h)
{
    gp_broker_feedback *b=context;unsigned slot;
    if(strlen(d->event)!=6||strncmp(d->event,"event",5)||d->event[5]<'1'||d->event[5]>'3')return GP_SNAPSHOT_INVALID;
    slot=(unsigned)(d->event[5]-'1');
    gp_feedback_fixture *f=&b->fixtures[slot];
    memset(h,0,sizeof *h);h->caps=(gp_feedback){GP_RUMBLE_UNKNOWN,-1};
    if(feature==GP_FEATURE_RUMBLE){
        h->handle=&f->strong;h->caps=(gp_feedback){GP_RUMBLE_SUPPORTED,16};
        h->io=(gp_feedback_session_io){f,check,pulse,stop,NULL,NULL};
    }else if(feature==GP_FEATURE_LEDS&&slot<2){
        h->handle=&f->leds;h->led_mask=15;
        h->io=(gp_feedback_session_io){f,check,NULL,NULL,read_leds,set_leds};
    }else return GP_SNAPSHOT_UNSUPPORTED;
    return GP_SNAPSHOT_OK;
}
static void fixture_close(void *context,gp_feedback_feature feature,void *handle)
{(void)context;(void)feature;(void)handle;}
bool gp_broker_feedback_active(const gp_broker_feedback *b){return b&&gp_feedback_group_active(&b->group);}
void gp_broker_feedback_close(gp_broker_feedback *b)
{
    if(!b)return;
    (void)gp_feedback_group_close(&b->group);
    memset(b,0,sizeof *b);
}
bool gp_broker_feedback_tick(gp_broker_feedback *b,int64_t now)
{
    if(!gp_broker_feedback_active(b))return false;
    if(!gp_feedback_group_tick(&b->group,now)){gp_broker_feedback_close(b);return false;}
    return true;
}
bool gp_broker_feedback_start(gp_broker_feedback *b,const char *token,int64_t now)
{
    unsigned i;gp_device devices[3]={0};gp_feedback_selection selected[4]={0};
    gp_feedback_provider provider={b,fixture_open,fixture_close};
    if(!b||gp_broker_feedback_active(b))return false;
    memset(b,0,sizeof *b);
    for(i=0;i<GP_FEEDBACK_FIXTURES;i++)b->fixtures[i].connected=true;
    for(i=0;i<3;i++){
        devices[i].bus=3;
        snprintf(devices[i].event,sizeof devices[i].event,"event%u",i+1);
        snprintf(devices[i].sysfs,sizeof devices[i].sysfs,"/devices/fixture%u/input/input%u",i+1,i+1);
        selected[i]=(gp_feedback_selection){&devices[i],GP_FEATURE_RUMBLE|(i<2?GP_FEATURE_LEDS:0)};
    }
    if(gp_feedback_group_start(&b->group,&provider,selected,token,true,now)!=GP_SNAPSHOT_OK){gp_broker_feedback_close(b);return false;}
    return true;
}
bool gp_broker_feedback_access(gp_broker_feedback *b,const char *token,int64_t now)
{
    return gp_broker_feedback_active(b)&&gp_feedback_group_access(&b->group,token,now);
}
static bool selected(gp_broker_feedback *b,unsigned slot)
{return gp_broker_feedback_active(b)&&slot>=1&&slot<=GP_FEEDBACK_FIXTURES&&b->fixtures[slot-1].connected;}
gp_feedback_result gp_broker_feedback_pulse(gp_broker_feedback *b,unsigned slot,unsigned strong,unsigned weak,unsigned duration,bool confirmed,int64_t now)
{
    if(!selected(b,slot)||now<0||now!=b->group.last_ms)return GP_FEEDBACK_INVALID;
    return gp_feedback_group_pulse(&b->group,slot,strong,weak,duration,confirmed);
}
gp_feedback_result gp_broker_feedback_player(gp_broker_feedback *b,unsigned slot,unsigned player,bool confirmed)
{
    if(!selected(b,slot))return GP_FEEDBACK_INVALID;
    return gp_feedback_group_player(&b->group,slot,player,confirmed);
}
gp_feedback_result gp_broker_feedback_disconnect(gp_broker_feedback *b,unsigned slot)
{
    if(!selected(b,slot))return GP_FEEDBACK_INVALID;
    b->fixtures[slot-1].connected=false;
    (void)gp_feedback_group_remove(&b->group,slot);
    /* The synthetic removal is definitive, unlike a physical identity
     * failure. Discard its state and release simulated reservations. */
    memset(&b->fixtures[slot-1],0,sizeof b->fixtures[slot-1]);
    b->group.slots[slot-1].player=b->group.slots[slot-1].reserved_players=0;
    return GP_FEEDBACK_OK;
}
bool gp_broker_feedback_json(const gp_broker_feedback *b,FILE *out)
{
    unsigned i;
    if(!gp_broker_feedback_active(b)||!out)return false;
    fputs("{\"returnValue\":true,\"simulation\":true,\"players\":[",out);
    for(i=0;i<GP_FEEDBACK_FIXTURES;i++){
        const gp_feedback_fixture *f=&b->fixtures[i];
        fprintf(out,"%s{\"slot\":%u,\"connected\":%s,\"ledSupported\":%s,\"rumbleSupported\":%s,\"ledMask\":%u,\"rumbleActive\":%s,\"strong\":%u,\"weak\":%u}",
            i?",":"",i+1,f->connected?"true":"false",i<2?"true":"false",i<3?"true":"false",
            (unsigned)f->leds,f->rumble?"true":"false",(unsigned)f->strong,(unsigned)f->weak);
    }
    fputs("]}\n",out);return !ferror(out);
}

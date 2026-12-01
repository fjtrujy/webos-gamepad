#include "feedback_pilot.h"
#include <string.h>

static bool token_valid(const char *s)
{
    size_t i;
    if(!s||strlen(s)!=32)return false;
    for(i=0;i<32;i++)if(!strchr("0123456789abcdef",s[i]))return false;
    return true;
}
static bool token_matches(const char *given,const char *expected)
{return token_valid(given)&&expected[0]&&!strcmp(given,expected);}
static bool instance_valid(const gp_feedback_inspection *i)
{return i->instance.input_ino&&i->instance.node_ino&&!(i->features&~3u);}
static bool instance_equal(const gp_feedback_inspection *a,const gp_feedback_inspection *b)
{
    return a->instance.input_dev==b->instance.input_dev&&a->instance.input_ino==b->instance.input_ino&&
        a->instance.node_dev==b->instance.node_dev&&a->instance.node_ino==b->instance.node_ino;
}
static bool device_valid(const gp_device *d)
{
    size_t i;
    if(!d||(d->bus!=3&&d->bus!=5)||!memchr(d->event,0,sizeof d->event)||
       !memchr(d->sysfs,0,sizeof d->sysfs)||!memchr(d->name,0,sizeof d->name)||
       !memchr(d->unique,0,sizeof d->unique)||!memchr(d->physical,0,sizeof d->physical)||
       strncmp(d->event,"event",5)||!d->event[5]||strncmp(d->sysfs,"/devices/",9))return false;
    for(i=5;d->event[i];i++)if(d->event[i]<'0'||d->event[i]>'9')return false;
    return !strstr(d->sysfs,"/../")&&!strstr(d->sysfs,"/./")&&!strstr(d->sysfs,"//");
}
static int64_t capped(int64_t start,int64_t interval,int64_t limit)
{return limit-start<interval?limit:start+interval;}
static bool refresh(gp_feedback_pilot *p)
{
    int64_t now=p->io.clock(p->io.context);
    if(now<p->last_ms||now>=p->deadline||now>=p->limit)return false;
    p->last_ms=now;return true;
}
/* A final deadline check at the adapter boundary, after any synchronous
 * identity/readback checks. Cleanup is deliberately not time-gated. */
static bool forward_allowed(gp_feedback_pilot *p)
{
    if(!p->forward_pending)return false;
    p->forward_pending=false;
    if(!refresh(p)||p->deadline-p->last_ms<GP_PILOT_MIN_REMAINING_MS)return false;
    p->adapter_attempted=true;return true;
}
static bool adapter_check(void *context)
{
    gp_feedback_pilot *p=context;return p->adapter_io.check(p->adapter_io.context);
}
static bool adapter_start(void *context,uint16_t strong,uint16_t weak,unsigned duration)
{
    gp_feedback_pilot *p=context;
    return forward_allowed(p)&&p->adapter_io.start(p->adapter_io.context,strong,weak,duration);
}
static bool adapter_stop(void *context)
{
    gp_feedback_pilot *p=context;return p->adapter_io.stop(p->adapter_io.context);
}
static bool adapter_read(void *context,uint8_t *mask)
{
    gp_feedback_pilot *p=context;return p->adapter_io.read_leds(p->adapter_io.context,mask);
}
static bool adapter_set(void *context,uint8_t mask)
{
    gp_feedback_pilot *p=context;
    if(p->forward_pending&&!forward_allowed(p))return false;
    return p->adapter_io.set_leds(p->adapter_io.context,mask);
}
gp_feedback_result gp_feedback_pilot_close(gp_feedback_pilot *p)
{
    if(!p)return GP_FEEDBACK_INVALID;
    if(p->phase==GP_PILOT_IDLE||p->phase==GP_PILOT_CLOSED)return p->cleanup;
    p->cleanup=gp_feedback_group_close(&p->group);
    if(p->cleanup!=GP_FEEDBACK_OK||p->result==GP_FEEDBACK_UNCERTAIN)p->quarantined=true;
    memset(p->challenge,0,sizeof p->challenge);
    memset(&p->adapter_io,0,sizeof p->adapter_io);p->forward_pending=false;
    p->phase=GP_PILOT_CLOSED;return p->cleanup;
}
bool gp_feedback_pilot_cancel(gp_feedback_pilot *p,const char *token,gp_feedback_result *cleanup)
{
    if(!p||!cleanup||p->phase==GP_PILOT_IDLE||
       !token_matches(token,p->phase==GP_PILOT_PREPARED?p->challenge:p->session))return false;
    *cleanup=gp_feedback_pilot_close(p);return true;
}
static gp_snapshot_result inspect_same(gp_feedback_pilot *p)
{
    gp_feedback_inspection current={0};
    gp_snapshot_result rc=p->io.inspect(p->io.context,&p->device,&current);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    if(!instance_valid(&current)||!instance_equal(&current,&p->inspection))return GP_SNAPSHOT_GONE;
    if(!(current.features&p->feature))return GP_SNAPSHOT_UNSUPPORTED;
    return GP_SNAPSHOT_OK;
}
gp_snapshot_result gp_feedback_pilot_prepare(gp_feedback_pilot *p,const gp_feedback_pilot_io *io,
    const gp_device *d,gp_feedback_feature feature,unsigned player,int64_t limit)
{
    int64_t now;gp_snapshot_result rc;
    if(!p||p->quarantined||(p->phase!=GP_PILOT_IDLE&&p->phase!=GP_PILOT_CLOSED)||
       !io||!io->clock||!io->nonce||!io->inspect||!io->provider.open||!io->provider.close||
       !device_valid(d)||(feature!=GP_FEATURE_RUMBLE&&feature!=GP_FEATURE_LEDS)||
       (feature==GP_FEATURE_RUMBLE?player!=0:player<1||player>4))return GP_SNAPSHOT_INVALID;
    now=io->clock(io->context);
    if(now<0||limit<=now||limit-now<GP_PILOT_MIN_REMAINING_MS)return GP_SNAPSHOT_INVALID;
    memset(p,0,sizeof *p);p->io=*io;p->device=*d;p->feature=feature;p->player=player;
    p->last_ms=now;p->limit=limit;p->deadline=capped(now,GP_PILOT_CONSENT_MS,limit);
    p->phase=GP_PILOT_PREPARED;
    rc=io->inspect(io->context,d,&p->inspection);
    if(rc!=GP_SNAPSHOT_OK)goto fail;
    if(!instance_valid(&p->inspection)){rc=GP_SNAPSHOT_IO;goto fail;}
    if(!(p->inspection.features&feature)){rc=GP_SNAPSHOT_UNSUPPORTED;goto fail;}
    if(!io->nonce(io->context,p->challenge)||p->challenge[32]||!token_valid(p->challenge)||!refresh(p)){
        rc=GP_SNAPSHOT_IO;goto fail;
    }
    return GP_SNAPSHOT_OK;
fail:
    (void)gp_feedback_pilot_close(p);return rc;
}
gp_snapshot_result gp_feedback_pilot_arm(gp_feedback_pilot *p,const char *challenge,bool confirmed)
{
    gp_feedback_selection selected[GP_FEEDBACK_GROUP_SLOTS]={0};
    char consumed[33];gp_snapshot_result rc=GP_SNAPSHOT_INVALID;
    if(!p||p->phase!=GP_PILOT_PREPARED||!token_matches(challenge,p->challenge))return rc;
    memcpy(consumed,p->challenge,sizeof consumed);memset(p->challenge,0,sizeof p->challenge);
    if(!confirmed||!refresh(p))goto fail;
    rc=inspect_same(p);if(rc!=GP_SNAPSHOT_OK)goto fail;
    if(!refresh(p)||p->limit-p->last_ms<GP_PILOT_MIN_REMAINING_MS||
       !p->io.nonce(p->io.context,p->session)||p->session[32]||
       !token_valid(p->session)||!strcmp(consumed,p->session)||!refresh(p)){
        rc=GP_SNAPSHOT_IO;goto fail;
    }
    selected[0]=(gp_feedback_selection){&p->device,p->feature};
    rc=gp_feedback_group_start(&p->group,&p->io.provider,selected,p->session,true,p->last_ms);
    if(rc!=GP_SNAPSHOT_OK)goto fail;
    /* Do not renew a lease after slow acquisition. Verify that the exact
     * pre-consent instance still exists, then advance the broker clock. */
    if(p->group.deadline<p->deadline)p->deadline=p->group.deadline;
    rc=inspect_same(p);if(rc!=GP_SNAPSHOT_OK)goto fail;
    if(!refresh(p)||!gp_feedback_group_tick(&p->group,p->last_ms)||!refresh(p)){
        rc=GP_SNAPSHOT_IO;goto fail;
    }
    if(p->group.slots[0].rumble.retired||p->group.slots[0].leds.retired||
       p->deadline-p->last_ms<GP_PILOT_MIN_REMAINING_MS){rc=GP_SNAPSHOT_GONE;goto fail;}
    {gp_feedback_session *s=p->feature==GP_FEATURE_RUMBLE?&p->group.slots[0].rumble.session:&p->group.slots[0].leds.session;
     p->adapter_io=s->io;
     s->io=(gp_feedback_session_io){p,adapter_check,
        p->feature==GP_FEATURE_RUMBLE?adapter_start:NULL,p->feature==GP_FEATURE_RUMBLE?adapter_stop:NULL,
        p->feature==GP_FEATURE_LEDS?adapter_read:NULL,p->feature==GP_FEATURE_LEDS?adapter_set:NULL};}
    p->phase=GP_PILOT_ARMED;return GP_SNAPSHOT_OK;
fail:
    (void)gp_feedback_pilot_close(p);return rc;
}
bool gp_feedback_pilot_tick(gp_feedback_pilot *p)
{
    gp_feedback_owned *o;
    if(!p||p->phase==GP_PILOT_IDLE||p->phase==GP_PILOT_CLOSED)return false;
    if(!refresh(p)){(void)gp_feedback_pilot_close(p);return false;}
    if(p->phase==GP_PILOT_PREPARED)return true;
    if(!gp_feedback_group_tick(&p->group,p->last_ms)){
        (void)gp_feedback_pilot_close(p);return false;
    }
    o=p->feature==GP_FEATURE_RUMBLE?&p->group.slots[0].rumble:&p->group.slots[0].leds;
    if(o->retired){p->result=o->result;(void)gp_feedback_pilot_close(p);return false;}
    if(!refresh(p)){(void)gp_feedback_pilot_close(p);return false;}
    return true;
}
gp_feedback_result gp_feedback_pilot_fire(gp_feedback_pilot *p,const char *session,bool confirmed)
{
    gp_feedback_result rc;
    if(!p||p->phase!=GP_PILOT_ARMED||!token_matches(session,p->session))return GP_FEEDBACK_INVALID;
    /* Matching token consumes the one-shot action even on denial. */
    p->phase=GP_PILOT_OBSERVING;
    if(!confirmed){p->result=GP_FEEDBACK_CONFIRMATION_REQUIRED;goto fail;}
    if(!gp_feedback_pilot_tick(p)){
        if(p->result==GP_FEEDBACK_OK)p->result=GP_FEEDBACK_CHANGED;
        return p->result;
    }
    if(inspect_same(p)!=GP_SNAPSHOT_OK||!refresh(p)||
       p->deadline-p->last_ms<GP_PILOT_MIN_REMAINING_MS){p->result=GP_FEEDBACK_CHANGED;goto fail;}
    if(!gp_feedback_group_tick(&p->group,p->last_ms)||!refresh(p)||
       p->deadline-p->last_ms<GP_PILOT_MIN_REMAINING_MS){p->result=GP_FEEDBACK_CHANGED;goto fail;}
    {gp_feedback_owned *o=p->feature==GP_FEATURE_RUMBLE?&p->group.slots[0].rumble:&p->group.slots[0].leds;
     if(o->retired){p->result=o->result;goto fail;}}
    /* The owned adapter checks the pinned handle again before writing.
     * Timestamp is sampled by the server, not supplied by the UI. */
    p->attempted=true;p->forward_pending=true;
    rc=p->feature==GP_FEATURE_RUMBLE?
        gp_feedback_group_pulse(&p->group,1,GP_PILOT_MOTOR_PERCENT,GP_PILOT_MOTOR_PERCENT,GP_PILOT_PULSE_MS,true):
        gp_feedback_group_player(&p->group,1,p->player,true);
    p->forward_pending=false;
    p->result=rc;
    if(rc!=GP_FEEDBACK_OK)goto fail;
    if(!refresh(p)){p->result=GP_FEEDBACK_UNCERTAIN;goto fail;}
    return rc;
fail:
    (void)gp_feedback_pilot_close(p);return p->result;
}
bool gp_feedback_pilot_status(gp_feedback_pilot *p,const char *session,FILE *out)
{
    static const char *phases[]={"idle","prepared","armed","observing","closed"};
    if(!p||!out||!token_matches(session,p->session)||p->phase<GP_PILOT_ARMED)return false;
    (void)gp_feedback_pilot_tick(p);
    fprintf(out,"{\"phase\":\"%s\",\"attempted\":%s,\"adapterAttempted\":%s,\"result\":%u,\"cleanup\":",
        phases[p->phase],p->attempted?"true":"false",p->adapter_attempted?"true":"false",(unsigned)p->result);
    if(p->phase==GP_PILOT_CLOSED)fprintf(out,"%u",(unsigned)p->cleanup);else fputs("null",out);
    fprintf(out,",\"quarantined\":%s,\"physicalVerified\":false}\n",p->quarantined?"true":"false");
    return !ferror(out);
}

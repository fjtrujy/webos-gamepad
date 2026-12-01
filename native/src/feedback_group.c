#include "feedback_group.h"
#include <string.h>

static bool token_valid(const char *token)
{
    size_t i;
    if(!token||strlen(token)!=32)return false;
    for(i=0;i<32;i++)if(!strchr("0123456789abcdef",token[i]))return false;
    return true;
}
bool gp_feedback_group_active(const gp_feedback_group *g){return g&&g->token[0];}
static gp_feedback_result retire(gp_feedback_group *g,gp_feedback_owned *o,gp_feedback_feature feature)
{
    if(o->retired)return o->cleanup;
    o->retired=true;
    o->cleanup=o->session.opened?gp_feedback_session_finish(&o->session):GP_FEEDBACK_OK;
    if(o->handle.handle)g->provider.close(g->provider.context,feature,o->handle.handle);
    memset(&o->handle,0,sizeof o->handle);
    return o->cleanup;
}
gp_feedback_result gp_feedback_group_close(gp_feedback_group *g)
{
    unsigned i;gp_feedback_result result=GP_FEEDBACK_OK;
    if(!g)return GP_FEEDBACK_INVALID;
    if(!gp_feedback_group_active(g))return g->last_cleanup;
    for(i=0;i<GP_FEEDBACK_GROUP_SLOTS;i++){
        gp_feedback_result a=retire(g,&g->slots[i].rumble,GP_FEATURE_RUMBLE);
        gp_feedback_result b=retire(g,&g->slots[i].leds,GP_FEATURE_LEDS);
        if(a!=GP_FEEDBACK_OK||b!=GP_FEEDBACK_OK)result=GP_FEEDBACK_UNCERTAIN;
    }
    memset(g,0,sizeof *g);g->last_cleanup=result;return result;
}
static bool valid_device(const gp_device *d)
{
    return d&&(d->bus==3||d->bus==5)&&d->event[0]&&d->sysfs[0]&&
        memchr(d->event,0,sizeof d->event)&&memchr(d->sysfs,0,sizeof d->sysfs)&&
        memchr(d->physical,0,sizeof d->physical)&&memchr(d->unique,0,sizeof d->unique)&&memchr(d->name,0,sizeof d->name);
}
static bool overlap(const gp_device *a,const gp_device *b)
{
    const char *pa=strstr(a->sysfs,"/input/input"),*pb=strstr(b->sysfs,"/input/input");
    /* Different event interfaces of one HID parent can share LEDs and
     * motors. Do not assign them to two owners even if phys differs. */
    if(pa&&pb&&(size_t)(pa-a->sysfs)==(size_t)(pb-b->sysfs)&&
       !strncmp(a->sysfs,b->sysfs,(size_t)(pa-a->sysfs)))return true;
    return !strcmp(a->event,b->event)||!strcmp(a->sysfs,b->sysfs)||
        (a->physical[0]&&b->physical[0]&&!strcmp(a->physical,b->physical))||
        (a->unique[0]&&b->unique[0]&&!strcmp(a->unique,b->unique));
}
static gp_snapshot_result acquire(gp_feedback_group *g,gp_feedback_owned *o,const gp_device *d,gp_feedback_feature feature,int64_t now)
{
    gp_snapshot_result rc;gp_feedback_result result;
    o->requested=true;
    rc=g->provider.open(g->provider.context,d,feature,&o->handle);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    if(!o->handle.handle)return GP_SNAPSHOT_IO;
    result=gp_feedback_session_open(&o->session,&o->handle.io,&o->handle.caps,o->handle.led_mask,(uint64_t)now);
    if(result!=GP_FEEDBACK_OK)return result==GP_FEEDBACK_CHANGED?GP_SNAPSHOT_GONE:GP_SNAPSHOT_IO;
    if(feature==GP_FEATURE_RUMBLE?(!o->session.rumble_supported||o->session.leds_supported):(!o->session.leds_supported||o->session.rumble_supported))
        return GP_SNAPSHOT_UNSUPPORTED;
    return GP_SNAPSHOT_OK;
}
gp_snapshot_result gp_feedback_group_start(gp_feedback_group *g,const gp_feedback_provider *provider,
    const gp_feedback_selection selected[GP_FEEDBACK_GROUP_SLOTS],const char *token,bool confirmed,int64_t now)
{
    unsigned i,j,count=0;gp_snapshot_result rc=GP_SNAPSHOT_INVALID;
    if(!g||gp_feedback_group_active(g)||!provider||!provider->open||!provider->close||!selected||!confirmed||
       !token_valid(token)||now<0||now>INT64_MAX-GP_FEEDBACK_GROUP_LEASE_MS)return rc;
    for(i=0;i<GP_FEEDBACK_GROUP_SLOTS;i++){
        const gp_feedback_selection *s=&selected[i];
        if(!s->device){if(s->features)return rc;continue;}
        if(!valid_device(s->device)||!s->features||(s->features&~3u))return rc;
        for(j=0;j<i;j++)if(selected[j].device&&overlap(s->device,selected[j].device))return rc;
        ++count;
    }
    if(!count)return rc;
    memset(g,0,sizeof *g);g->provider=*provider;
    memcpy(g->token,token,sizeof g->token);g->last_ms=now;g->deadline=now+GP_FEEDBACK_GROUP_LEASE_MS;
    for(i=0;i<GP_FEEDBACK_GROUP_SLOTS;i++){
        const gp_feedback_selection *s=&selected[i];
        if(s->features&GP_FEATURE_RUMBLE){rc=acquire(g,&g->slots[i].rumble,s->device,GP_FEATURE_RUMBLE,now);if(rc!=GP_SNAPSHOT_OK)goto fail;}
        if(s->features&GP_FEATURE_LEDS){rc=acquire(g,&g->slots[i].leds,s->device,GP_FEATURE_LEDS,now);if(rc!=GP_SNAPSHOT_OK)goto fail;}
    }
    /* Recheck every owned handle after all opens, including both feature
     * handles of each pad. No writes or reopen of stale selections. */
    for(i=0;i<GP_FEEDBACK_GROUP_SLOTS;i++){
        gp_feedback_slot *s=&g->slots[i];
        if((s->rumble.requested&&gp_feedback_session_tick(&s->rumble.session,(uint64_t)now)!=GP_FEEDBACK_OK)||
           (s->leds.requested&&gp_feedback_session_tick(&s->leds.session,(uint64_t)now)!=GP_FEEDBACK_OK)){rc=GP_SNAPSHOT_GONE;goto fail;}
    }
    return GP_SNAPSHOT_OK;
fail:
    (void)gp_feedback_group_close(g);return rc;
}
static void fault(gp_feedback_group *g,gp_feedback_owned *o,gp_feedback_feature feature,gp_feedback_result result)
{
    o->result=result;
    if(result==GP_FEEDBACK_CHANGED||result==GP_FEEDBACK_UNCERTAIN)(void)retire(g,o,feature);
}
bool gp_feedback_group_tick(gp_feedback_group *g,int64_t now)
{
    unsigned i;
    if(!gp_feedback_group_active(g))return false;
    if(now<g->last_ms||now>=g->deadline){(void)gp_feedback_group_close(g);return false;}
    g->last_ms=now;
    for(i=0;i<GP_FEEDBACK_GROUP_SLOTS;i++){
        gp_feedback_slot *s=&g->slots[i];
        if(s->rumble.session.opened)fault(g,&s->rumble,GP_FEATURE_RUMBLE,gp_feedback_session_tick(&s->rumble.session,(uint64_t)now));
        if(s->leds.session.opened)fault(g,&s->leds,GP_FEATURE_LEDS,gp_feedback_session_tick(&s->leds.session,(uint64_t)now));
    }
    return true;
}
bool gp_feedback_group_access(gp_feedback_group *g,const char *token,int64_t now)
{
    if(!gp_feedback_group_active(g)||!token_valid(token)||strcmp(token,g->token))return false;
    if(!gp_feedback_group_tick(g,now))return false;
    if(now>INT64_MAX-GP_FEEDBACK_GROUP_LEASE_MS){(void)gp_feedback_group_close(g);return false;}
    g->deadline=now+GP_FEEDBACK_GROUP_LEASE_MS;return true;
}
static gp_feedback_owned *select_feature(gp_feedback_group *g,unsigned slot,gp_feedback_feature feature)
{
    if(!gp_feedback_group_active(g)||slot<1||slot>GP_FEEDBACK_GROUP_SLOTS)return NULL;
    return feature==GP_FEATURE_RUMBLE?&g->slots[slot-1].rumble:&g->slots[slot-1].leds;
}
gp_feedback_result gp_feedback_group_pulse(gp_feedback_group *g,unsigned slot,unsigned strong,unsigned weak,unsigned ms,bool confirmed)
{
    gp_feedback_owned *o=select_feature(g,slot,GP_FEATURE_RUMBLE);gp_feedback_result rc;
    if(!o)return GP_FEEDBACK_INVALID;
    if(!o->requested)return GP_FEEDBACK_UNSUPPORTED;
    if(o->retired)return GP_FEEDBACK_CHANGED;
    rc=gp_feedback_session_pulse(&o->session,strong,weak,ms,confirmed,(uint64_t)g->last_ms);
    fault(g,o,GP_FEATURE_RUMBLE,rc);return rc;
}
gp_feedback_result gp_feedback_group_player(gp_feedback_group *g,unsigned slot,unsigned player,bool confirmed)
{
    unsigned i;gp_feedback_owned *o=select_feature(g,slot,GP_FEATURE_LEDS);gp_feedback_result rc;
    if(!o||player>4)return GP_FEEDBACK_INVALID;
    if(!confirmed)return GP_FEEDBACK_CONFIRMATION_REQUIRED;
    if(!o->requested)return GP_FEEDBACK_UNSUPPORTED;
    if(o->retired)return GP_FEEDBACK_CHANGED;
    if(player)for(i=0;i<GP_FEEDBACK_GROUP_SLOTS;i++)if(i!=slot-1&&(g->slots[i].reserved_players&(1u<<(player-1))))return GP_FEEDBACK_BUSY;
    rc=gp_feedback_session_player(&o->session,player,true);
    if(rc==GP_FEEDBACK_OK){g->slots[slot-1].player=player;g->slots[slot-1].reserved_players=player?1u<<(player-1):0;}
    else if(rc==GP_FEEDBACK_UNCERTAIN&&player)g->slots[slot-1].reserved_players|=1u<<(player-1);
    fault(g,o,GP_FEATURE_LEDS,rc);return rc;
}
gp_feedback_result gp_feedback_group_remove(gp_feedback_group *g,unsigned slot)
{
    gp_feedback_slot *s;gp_feedback_result a,b;
    if(!gp_feedback_group_active(g)||slot<1||slot>GP_FEEDBACK_GROUP_SLOTS)return GP_FEEDBACK_INVALID;
    s=&g->slots[slot-1];
    a=retire(g,&s->rumble,GP_FEATURE_RUMBLE);b=retire(g,&s->leds,GP_FEATURE_LEDS);
    if(b==GP_FEEDBACK_OK)s->player=s->reserved_players=0;
    return a==GP_FEEDBACK_OK&&b==GP_FEEDBACK_OK?GP_FEEDBACK_OK:GP_FEEDBACK_UNCERTAIN;
}

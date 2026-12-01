#include "gamepad/capture.h"
#include <inttypes.h>
#include <string.h>

static void increment(uint32_t *value,gp_capture_player *p)
{
    if(*value==UINT32_MAX)p->saturated=true;
    else ++*value;
}
static void notify(void *context,unsigned player,gp_player_status status,const gp_snapshot *state)
{
    gp_capture *c=context;
    gp_capture_player *p=&c->players[player];
    bool changed=false;
    size_t i;
    if(status!=GP_PLAYER_READY||!state){
        if(status==GP_PLAYER_INPUT_LOST)increment(&p->lost,p);
        p->status=status;
        memset(&p->state,0,sizeof p->state);
        return;
    }
    /* A resync is a new baseline, never a reconstructed transition. */
    if(p->status==GP_PLAYER_READY){
        increment(&p->frames,p);
        for(i=0;i<state->button_count;i++){
            if(p->state.buttons[i].pressed!=state->buttons[i].pressed){
                increment(&p->button_transitions,p);
                increment(state->buttons[i].pressed?&p->presses[i]:&p->releases[i],p);
                changed=true;
            }
        }
        for(i=0;i<state->axis_count;i++)
            if(p->state.axes[i].value!=state->axes[i].value)changed=true;
        if(changed)increment(&p->changed_frames,p);
    }
    p->state=*state;p->status=GP_PLAYER_READY;
}

gp_snapshot_result gp_capture_begin(gp_capture *c,gp_multiplayer *m,
    const gp_device *const selected[GP_PLAYER_COUNT])
{
    unsigned i,count=0;
    gp_snapshot_result rc=GP_SNAPSHOT_INVALID;
    if(!c||!m||!selected||c->manager)return GP_SNAPSHOT_INVALID;
    for(i=0;i<GP_PLAYER_COUNT;i++){
        if(gp_multiplayer_status(m,i)!=GP_PLAYER_EMPTY)return GP_SNAPSHOT_INVALID;
        if(selected[i])++count;
    }
    if(!count)return GP_SNAPSHOT_INVALID;
    memset(c,0,sizeof *c);c->manager=m;
    for(i=0;i<GP_PLAYER_COUNT;i++){
        if(!selected[i])continue;
        rc=gp_multiplayer_assign(m,i,selected[i]);
        if(rc!=GP_SNAPSHOT_OK)goto fail;
        if(!gp_multiplayer_snapshot(m,i,&c->players[i].state)){rc=GP_SNAPSHOT_IO;goto fail;}
        c->players[i].button_count=c->players[i].state.button_count;
        for(size_t j=0;j<c->players[i].button_count;j++)
            c->players[i].button_codes[j]=c->players[i].state.buttons[j].code;
        c->players[i].status=GP_PLAYER_READY;
    }
    return GP_SNAPSHOT_OK;
fail:
    gp_capture_end(c);return rc;
}
void gp_capture_pump(gp_capture *c)
{
    if(c&&c->manager)gp_multiplayer_pump(c->manager,notify,c);
}
void gp_capture_pump_ready(gp_capture *c,unsigned mask)
{
    if(c&&c->manager)gp_multiplayer_pump_ready(c->manager,mask,notify,c);
}
bool gp_capture_reconcile(gp_capture *c,const gp_device *devices,size_t count)
{
    return c&&c->manager&&gp_multiplayer_reconcile(c->manager,devices,count,notify,c);
}
void gp_capture_suspend(gp_capture *c)
{
    if(c&&c->manager)gp_multiplayer_suspend(c->manager,notify,c);
}
void gp_capture_end(gp_capture *c)
{
    unsigned i;
    if(!c)return;
    if(c->manager)for(i=0;i<GP_PLAYER_COUNT;i++)gp_multiplayer_release(c->manager,i);
    memset(c,0,sizeof *c);
}
static bool compact_state(FILE *out,const gp_snapshot *s)
{
    size_t i;
    if(s->button_count>GP_MAX_BUTTONS||s->axis_count>GP_MAX_AXES)return false;
    fputs("{\"buttons\":[",out);
    for(i=0;i<s->button_count;i++)fprintf(out,"%s[%u,%u]",i?",":"",(unsigned)s->buttons[i].code,s->buttons[i].pressed?1u:0u);
    fputs("],\"axes\":[",out);
    for(i=0;i<s->axis_count;i++){
        const gp_axis *a=&s->axes[i];
        fprintf(out,"%s[%u,%" PRId32 ",%" PRId32 ",%" PRId32 ",%" PRId32 "]",i?",":"",(unsigned)a->code,a->value,a->minimum,a->maximum,a->flat);
    }
    fputs("]}",out);return !ferror(out);
}
static bool capture_json(FILE *out,const gp_capture *c,bool compact)
{
    unsigned i;
    bool first=true;
    if(!out||!c||!c->manager)return false;
    fputs(compact?"{\"returnValue\":true,\"encoding\":\"compact-v1\",\"players\":[":"{\"returnValue\":true,\"players\":[",out);
    for(i=0;i<GP_PLAYER_COUNT;i++){
        const gp_capture_player *p=&c->players[i];
        if(p->status==GP_PLAYER_EMPTY)continue;
        fprintf(out,"%s{\"slot\":%u,\"status\":\"%s\",\"frames\":%lu,\"changedFrames\":%lu,\"buttonTransitions\":%lu,\"lost\":%lu,\"saturated\":%s,\"state\":",
            first?"":",",i+1,p->status==GP_PLAYER_READY?"ready":p->status==GP_PLAYER_INPUT_LOST?"lost":"disconnected",
            (unsigned long)p->frames,(unsigned long)p->changed_frames,(unsigned long)p->button_transitions,
            (unsigned long)p->lost,p->saturated?"true":"false");
        first=false;
        if(p->status==GP_PLAYER_READY){if(!(compact?compact_state(out,&p->state):gp_snapshot_json(out,&p->state)))return false;}
        else fputs("null",out);
        if(p->button_count>GP_MAX_BUTTONS)return false;
        fputs(",\"buttonEdges\":[",out);
        for(size_t j=0;j<p->button_count;j++)
            fprintf(out,"%s[%u,%" PRIu32 ",%" PRIu32 "]",j?",":"",(unsigned)p->button_codes[j],p->presses[j],p->releases[j]);
        fputs("]",out);
        fputs("}",out);
    }
    fputs("]}\n",out);return !ferror(out);
}
bool gp_capture_json(FILE *out,const gp_capture *c){return capture_json(out,c,false);}
bool gp_capture_json_compact(FILE *out,const gp_capture *c){return capture_json(out,c,true);}

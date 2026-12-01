#include "broker_feedback.h"
#include "capture_session.h"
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

bool gp_broker_feedback_active(const gp_broker_feedback *b){return b&&b->token[0];}
void gp_broker_feedback_close(gp_broker_feedback *b)
{
    unsigned i;
    if(!b)return;
    for(i=0;i<GP_FEEDBACK_FIXTURES;i++)
        if(b->sessions[i].opened)(void)gp_feedback_session_finish(&b->sessions[i]);
    memset(b,0,sizeof *b);
}
bool gp_broker_feedback_tick(gp_broker_feedback *b,int64_t now)
{
    unsigned i;
    if(!gp_broker_feedback_active(b))return false;
    if(now<b->last_ms||now>=b->deadline){gp_broker_feedback_close(b);return false;}
    b->last_ms=now;
    for(i=0;i<GP_FEEDBACK_FIXTURES;i++)
        if(b->sessions[i].opened&&gp_feedback_session_tick(&b->sessions[i],(uint64_t)now)!=GP_FEEDBACK_OK){
            gp_broker_feedback_close(b);return false;
        }
    return true;
}
bool gp_broker_feedback_start(gp_broker_feedback *b,const char *token,int64_t now)
{
    unsigned i;
    if(!b||gp_broker_feedback_active(b)||!gp_capture_token_valid(token)||now<0||now>INT64_MAX-GP_FEEDBACK_LEASE_MS)return false;
    memset(b,0,sizeof *b);
    memcpy(b->token,token,sizeof b->token);b->last_ms=now;b->deadline=now+GP_FEEDBACK_LEASE_MS;
    for(i=0;i<GP_FEEDBACK_FIXTURES;i++){
        gp_feedback_fixture *f=&b->fixtures[i];
        gp_feedback caps={i<3?GP_RUMBLE_SUPPORTED:GP_RUMBLE_NOT_REPORTED,i<3?16:0};
        gp_feedback_session_io io={f,check,pulse,stop,read_leds,set_leds};
        f->connected=true;
        if(gp_feedback_session_open(&b->sessions[i],&io,&caps,i<2?15:0,(uint64_t)now)!=GP_FEEDBACK_OK){
            gp_broker_feedback_close(b);return false;
        }
    }
    return true;
}
bool gp_broker_feedback_access(gp_broker_feedback *b,const char *token,int64_t now)
{
    if(!gp_broker_feedback_active(b)||!gp_capture_token_valid(token)||strcmp(token,b->token))return false;
    if(!gp_broker_feedback_tick(b,now))return false;
    if(now>INT64_MAX-GP_FEEDBACK_LEASE_MS){gp_broker_feedback_close(b);return false;}
    b->deadline=now+GP_FEEDBACK_LEASE_MS;return true;
}
static bool selected(gp_broker_feedback *b,unsigned slot)
{return gp_broker_feedback_active(b)&&slot>=1&&slot<=GP_FEEDBACK_FIXTURES&&b->sessions[slot-1].opened;}
gp_feedback_result gp_broker_feedback_pulse(gp_broker_feedback *b,unsigned slot,unsigned strong,unsigned weak,unsigned duration,bool confirmed,int64_t now)
{
    if(!selected(b,slot)||now<0||now!=b->last_ms)return GP_FEEDBACK_INVALID;
    return gp_feedback_session_pulse(&b->sessions[slot-1],strong,weak,duration,confirmed,(uint64_t)now);
}
gp_feedback_result gp_broker_feedback_player(gp_broker_feedback *b,unsigned slot,unsigned player,bool confirmed)
{
    unsigned i;
    if(!selected(b,slot)||player>4)return GP_FEEDBACK_INVALID;
    if(!confirmed)return GP_FEEDBACK_CONFIRMATION_REQUIRED;
    if(player)for(i=0;i<2;i++)
        if(i!=slot-1&&b->fixtures[i].connected&&b->fixtures[i].leds==(1u<<(player-1)))return GP_FEEDBACK_BUSY;
    return gp_feedback_session_player(&b->sessions[slot-1],player,true);
}
gp_feedback_result gp_broker_feedback_disconnect(gp_broker_feedback *b,unsigned slot)
{
    if(!selected(b,slot))return GP_FEEDBACK_INVALID;
    b->fixtures[slot-1].connected=false;
    (void)gp_feedback_session_finish(&b->sessions[slot-1]);
    /* Model removal, not a write on the disconnected handle. */
    memset(&b->fixtures[slot-1],0,sizeof b->fixtures[slot-1]);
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

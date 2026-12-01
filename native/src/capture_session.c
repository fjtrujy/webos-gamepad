#include "capture_session.h"
#include <string.h>
bool gp_capture_token_valid(const char *s)
{
    size_t i;
    if(!s||strlen(s)!=GP_CAPTURE_TOKEN_SIZE-1)return false;
    for(i=0;i<GP_CAPTURE_TOKEN_SIZE-1;i++)
        if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return true;
}
void gp_capture_session_close(gp_capture_session *s)
{
    if(!s)return;
    gp_capture_end(&s->capture);
    memset(s,0,sizeof *s);
}
gp_snapshot_result gp_capture_session_begin(gp_capture_session *s,gp_multiplayer *m,
    const gp_device *const selected[GP_PLAYER_COUNT],const char *token,int64_t now)
{
    gp_snapshot_result rc;
    if(!s||s->capture.manager||!gp_capture_token_valid(token)||now<0||now>INT64_MAX-GP_CAPTURE_LEASE_MS)return GP_SNAPSHOT_INVALID;
    rc=gp_capture_begin(&s->capture,m,selected);
    if(rc!=GP_SNAPSHOT_OK)return rc;
    memcpy(s->token,token,sizeof s->token);
    s->last_ms=now;s->deadline=now+GP_CAPTURE_LEASE_MS;return GP_SNAPSHOT_OK;
}
bool gp_capture_session_tick_ready(gp_capture_session *s,int64_t now,unsigned mask)
{
    unsigned i,lost=0;
    if(!s||!s->capture.manager)return false;
    if(now<s->last_ms||now>=s->deadline){gp_capture_session_close(s);return false;}
    if(s->recovery_due&&now>=s->recovery_due)
        for(i=0;i<GP_PLAYER_COUNT;i++)if(s->capture.players[i].status==GP_PLAYER_INPUT_LOST)mask|=1u<<i;
    s->last_ms=now;gp_capture_pump_ready(&s->capture,mask);
    for(i=0;i<GP_PLAYER_COUNT;i++)if(s->capture.players[i].status==GP_PLAYER_INPUT_LOST)lost|=1u<<i;
    if(!lost)s->recovery_due=0;
    else if(!s->recovery_due||now>=s->recovery_due)
        s->recovery_due=s->deadline-now<GP_CAPTURE_RECOVERY_MS?s->deadline:now+GP_CAPTURE_RECOVERY_MS;
    return true;
}
int64_t gp_capture_session_next_wake(const gp_capture_session *s)
{return s->recovery_due&&s->recovery_due<s->deadline?s->recovery_due:s->deadline;}
bool gp_capture_session_tick(gp_capture_session *s,int64_t now)
{return gp_capture_session_tick_ready(s,now,15u);}
static bool session_read(gp_capture_session *s,const char *token,int64_t now,FILE *out,bool compact)
{
    if(!s||!s->capture.manager||!gp_capture_token_valid(token)||strcmp(s->token,token)||!out)return false;
    if(!gp_capture_session_tick(s,now))return false;
    if(now>INT64_MAX-GP_CAPTURE_LEASE_MS){gp_capture_session_close(s);return false;}
    if(!(compact?gp_capture_json_compact(out,&s->capture):gp_capture_json(out,&s->capture))){gp_capture_session_close(s);return false;}
    s->deadline=now+GP_CAPTURE_LEASE_MS;return true;
}
bool gp_capture_session_read(gp_capture_session *s,const char *token,int64_t now,FILE *out){return session_read(s,token,now,out,false);}
bool gp_capture_session_read_compact(gp_capture_session *s,const char *token,int64_t now,FILE *out){return session_read(s,token,now,out,true);}
bool gp_capture_session_stop(gp_capture_session *s,const char *token)
{
    if(!s||!s->capture.manager||!gp_capture_token_valid(token)||strcmp(s->token,token))return false;
    gp_capture_session_close(s);return true;
}

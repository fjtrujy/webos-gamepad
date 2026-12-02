#include "ds3_bt_session.h"
#include <string.h>

static bool token_valid(const char *token)
{
    size_t i;
    if(!token||strlen(token)!=32)return false;
    for(i=0;i<32;i++)if(!((token[i]>='a'&&token[i]<='f')||(token[i]>='0'&&token[i]<='9')))return false;
    return true;
}
static bool access(const gp_ds3_bt_session *s,const char *token)
{return s&&s->armed&&token_valid(token)&&token_valid(s->token)&&!strcmp(s->token,token);}

bool gp_ds3_bt_session_arm(gp_ds3_bt_session *s,const gp_ds3_bt_candidate *c)
{
    if(!s||s->armed||s->recovery.stage!=GP_DS3_BT_IDLE||!c||
       (c->driver!=GP_DS3_BT_UNBOUND&&c->driver!=GP_DS3_BT_GENERIC)||!gp_ds3_bt_same(c,c))return false;
    s->pinned=*c;s->armed=true;return true;
}
bool gp_ds3_bt_session_available(const gp_ds3_bt_session *s,const gp_ds3_bt_candidate *c,size_t count)
{
    gp_ds3_bt_candidate found;
    return s&&s->armed&&s->recovery.stage==GP_DS3_BT_IDLE&&
        gp_ds3_bt_select(c,count,&s->pinned.physical,s->pinned.driver==GP_DS3_BT_UNBOUND,&found)&&
        found.driver==s->pinned.driver&&gp_ds3_bt_same(&s->pinned,&found);
}
bool gp_ds3_bt_session_prepare(gp_ds3_bt_session *s,const gp_ds3_bt_io *io,const char *address,const char *instance,const char *nonce)
{
    gp_bt_address selected;
    if(!s||!s->armed||s->recovery.stage!=GP_DS3_BT_IDLE||!instance||strcmp(s->pinned.instance,instance)||
       !gp_ds3_bt_address_parse(address,&selected)||memcmp(selected.bytes,s->pinned.physical.bytes,6)||!token_valid(nonce))return false;
    if(gp_ds3_bt_prepare(&s->recovery,io,&selected)!=GP_DS3_BT_PREPARED||
       s->pinned.driver!=s->recovery.selected.driver||!gp_ds3_bt_same(&s->pinned,&s->recovery.selected)){
        s->recovery.stage=GP_DS3_BT_CHANGED;return false;
    }
    strcpy(s->token,nonce);return true;
}
bool gp_ds3_bt_session_confirm(gp_ds3_bt_session *s,const gp_ds3_bt_io *io,const char *token,bool confirmed,bool scope)
{
    if(!access(s,token)||s->recovery.stage!=GP_DS3_BT_PREPARED)return false;
    (void)gp_ds3_bt_confirm(&s->recovery,io,confirmed,scope);return true;
}
bool gp_ds3_bt_session_verify(gp_ds3_bt_session *s,const gp_ds3_bt_io *io,const char *token)
{
    if(!access(s,token)||s->recovery.stage!=GP_DS3_BT_AWAIT_INPUT)return false;
    (void)gp_ds3_bt_verify(&s->recovery,io);return true;
}
void gp_ds3_bt_session_invalidate(gp_ds3_bt_session *s)
{
    if(s&&s->armed&&(s->recovery.stage==GP_DS3_BT_IDLE||s->recovery.stage==GP_DS3_BT_PREPARED||s->recovery.stage==GP_DS3_BT_AWAIT_INPUT))s->recovery.stage=GP_DS3_BT_CANCELLED;
}
bool gp_ds3_bt_session_cancel(gp_ds3_bt_session *s,const char *token)
{
    if(!access(s,token)||(s->recovery.stage!=GP_DS3_BT_PREPARED&&s->recovery.stage!=GP_DS3_BT_AWAIT_INPUT))return false;
    gp_ds3_bt_session_invalidate(s);return true;
}
bool gp_ds3_bt_session_json(const gp_ds3_bt_session *s,FILE *out)
{
    static const char *const phases[]={"idle","prepared","cancelled","changed","attempt-denied","bind-uncertain","activation-uncertain","await-input","input-unverified","ready"};
    const gp_ds3_bt_recovery *r;
    if(!s||!out||!s->armed||!token_valid(s->token))return false;
    r=&s->recovery;
    if(r->stage<=GP_DS3_BT_IDLE||r->stage>GP_DS3_BT_READY)return false;
    fprintf(out,"{\"returnValue\":true,\"phase\":\"%s\",\"token\":\"%s\",\"bindAttempted\":%s,\"activationAttempted\":%s,\"physicalVerified\":%s%s}\n",
        phases[r->stage],s->token,r->bind_attempted?"true":"false",r->activation_attempted?"true":"false",r->stage==GP_DS3_BT_READY?"true":"false",
        r->activation_only?",\"activationOnly\":true":"");
    return !ferror(out);
}

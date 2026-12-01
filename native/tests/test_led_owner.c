#include "led_owner.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {bool live,fail,interfere,disconnect;uint8_t mask;unsigned writes;} fixture;
static bool check(void *p){return ((fixture *)p)->live;}
static bool read_led(void *p,unsigned i,bool *on){fixture *f=p;CHECK(i<4);*on=(f->mask&(1u<<i))!=0;return true;}
static bool write_led(void *p,unsigned i,bool on){
    fixture *f=p;CHECK(i<4);++f->writes;
    if(on)f->mask|=(uint8_t)(1u<<i);else f->mask&=(uint8_t)~(1u<<i);
    if(f->interfere)f->mask^=(uint8_t)(1u<<((i+1)%4));
    if(f->disconnect)f->live=false;
    return !f->fail;
}
static bool open_owner(gp_led_owner *o,fixture *f,unsigned verified){
    gp_led_io io={f,check,read_led,write_led};memset(o,0,sizeof *o);return gp_led_owner_open(o,&io,(uint8_t)verified);
}
int main(void)
{
    fixture f[4]={0};gp_led_owner o[4]={0};gp_feedback_session s[4]={0};gp_feedback caps={GP_RUMBLE_UNKNOWN,-1};unsigned i;
    for(i=0;i<4;i++){
        f[i].live=true;f[i].mask=15;
        CHECK(!open_owner(&o[i],&f[i],7));CHECK(open_owner(&o[i],&f[i],15));
        {gp_feedback_session_io io={&o[i],gp_led_owner_check,NULL,NULL,gp_led_owner_read,gp_led_owner_set};
         CHECK(gp_feedback_session_open(&s[i],&io,&caps,15,0)==GP_FEEDBACK_OK);}
        CHECK(gp_feedback_session_player(&s[i],i+1,false)==GP_FEEDBACK_CONFIRMATION_REQUIRED&&!f[i].writes);
        CHECK(gp_feedback_session_player(&s[i],i+1,true)==GP_FEEDBACK_OK&&f[i].mask==(1u<<i)&&f[i].writes==3);
        CHECK(gp_feedback_session_player(&s[i],i+1,true)==GP_FEEDBACK_OK&&f[i].writes==3);
        CHECK(gp_feedback_session_pulse(&s[i],10,10,100,true,0)==GP_FEEDBACK_UNSUPPORTED);
    }
    for(i=0;i<4;i++)CHECK(gp_feedback_session_finish(&s[i])==GP_FEEDBACK_OK&&f[i].mask==15&&f[i].writes==6);
    for(i=0;i<4;i++){
        fixture t={.live=true,.mask=15};gp_led_owner owner;uint8_t mask;
        CHECK(open_owner(&owner,&t,15));
        if(i==0)t.mask=7;
        if(i==1)t.fail=true;
        if(i==2)t.interfere=true;
        if(i==3)t.disconnect=true;
        CHECK(!gp_led_owner_set(&owner,1));
        CHECK(t.writes==(i==0?0u:1u));
        CHECK(!gp_led_owner_set(&owner,15));
        CHECK(t.writes==(i==0?0u:1u));
        if(i==3){t.live=true;CHECK(!gp_led_owner_read(&owner,&mask));}
    }
    puts("LED ownership: independent channels, conditional restoration, partial writes and interference verified");return 0;
}

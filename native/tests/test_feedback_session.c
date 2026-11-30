#include "gamepad/feedback_session.h"
#include <stdlib.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
typedef struct {bool live,fail_start,fail_stop,fail_led;unsigned starts,stops,writes;uint8_t leds;uint16_t strong,weak;unsigned duration;} fixture;
static bool check(void *p){return ((fixture *)p)->live;}
static bool start(void *p,uint16_t strong,uint16_t weak,unsigned duration){fixture *f=p;++f->starts;f->strong=strong;f->weak=weak;f->duration=duration;return !f->fail_start;}
static bool stop(void *p){fixture *f=p;++f->stops;return !f->fail_stop;}
static bool read_leds(void *p,uint8_t *mask){*mask=((fixture *)p)->leds;return true;}
static bool set_leds(void *p,uint8_t mask){fixture *f=p;++f->writes;f->leds=mask;return !f->fail_led;}
static gp_feedback_session_io io(fixture *f){return (gp_feedback_session_io){f,check,start,stop,read_leds,set_leds};}
int main(void)
{
    fixture f[4]={0};gp_feedback_session s[4]={0};gp_feedback caps={GP_RUMBLE_SUPPORTED,16};unsigned i;
    for(i=0;i<4;i++){
        gp_feedback_session_io a=io(&f[i]);f[i].live=true;f[i].leds=0x0f;
        CHECK(gp_feedback_session_open(&s[i],&a,&caps,0x0f,100)==GP_FEEDBACK_OK);
        CHECK(gp_feedback_session_pulse(&s[i],50,100,250,false,100)==GP_FEEDBACK_CONFIRMATION_REQUIRED);
        CHECK(gp_feedback_session_pulse(&s[i],101,0,250,true,100)==GP_FEEDBACK_INVALID);
        CHECK(gp_feedback_session_pulse(&s[i],50,0,2001,true,100)==GP_FEEDBACK_INVALID);
        CHECK(gp_feedback_session_pulse(&s[i],0,0,250,true,100)==GP_FEEDBACK_INVALID);
        CHECK(gp_feedback_session_player(&s[i],i+1,false)==GP_FEEDBACK_CONFIRMATION_REQUIRED);
        CHECK(!f[i].starts&&!f[i].writes);
        CHECK(gp_feedback_session_player(&s[i],i+1,true)==GP_FEEDBACK_OK);
        CHECK(f[i].leds==(1u<<i));
        CHECK(gp_feedback_session_pulse(&s[i],50,100,250,true,100)==GP_FEEDBACK_OK);
        CHECK(f[i].strong==32768&&f[i].weak==65535&&f[i].duration==250);
        CHECK(gp_feedback_session_pulse(&s[i],10,0,100,true,101)==GP_FEEDBACK_BUSY);
        CHECK(gp_feedback_session_tick(&s[i],349)==GP_FEEDBACK_OK&&!f[i].stops);
        CHECK(gp_feedback_session_tick(&s[i],350)==GP_FEEDBACK_OK&&f[i].stops==1);
    }
    for(i=0;i<4;i++){CHECK(gp_feedback_session_finish(&s[i])==GP_FEEDBACK_OK);CHECK(f[i].leds==15&&f[i].writes==2&&f[i].stops==1);}
    {gp_feedback_session_io a=io(&f[0]);gp_feedback unknown={GP_RUMBLE_UNKNOWN,-1};
     CHECK(gp_feedback_session_open(&s[0],&a,&unknown,3,100)==GP_FEEDBACK_OK);
     CHECK(gp_feedback_session_pulse(&s[0],10,0,100,true,100)==GP_FEEDBACK_UNSUPPORTED);
     CHECK(gp_feedback_session_player(&s[0],1,true)==GP_FEEDBACK_UNSUPPORTED);
     CHECK(gp_feedback_session_finish(&s[0])==GP_FEEDBACK_OK);}
    {gp_feedback_session_io a=io(&f[0]);unsigned starts=f[0].starts,stops=f[0].stops;
     CHECK(gp_feedback_session_open(&s[0],&a,&caps,15,100)==GP_FEEDBACK_OK);
     f[0].fail_start=true;
     CHECK(gp_feedback_session_pulse(&s[0],10,0,100,true,100)==GP_FEEDBACK_UNCERTAIN);
     CHECK(gp_feedback_session_pulse(&s[0],10,0,100,true,100)==GP_FEEDBACK_UNCERTAIN&&f[0].starts==starts+1);
     CHECK(gp_feedback_session_finish(&s[0])==GP_FEEDBACK_UNCERTAIN&&f[0].stops==stops+1);f[0].fail_start=false;}
    {gp_feedback_session_io a=io(&f[0]);unsigned writes=f[0].writes;
     CHECK(gp_feedback_session_open(&s[0],&a,&caps,15,100)==GP_FEEDBACK_OK);
     CHECK(gp_feedback_session_player(&s[0],1,true)==GP_FEEDBACK_OK);
     f[0].leds=4; /* another owner changed the LEDs */
     CHECK(gp_feedback_session_finish(&s[0])==GP_FEEDBACK_UNCERTAIN&&f[0].leds==4&&f[0].writes==writes+1);}
    {gp_feedback_session_io a=io(&f[0]);unsigned stops=f[0].stops,writes=f[0].writes;
     CHECK(gp_feedback_session_open(&s[0],&a,&caps,15,100)==GP_FEEDBACK_OK);
     CHECK(gp_feedback_session_pulse(&s[0],10,0,100,true,100)==GP_FEEDBACK_OK);
     CHECK(gp_feedback_session_player(&s[0],2,true)==GP_FEEDBACK_OK);
     f[0].live=false;
     CHECK(gp_feedback_session_tick(&s[0],110)==GP_FEEDBACK_CHANGED);
     f[0].live=true; /* even an apparently valid replacement cannot receive cleanup */
     CHECK(gp_feedback_session_finish(&s[0])==GP_FEEDBACK_CHANGED&&f[0].stops==stops&&f[0].writes==writes+1);}
    {gp_feedback_session_io a=io(&f[0]);unsigned stops=f[0].stops;
     CHECK(gp_feedback_session_open(&s[0],&a,&caps,15,100)==GP_FEEDBACK_OK);
     CHECK(gp_feedback_session_pulse(&s[0],10,0,100,true,100)==GP_FEEDBACK_OK);
     f[0].fail_stop=true;CHECK(gp_feedback_session_tick(&s[0],200)==GP_FEEDBACK_UNCERTAIN);
     CHECK(gp_feedback_session_finish(&s[0])==GP_FEEDBACK_UNCERTAIN&&f[0].stops==stops+1);}
    puts("Feedback session: independent motors, LEDs, consent, expiry, ownership and uncertain cleanup passed");return 0;
}

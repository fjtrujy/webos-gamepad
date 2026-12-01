#include "linux_ff_internal.h"
#include <linux/input.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {
    bool live,advertised,fail_upload,short_send,fail_erase,disconnect_upload;
    int capacity,id;
    unsigned uploads,plays,stops,erases;
    struct ff_effect effect;
} fixture;
static bool check(void *p){return ((fixture *)p)->live;}
static int control(void *p,unsigned long request,void *arg)
{
    fixture *f=p;
    if(request==EVIOCGBIT(0,(EV_CNT+7)/8)){
        unsigned char *b=arg;b[EV_FF/8]|=1u<<(EV_FF%8);return 0;
    }
    if(request==EVIOCGBIT(EV_FF,(FF_CNT+7)/8)){
        unsigned char *b=arg;if(f->advertised)b[FF_RUMBLE/8]|=1u<<(FF_RUMBLE%8);return 0;
    }
    if(request==EVIOCGEFFECTS){*(int *)arg=f->capacity;return 0;}
    CHECK(request==EVIOCSFF);++f->uploads;
    f->effect=*(struct ff_effect *)arg;
    CHECK(f->effect.id==-1&&f->effect.type==FF_RUMBLE&&f->effect.replay.delay==0);
    if(f->fail_upload)return -1;
    ((struct ff_effect *)arg)->id=(int16_t)f->id;
    if(f->disconnect_upload)f->live=false;
    return 0;
}
static ssize_t send_event(void *p,const void *data,size_t size)
{
    fixture *f=p;const struct input_event *e=data;
    CHECK(size==sizeof *e&&e->type==EV_FF&&e->code==f->id&&e->code<FF_GAIN);
    CHECK(e->value==0||e->value==1);
    if(e->value)++f->plays;else ++f->stops;
    return f->short_send?(ssize_t)size-1:(ssize_t)size;
}
static int erase(void *p,int id){fixture *f=p;CHECK(id==f->id);++f->erases;return f->fail_erase?-1:0;}
static bool open_owner(gp_ff_owner *o,fixture *f)
{
    gp_ff_io io={f,check,control,send_event,erase};gp_feedback caps;
    memset(o,0,sizeof *o);return gp_ff_owner_open(o,&io,&caps);
}
int main(void)
{
    fixture f[4]={0};gp_ff_owner o[4]={0};gp_feedback_session s[4]={0};gp_feedback caps={GP_RUMBLE_SUPPORTED,16};unsigned i;
    for(i=0;i<4;i++){
        f[i].live=f[i].advertised=true;f[i].capacity=16;f[i].id=(int)i+3;
        CHECK(open_owner(&o[i],&f[i]));
        {gp_feedback_session_io io={&o[i],gp_ff_owner_check,gp_ff_owner_start,gp_ff_owner_stop,NULL,NULL};
         CHECK(gp_feedback_session_open(&s[i],&io,&caps,0,100)==GP_FEEDBACK_OK);}
        CHECK(gp_feedback_session_pulse(&s[i],50,100,250,false,100)==GP_FEEDBACK_CONFIRMATION_REQUIRED);
        CHECK(!f[i].uploads);
        CHECK(gp_feedback_session_pulse(&s[i],50,100,250,true,100)==GP_FEEDBACK_OK);
        CHECK(f[i].uploads==1&&f[i].plays==1&&f[i].effect.replay.length==250);
        CHECK(f[i].effect.u.rumble.strong_magnitude==32768&&f[i].effect.u.rumble.weak_magnitude==65535);
        CHECK(!gp_ff_owner_start(&o[i],1,1,100));
        CHECK(gp_feedback_session_tick(&s[i],350)==GP_FEEDBACK_OK);
        CHECK(f[i].stops==1&&f[i].erases==1&&o[i].effect==-1);
        CHECK(gp_feedback_session_finish(&s[i])==GP_FEEDBACK_OK&&f[i].erases==1);
    }
    for(i=0;i<7;i++){
        fixture t={.live=true,.advertised=true,.capacity=16,.id=3};
        gp_ff_owner owner;
        if(i==0)t.fail_upload=true;
        if(i==1)t.id=FF_GAIN;
        if(i==2)t.id=16;
        if(i==3)t.disconnect_upload=true;
        if(i==4)t.short_send=true;
        if(i==5)t.advertised=false;
        if(i==6)t.capacity=FF_GAIN+1;
        if(i>=5){CHECK(!open_owner(&owner,&t));CHECK(!t.uploads);continue;}
        CHECK(open_owner(&owner,&t));
        CHECK(!gp_ff_owner_start(&owner,1,2,100));
        CHECK(!gp_ff_owner_start(&owner,1,2,100)&&t.uploads==1);
        if(i==3)t.live=true; /* replacement never receives cleanup */
        CHECK(!gp_ff_owner_stop(&owner));
        CHECK(!gp_ff_owner_stop(&owner));
        CHECK(t.erases==(i==4?1u:0u)&&t.stops==(i==4?1u:0u));
    }
    {fixture t={.live=true,.advertised=true,.capacity=16,.id=2,.fail_erase=true};gp_ff_owner owner;
     CHECK(open_owner(&owner,&t));CHECK(gp_ff_owner_start(&owner,1,2,100));
     CHECK(!gp_ff_owner_stop(&owner));CHECK(!gp_ff_owner_stop(&owner)&&t.erases==1&&t.stops==1);}
    puts("Linux FF: exact kernel rumble ABI, independent effect IDs, bounded duration, no retry and cleanup verified");
    return 0;
}

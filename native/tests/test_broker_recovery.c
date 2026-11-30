#include "broker_recovery.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
typedef struct {
    int64_t now;
    unsigned inspections,observations,transfers;
    bool attempted,active,loss,changed,fail,uncertain;
} fixture;
static const gp_device device={.bus=3,.vendor=0x045e,.product=0x028e,.version=0x0110,
    .name="Controller",.event="event6",.sysfs="/devices/test/input/input9"};
static const char instance[]="00000000-0000-0000-0000-000000000001:3:7:1:99";
static gp_snapshot_result inspect(void *ctx,const gp_device *d,gp_xinput_session_info *info)
{
    fixture *f=ctx;(void)d;++f->inspections;
    if(f->fail)return GP_SNAPSHOT_GONE;
    memset(info,0,sizeof *info);
    strcpy(info->instance,f->changed?"replacement":instance);info->attempted=f->attempted;
    return GP_SNAPSHOT_OK;
}
static gp_snapshot_result observe(void *ctx,const gp_device *d,gp_observation *o)
{
    fixture *f=ctx;gp_snapshot s={0};(void)d;++f->observations;
    CHECK(gp_snapshot_add_button(&s,304,f->active));
    CHECK(gp_snapshot_add_axis(&s,0,0,-32768,32767,0));
    CHECK(gp_observation_init(o,&s));o->lost=f->loss;
    if(f->active)o->frames=o->changed_frames=o->button_transitions=1;
    return GP_SNAPSHOT_OK;
}
static gp_snapshot_result activate(void *ctx,const gp_device *d,const char *token,gp_xinput_init_result *r)
{
    fixture *f=ctx;(void)d;CHECK(!strcmp(token,instance));CHECK(!f->attempted);
    f->attempted=true;++f->transfers;*r=f->uncertain?GP_XINPUT_INIT_UNCERTAIN:GP_XINPUT_INIT_OK;
    return GP_SNAPSHOT_OK;
}
static int64_t clock_ms(void *ctx){return ((fixture *)ctx)->now;}
static void prepare(fixture *f,gp_broker_consent *s,gp_broker_recovery_io *io)
{
    gp_observation o;gp_xinput_session_info info;
    memset(f,0,sizeof *f);f->now=1000;
    CHECK(gp_broker_recovery_inspect(s,io,&device,&info)==GP_SNAPSHOT_OK);
    CHECK(gp_broker_recovery_observe(s,io,&device,&o)==GP_SNAPSHOT_OK);
    CHECK(s->pending&&s->quiet);
}
int main(void)
{
    fixture f={0};gp_broker_consent s={0};gp_xinput_init_result r;
    gp_broker_recovery_io io={&f,inspect,observe,activate,clock_ms};
    CHECK(gp_broker_recovery_activate(&s,&io,&device,instance,true,true,&r)!=GP_SNAPSHOT_OK);
    prepare(&f,&s,&io);
    CHECK(gp_broker_recovery_activate(&s,&io,&device,instance,true,true,&r)==GP_SNAPSHOT_OK);
    CHECK(r==GP_XINPUT_INIT_OK&&f.transfers==1&&f.observations==2&&!s.pending);
    CHECK(gp_broker_recovery_activate(&s,&io,&device,instance,true,true,&r)!=GP_SNAPSHOT_OK&&f.transfers==1);
    prepare(&f,&s,&io);f.uncertain=true;
    CHECK(gp_broker_recovery_activate(&s,&io,&device,instance,true,true,&r)==GP_SNAPSHOT_OK&&r==GP_XINPUT_INIT_UNCERTAIN);
    CHECK(gp_broker_recovery_activate(&s,&io,&device,instance,true,true,&r)!=GP_SNAPSHOT_OK&&f.transfers==1);
    for(unsigned i=0;i<7;i++){
        prepare(&f,&s,&io);
        if(i==0)f.active=true;
        if(i==1)f.loss=true;
        if(i==2)f.changed=true;
        if(i==3)f.fail=true;
        if(i==4)f.now=6001;
        CHECK(gp_broker_recovery_activate(&s,&io,&device,instance,i!=5,i!=6,&r)!=GP_SNAPSHOT_OK);
        CHECK(!f.transfers&&!s.pending);
    }
    puts("Broker recovery: independently sampled consent, late activity, reconnect, failure and one-shot transfer verified");
    return 0;
}

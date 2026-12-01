#include "broker_pilot_lab.h"
#include "broker_protocol.h"
#include <string.h>

/* This provider is deliberately memory-only. No Linux feedback provider,
 * device paths, file descriptors or physical feature commands. */
static bool check(void *ctx){return ((gp_broker_pilot_lab *)ctx)->opened;}
static bool start(void *ctx,uint16_t a,uint16_t b,unsigned ms)
{
    gp_broker_pilot_lab *l=ctx;
    if(a!=16384||b!=16384||ms!=GP_PILOT_PULSE_MS)return false;
    l->motor=true;return true;
}
static bool stop(void *ctx){((gp_broker_pilot_lab *)ctx)->motor=false;return true;}
static bool read_leds(void *ctx,uint8_t *m){*m=((gp_broker_pilot_lab *)ctx)->leds;return true;}
static bool set_leds(void *ctx,uint8_t m){((gp_broker_pilot_lab *)ctx)->leds=m;return true;}
static gp_snapshot_result inspect(void *ctx,const gp_device *d,gp_feedback_inspection *i)
{
    (void)ctx;
    if(strcmp(d->event,"event1")||strcmp(d->sysfs,"/devices/pilot-fixture/input/input1"))return GP_SNAPSHOT_INVALID;
    *i=(gp_feedback_inspection){{1,2,3,4},3};return GP_SNAPSHOT_OK;
}
static gp_snapshot_result acquire(void *ctx,const gp_device *d,gp_feedback_feature kind,gp_feedback_handle *h)
{
    gp_broker_pilot_lab *l=ctx;gp_feedback_inspection ignored;
    if(l->opened||inspect(ctx,d,&ignored)!=GP_SNAPSHOT_OK)return GP_SNAPSHOT_INVALID;
    l->opened=true;h->handle=l;
    h->caps=(gp_feedback){kind==GP_FEATURE_RUMBLE?GP_RUMBLE_SUPPORTED:GP_RUMBLE_UNKNOWN,kind==GP_FEATURE_RUMBLE?16:-1};
    h->led_mask=kind==GP_FEATURE_LEDS?15:0;
    h->io=(gp_feedback_session_io){l,check,kind==GP_FEATURE_RUMBLE?start:NULL,kind==GP_FEATURE_RUMBLE?stop:NULL,
        kind==GP_FEATURE_LEDS?read_leds:NULL,kind==GP_FEATURE_LEDS?set_leds:NULL};
    return GP_SNAPSHOT_OK;
}
static void release(void *ctx,gp_feedback_feature kind,void *h)
{gp_broker_pilot_lab *l=ctx;(void)kind;(void)h;l->opened=false;l->motor=false;}
bool gp_pilot_lab_active(const gp_broker_pilot_lab *l)
{return l->pilot.phase!=GP_PILOT_IDLE&&l->pilot.phase!=GP_PILOT_CLOSED;}
static int status(gp_broker_pilot_lab *l,FILE *out,const char *issued)
{
    gp_feedback_pilot *p=&l->pilot;
    const char *phases[]={"idle","prepared","armed","observing","closed"};
    (void)gp_feedback_pilot_tick(p);
    fprintf(out,"{\"returnValue\":true,\"simulation\":true,\"physicalVerified\":false,\"phase\":\"%s\",\"attempted\":%s,\"adapterAttempted\":%s,\"result\":%u,\"cleanup\":",
        phases[p->phase],p->attempted?"true":"false",p->adapter_attempted?"true":"false",(unsigned)p->result);
    if(p->phase==GP_PILOT_CLOSED)fprintf(out,"%u",(unsigned)p->cleanup);else fputs("null",out);
    fprintf(out,",\"quarantined\":%s,\"motorActive\":%s,\"ledMask\":%u",p->quarantined?"true":"false",l->motor?"true":"false",(unsigned)l->leds);
    if(issued&&p->phase==GP_PILOT_PREPARED)fprintf(out,",\"challenge\":\"%s\"",issued);
    if(issued&&p->phase==GP_PILOT_ARMED)fprintf(out,",\"session\":\"%s\"",issued);
    fputs("}\n",out);return ferror(out)?1:0;
}
int gp_pilot_lab_dispatch(gp_broker_pilot_lab *l,int argc,char **args,FILE *out,
    int64_t limit,int64_t (*clock)(void *),bool (*nonce)(void *,char [33]))
{
    gp_feedback_pilot *p=&l->pilot;
    const char *op=args[1];
    gp_feedback_result cleanup;
    if(argc==4&&!strcmp(op,"--feedback-pilot-prepare")&&
       ((!strcmp(args[2],"rumble")&&!strcmp(args[3],"0"))||
        (!strcmp(args[2],"led")&&strlen(args[3])==1&&args[3][0]>='1'&&args[3][0]<='4'))){
        const gp_device d={.bus=3,.vendor=0x054c,.product=0x0268,.event="event1",.name="Synthetic fixture",.sysfs="/devices/pilot-fixture/input/input1"};
        gp_feedback_pilot_io io={l,clock,nonce,inspect,{l,acquire,release}};
        gp_feedback_feature feature=!strcmp(args[2],"rumble")?GP_FEATURE_RUMBLE:GP_FEATURE_LEDS;
        if(!gp_pilot_lab_active(l)&&!p->quarantined){
            l->leds=1;
            if(gp_feedback_pilot_prepare(p,&io,&d,feature,(unsigned)(args[3][0]-'0'),limit)==GP_SNAPSHOT_OK)
                return status(l,out,p->challenge);
        }
    }else if(argc==4&&!strcmp(op,"--feedback-pilot-arm")&&!strcmp(args[3],"confirmed")){
        if(gp_feedback_pilot_arm(p,args[2],true)==GP_SNAPSHOT_OK)return status(l,out,p->session);
    }else if(argc==4&&!strcmp(op,"--feedback-pilot-fire")&&!strcmp(args[3],"confirmed")){
        if(p->phase==GP_PILOT_ARMED&&!strcmp(args[2],p->session)){
            (void)gp_feedback_pilot_fire(p,args[2],true);return status(l,out,NULL);
        }
    }else if(argc==3&&!strcmp(op,"--feedback-pilot-status")){
        if(p->session[0]&&!strcmp(args[2],p->session))return status(l,out,NULL);
    }else if(argc==3&&!strcmp(op,"--feedback-pilot-cancel")){
        if(gp_feedback_pilot_cancel(p,args[2],&cleanup))return status(l,out,NULL);
    }
    fputs("{\"returnValue\":false,\"errorCode\":11,\"errorText\":\"Synthetic pilot command rejected\"}\n",out);return ferror(out)?1:0;
}

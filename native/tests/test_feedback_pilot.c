#include "feedback_pilot.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)

typedef struct {
    int64_t now,inspect_delay,open_delay,output_delay;
    gp_feedback_inspection inspection;
    unsigned inspect_calls,nonces,opens,closes,starts,stops,writes;
    unsigned replace_on_inspect,fail_check_on,advance_on_check,checks;
    bool opened,live,fail_nonce,repeat_nonce,fail_output,fail_stop;
    gp_snapshot_result fail_open;
    uint8_t mask;
} fixture;
static int64_t clock_ms(void *p){return ((fixture *)p)->now;}
static bool nonce(void *p,char out[33])
{
    fixture *f=p;
    ++f->nonces;if(f->fail_nonce)return false;
    snprintf(out,33,"%032x",f->repeat_nonce?1u:f->nonces);return true;
}
static gp_snapshot_result inspect(void *p,const gp_device *d,gp_feedback_inspection *out)
{
    fixture *f=p;
    CHECK(!strcmp(d->event,"event6")&&d->vendor==0x054c&&d->product==0x0268);
    ++f->inspect_calls;f->now+=f->inspect_delay;
    if(f->replace_on_inspect==f->inspect_calls)++f->inspection.instance.input_ino;
    *out=f->inspection;return f->live?GP_SNAPSHOT_OK:GP_SNAPSHOT_GONE;
}
static bool check(void *p)
{
    fixture *f=p;
    ++f->checks;
    if(f->fail_check_on==f->checks)f->live=false;
    if(f->advance_on_check==f->checks)f->now+=5000;
    return f->opened&&f->live;
}
static bool start(void *p,uint16_t a,uint16_t b,unsigned ms)
{
    fixture *f=p;
    CHECK(f->opened&&f->live&&a==16384&&b==16384&&ms==500);
    ++f->starts;f->now+=f->output_delay;return !f->fail_output;
}
static bool stop(void *p){fixture *f=p;CHECK(f->opened&&f->live);++f->stops;return !f->fail_stop;}
static bool read_leds(void *p,uint8_t *m){fixture *f=p;CHECK(f->opened&&f->live);*m=f->mask;return true;}
static bool write_leds(void *p,uint8_t m)
{
    fixture *f=p;CHECK(f->opened&&f->live&&m<=15);++f->writes;f->mask=m;
    f->now+=f->output_delay;return !f->fail_output;
}
static gp_snapshot_result acquire(void *p,const gp_device *d,gp_feedback_feature kind,gp_feedback_handle *h)
{
    fixture *f=p;
    CHECK(!strcmp(d->event,"event6")&&!f->opened);
    ++f->opens;f->opened=true;f->now+=f->open_delay;h->handle=f;
    h->caps=(gp_feedback){kind==GP_FEATURE_RUMBLE?GP_RUMBLE_SUPPORTED:GP_RUMBLE_UNKNOWN,kind==GP_FEATURE_RUMBLE?16:-1};
    h->led_mask=kind==GP_FEATURE_LEDS?15:0;
    h->io=(gp_feedback_session_io){f,check,kind==GP_FEATURE_RUMBLE?start:NULL,kind==GP_FEATURE_RUMBLE?stop:NULL,
       kind==GP_FEATURE_LEDS?read_leds:NULL,kind==GP_FEATURE_LEDS?write_leds:NULL};
    return f->fail_open;
}
static void release(void *p,gp_feedback_feature kind,void *h)
{
    fixture *f=p;CHECK(h==p&&f->opened&&(kind==GP_FEATURE_RUMBLE||kind==GP_FEATURE_LEDS));
    ++f->closes;f->opened=false;
}
static const gp_device d={.bus=3,.vendor=0x054c,.product=0x0268,.event="event6",.name="Fixture",.sysfs="/devices/test/input/input6"};
static const char wrong[]="ffffffffffffffffffffffffffffffff";
static void reset(gp_feedback_pilot *pilot,fixture *f)
{
    CHECK(!f->opened);
    memset(pilot,0,sizeof *pilot);memset(f,0,sizeof *f);
    f->live=true;f->now=100;f->inspection=(gp_feedback_inspection){{1,2,3,4},3};f->mask=15;
}
static gp_snapshot_result prepare(gp_feedback_pilot *p,fixture *f,gp_feedback_feature kind,unsigned player,int64_t limit)
{
    gp_feedback_pilot_io io={f,clock_ms,nonce,inspect,{f,acquire,release}};
    return gp_feedback_pilot_prepare(p,&io,&d,kind,player,limit);
}
static void arm(gp_feedback_pilot *p,fixture *f,gp_feedback_feature kind,unsigned player)
{
    CHECK(prepare(p,f,kind,player,180000)==GP_SNAPSHOT_OK);
    CHECK(!f->opens&&!f->starts&&!f->writes&&p->phase==GP_PILOT_PREPARED);
    CHECK(gp_feedback_pilot_arm(p,wrong,true)==GP_SNAPSHOT_INVALID&&p->phase==GP_PILOT_PREPARED);
    CHECK(gp_feedback_pilot_arm(p,p->challenge,true)==GP_SNAPSHOT_OK);
    CHECK(p->phase==GP_PILOT_ARMED&&f->opened&&f->opens==1&&!f->starts&&!f->writes);
}
static void clean(const fixture *f){CHECK(!f->opened&&f->closes==f->opens);}
static void status(gp_feedback_pilot *p,const char *expected)
{
    char buf[512];FILE *o=tmpfile();CHECK(o);
    CHECK(!gp_feedback_pilot_status(p,wrong,o));CHECK(gp_feedback_pilot_status(p,p->session,o));
    rewind(o);CHECK(fgets(buf,sizeof buf,o));fclose(o);
    CHECK(strstr(buf,expected)&&strstr(buf,"\"physicalVerified\":false"));
}
int main(void)
{
    gp_feedback_pilot p={0};fixture f={0};gp_feedback_result cleanup;
    unsigned i;
    reset(&p,&f);
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,1,180000)==GP_SNAPSHOT_INVALID);
    CHECK(prepare(&p,&f,GP_FEATURE_LEDS,0,180000)==GP_SNAPSHOT_INVALID);
    CHECK(prepare(&p,&f,(gp_feedback_feature)3,1,180000)==GP_SNAPSHOT_INVALID);
    CHECK(!f.inspect_calls&&!f.opens);
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
    CHECK(!gp_feedback_pilot_cancel(&p,wrong,&cleanup));
    CHECK(gp_feedback_pilot_cancel(&p,p.challenge,&cleanup)&&cleanup==GP_FEEDBACK_OK);
    CHECK(!f.opens&&p.phase==GP_PILOT_CLOSED);
    reset(&p,&f);f.inspection.features=GP_FEATURE_LEDS;
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_UNSUPPORTED&&!f.opens);
    reset(&p,&f);f.fail_nonce=true;
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_IO&&!f.opens);
    reset(&p,&f);f.repeat_nonce=true;
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
    CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_IO&&!f.opens);
    reset(&p,&f);
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
    CHECK(gp_feedback_pilot_arm(&p,p.challenge,false)==GP_SNAPSHOT_INVALID&&!f.opens);
    CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_INVALID);
    reset(&p,&f);
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
    f.now=p.deadline;CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_INVALID&&!f.opens);
    for(i=2;i<=3;i++){
        reset(&p,&f);f.replace_on_inspect=i;
        CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
        CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_GONE);
        CHECK(f.opens==i-2&&!f.starts&&!f.writes);clean(&f);
    }
    reset(&p,&f);f.fail_open=GP_SNAPSHOT_PERMISSION;
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
    CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_PERMISSION);clean(&f);
    reset(&p,&f);f.open_delay=5000;
    CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,180000)==GP_SNAPSHOT_OK);
    CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_IO&&!f.starts);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    CHECK(gp_feedback_pilot_fire(&p,wrong,true)==GP_FEEDBACK_INVALID&&!f.starts);
    CHECK(gp_feedback_pilot_fire(&p,p.session,false)==GP_FEEDBACK_CONFIRMATION_REQUIRED&&!f.starts);clean(&f);
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_INVALID);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.replace_on_inspect=4;
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_CHANGED&&!f.starts);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.now=p.deadline-999;
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_CHANGED&&!f.starts);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.inspect_delay=5000;
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_CHANGED&&!f.starts);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.advance_on_check=f.checks+3; /* inside the final session check */
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_UNCERTAIN&&!p.adapter_attempted&&!f.starts);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.now=200;CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_OK&&f.starts==1&&p.attempted&&p.adapter_attempted);
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_INVALID&&f.starts==1);
    status(&p,"\"cleanup\":null");
    f.now=700;CHECK(gp_feedback_pilot_tick(&p)&&f.stops==1);
    f.now=p.deadline;CHECK(!gp_feedback_pilot_tick(&p));clean(&f);
    status(&p,"\"cleanup\":0");
    CHECK(gp_feedback_pilot_cancel(&p,p.session,&cleanup)&&cleanup==GP_FEEDBACK_OK&&f.stops==1);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_LEDS,2);
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_OK&&f.writes==1&&f.mask==2);
    CHECK(gp_feedback_pilot_cancel(&p,p.session,&cleanup)&&cleanup==GP_FEEDBACK_OK&&f.mask==15&&f.writes==2);clean(&f);
    reset(&p,&f);f.mask=2;arm(&p,&f,GP_FEATURE_LEDS,2);
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_OK&&p.attempted&&!p.adapter_attempted&&!f.writes);
    CHECK(gp_feedback_pilot_close(&p)==GP_FEEDBACK_OK&&!f.writes&&f.mask==2);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_LEDS,2);
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_OK);
    f.mask=4;f.now=p.deadline;CHECK(!gp_feedback_pilot_tick(&p)&&p.quarantined&&f.mask==4&&f.writes==1);clean(&f);
    status(&p,"\"quarantined\":true");
    CHECK(prepare(&p,&f,GP_FEATURE_LEDS,1,180000)==GP_SNAPSHOT_INVALID);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.fail_output=true;
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_UNCERTAIN&&f.starts==1&&f.stops==1&&p.quarantined);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.output_delay=5000;
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_UNCERTAIN&&f.starts==1&&f.stops==1&&p.quarantined);clean(&f);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_OK);
    f.live=false;CHECK(!gp_feedback_pilot_tick(&p)&&p.quarantined&&!f.stops);clean(&f);
    f.live=true;CHECK(gp_feedback_pilot_close(&p)==GP_FEEDBACK_UNCERTAIN&&!f.stops);
    reset(&p,&f);arm(&p,&f,GP_FEATURE_RUMBLE,0);
    f.now=99;CHECK(!gp_feedback_pilot_tick(&p)&&!f.starts);clean(&f);
    reset(&p,&f);CHECK(prepare(&p,&f,GP_FEATURE_RUMBLE,0,1300)==GP_SNAPSHOT_OK);
    CHECK(gp_feedback_pilot_arm(&p,p.challenge,true)==GP_SNAPSHOT_OK&&p.deadline==1300);
    f.now=301;CHECK(gp_feedback_pilot_fire(&p,p.session,true)==GP_FEEDBACK_CHANGED&&!f.starts);clean(&f);
    puts("Feedback pilot: one-shot consent, fresh identity, time bounds, fixed output, cancel, expiry and quarantine verified");
    return 0;
}

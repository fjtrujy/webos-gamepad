#include "feedback_group.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
typedef struct {
    bool open,live,fail_start,fail_stop,fail_led;
    unsigned starts,stops,writes,closes;
    uint8_t mask;
} handle;
typedef struct {
    handle h[4][2];
    unsigned opens,closes,fail_at,drop_at;
    bool partial;
} fixture;
static bool check(void *p){handle *h=p;return h->open&&h->live;}
static bool pulse(void *p,uint16_t a,uint16_t b,unsigned ms){handle *h=p;CHECK(check(h)&&(a||b)&&ms>=100&&ms<=2000);++h->starts;return !h->fail_start;}
static bool stop(void *p){handle *h=p;CHECK(check(h));++h->stops;return !h->fail_stop;}
static bool read_leds(void *p,uint8_t *m){handle *h=p;CHECK(check(h));*m=h->mask;return true;}
static bool write_leds(void *p,uint8_t m){handle *h=p;CHECK(check(h));++h->writes;h->mask=m;return !h->fail_led;}
static gp_snapshot_result acquire(void *ctx,const gp_device *d,gp_feedback_feature kind,gp_feedback_handle *out)
{
    fixture *f=ctx;
    unsigned slot=(unsigned)(d->event[5]-'1'),feature=kind==GP_FEATURE_RUMBLE?0u:1u;
    handle *h;
    CHECK(slot<4&&kind>=GP_FEATURE_RUMBLE&&kind<=GP_FEATURE_LEDS);
    h=&f->h[slot][feature];
    CHECK(!h->open);++f->opens;
    if(f->fail_at==f->opens&&!f->partial)return GP_SNAPSHOT_PERMISSION;
    h->open=h->live=true;h->mask=15;out->handle=h;
    out->caps=(gp_feedback){feature?GP_RUMBLE_UNKNOWN:GP_RUMBLE_SUPPORTED,feature?-1:16};
    out->led_mask=feature?15:0;
    out->io=(gp_feedback_session_io){h,check,feature?NULL:pulse,feature?NULL:stop,feature?read_leds:NULL,feature?write_leds:NULL};
    if(f->drop_at==f->opens)f->h[0][0].live=false;
    return f->fail_at==f->opens?GP_SNAPSHOT_PERMISSION:GP_SNAPSHOT_OK;
}
static void release(void *ctx,gp_feedback_feature kind,void *ptr)
{
    fixture *f=ctx;handle *h=ptr;unsigned i;
    for(i=0;i<4;i++)if(h==&f->h[i][kind==GP_FEATURE_RUMBLE?0:1])break;
    CHECK(i<4&&h->open);h->open=false;++h->closes;++f->closes;
}
static void no_output(const fixture *f)
{
    unsigned i,j;
    for(i=0;i<4;i++)for(j=0;j<2;j++)CHECK(!f->h[i][j].starts&&!f->h[i][j].stops&&!f->h[i][j].writes);
}
int main(void)
{
    const char token[]="0123456789abcdef0123456789abcdef",other[]="ffffffffffffffffffffffffffffffff";
    gp_feedback_group g={0};gp_device devices[4]={0};gp_feedback_selection selected[4];
    fixture f={0};gp_feedback_provider provider={&f,acquire,release};unsigned i,j;
    for(i=0;i<4;i++){
        devices[i].bus=3;snprintf(devices[i].event,sizeof devices[i].event,"event%u",i+1);
        snprintf(devices[i].sysfs,sizeof devices[i].sysfs,"/devices/pad%u/input/input%u",i+1,i+1);
        snprintf(devices[i].physical,sizeof devices[i].physical,"usb-%u",i+1);
        selected[i]=(gp_feedback_selection){&devices[i],GP_FEATURE_RUMBLE|GP_FEATURE_LEDS};
    }
    CHECK(gp_feedback_group_start(&g,&provider,selected,token,false,100)==GP_SNAPSHOT_INVALID&&!f.opens);
    selected[3].device=&devices[0];
    CHECK(gp_feedback_group_start(&g,&provider,selected,token,true,100)==GP_SNAPSHOT_INVALID&&!f.opens);
    selected[3].device=&devices[3];strcpy(devices[3].physical,devices[0].physical);
    CHECK(gp_feedback_group_start(&g,&provider,selected,token,true,100)==GP_SNAPSHOT_INVALID&&!f.opens);
    strcpy(devices[3].physical,"usb-4");
    strcpy(devices[3].sysfs,"/devices/pad1/input/input4");
    CHECK(gp_feedback_group_start(&g,&provider,selected,token,true,100)==GP_SNAPSHOT_INVALID&&!f.opens);
    strcpy(devices[3].sysfs,"/devices/pad4/input/input4");
    for(i=1;i<=8;i++)for(j=0;j<2;j++){
        memset(&f,0,sizeof f);f.fail_at=i;f.partial=j!=0;
        CHECK(gp_feedback_group_start(&g,&provider,selected,token,true,100)==GP_SNAPSHOT_PERMISSION);
        CHECK(!gp_feedback_group_active(&g)&&f.opens==i&&f.closes==i-1+j);no_output(&f);
    }
    memset(&f,0,sizeof f);f.drop_at=8;
    CHECK(gp_feedback_group_start(&g,&provider,selected,token,true,100)==GP_SNAPSHOT_GONE);
    CHECK(f.opens==8&&f.closes==8);no_output(&f);
    memset(&f,0,sizeof f);
    CHECK(gp_feedback_group_start(&g,&provider,selected,token,true,100)==GP_SNAPSHOT_OK);
    CHECK(f.opens==8&&!f.closes);no_output(&f);
    CHECK(!gp_feedback_group_access(&g,other,200)&&g.deadline==5100);
    CHECK(gp_feedback_group_access(&g,token,200));
    for(i=1;i<=4;i++){
        CHECK(gp_feedback_group_player(&g,i,i,false)==GP_FEEDBACK_CONFIRMATION_REQUIRED);
        CHECK(gp_feedback_group_player(&g,i,i,true)==GP_FEEDBACK_OK);
        CHECK(gp_feedback_group_pulse(&g,i,50,25,100*i,true)==GP_FEEDBACK_OK);
    }
    CHECK(gp_feedback_group_player(&g,2,1,true)==GP_FEEDBACK_BUSY);
    f.h[0][0].fail_stop=true;
    CHECK(gp_feedback_group_tick(&g,300));
    CHECK(g.slots[0].rumble.retired&&g.slots[0].rumble.result==GP_FEEDBACK_UNCERTAIN&&f.h[0][0].closes==1);
    CHECK(f.h[0][0].stops==1&&f.h[0][1].open&&f.h[1][0].open);
    CHECK(gp_feedback_group_pulse(&g,1,1,1,100,true)==GP_FEEDBACK_CHANGED);
    CHECK(gp_feedback_group_tick(&g,400)&&f.h[1][0].stops==1);
    f.h[2][1].live=false;CHECK(gp_feedback_group_tick(&g,450));
    CHECK(g.slots[2].leds.retired&&f.h[2][1].closes==1&&f.h[2][1].writes==1);
    f.h[2][1].live=true;
    CHECK(gp_feedback_group_player(&g,3,3,true)==GP_FEEDBACK_CHANGED&&f.h[2][1].writes==1);
    CHECK(gp_feedback_group_remove(&g,2)==GP_FEEDBACK_OK&&f.h[1][1].mask==15);
    CHECK(gp_feedback_group_player(&g,4,2,true)==GP_FEEDBACK_OK);
    CHECK(gp_feedback_group_player(&g,4,3,true)==GP_FEEDBACK_BUSY); /* uncertain previous LED owner */
    CHECK(!gp_feedback_group_tick(&g,5200)&&!gp_feedback_group_active(&g));
    CHECK(g.last_cleanup==GP_FEEDBACK_UNCERTAIN&&f.opens==f.closes&&f.h[3][1].mask==15);
    CHECK(f.h[0][0].stops==1&&f.h[2][1].writes==1);
    memset(&f,0,sizeof f);
    CHECK(gp_feedback_group_start(&g,&provider,selected,other,true,6000)==GP_SNAPSHOT_OK);
    CHECK(!gp_feedback_group_access(&g,token,6100));
    CHECK(gp_feedback_group_access(&g,other,6100));
    f.h[0][1].fail_led=true;
    CHECK(gp_feedback_group_player(&g,1,4,true)==GP_FEEDBACK_UNCERTAIN);
    CHECK(g.slots[0].leds.retired&&f.h[0][1].closes==1);
    CHECK(gp_feedback_group_player(&g,2,4,true)==GP_FEEDBACK_BUSY);
    CHECK(gp_feedback_group_pulse(&g,2,50,50,100,true)==GP_FEEDBACK_OK);
    CHECK(gp_feedback_group_close(&g)==GP_FEEDBACK_UNCERTAIN&&f.closes==8);
    CHECK(gp_feedback_group_close(&g)==GP_FEEDBACK_UNCERTAIN&&f.closes==8);
    puts("Feedback group: 16 partial-open failures, eight handles, isolated faults, lease and cleanup verified");
    return 0;
}

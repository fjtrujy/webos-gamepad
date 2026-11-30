#include "broker_consent.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
static const gp_device device={.bus=3,.vendor=0x045e,.product=0x028e,.version=0x0110,
    .name="Controller",.event="event6",.sysfs="/devices/test/input/input9"};
static const gp_xinput_session_info info={.instance="00000000-0000-0000-0000-000000000001:3:7:1:99"};
static gp_observation quiet(void)
{
    gp_snapshot s={0};gp_observation o;
    CHECK(gp_snapshot_add_button(&s,304,false));
    CHECK(gp_snapshot_add_axis(&s,0,0,-32768,32767,128));
    CHECK(gp_observation_init(&o,&s));return o;
}
static void prepare(gp_broker_consent *s)
{
    gp_observation o=quiet();
    CHECK(gp_broker_consent_inspect(s,&device,&info,1000));
    CHECK(gp_broker_consent_observe(s,&device,&info,&o,2000));
}
int main(void)
{
    gp_broker_consent s={0};
    gp_observation o;
    gp_device other=device;
    gp_xinput_session_info replacement=info;
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,2000));
    CHECK(gp_broker_consent_inspect(&s,&device,&info,1000));
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,2000));
    prepare(&s);
    CHECK(gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,7000));
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,7000));
    prepare(&s);
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,7001));
    prepare(&s);
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,false,true,3000));
    prepare(&s);
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,true,false,3000));
    prepare(&s);
    CHECK(!gp_broker_consent_consume(&s,&device,&info,"wrong",true,true,3000));
    prepare(&s); strcpy(other.sysfs,"/devices/test/input/input10");
    CHECK(!gp_broker_consent_consume(&s,&other,&info,info.instance,true,true,3000));
    prepare(&s);strcpy(replacement.instance,"new");
    CHECK(!gp_broker_consent_consume(&s,&device,&replacement,info.instance,true,true,3000));
    prepare(&s);replacement=info;replacement.attempted=true;
    CHECK(!gp_broker_consent_consume(&s,&device,&replacement,info.instance,true,true,3000));
    CHECK(!gp_broker_consent_inspect(&s,&device,&replacement,1000));
    prepare(&s);o=quiet();o.state.axes[0].value=1234;
    CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,3000));
    prepare(&s);o=quiet();o.lost=1;
    CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,3000));
    prepare(&s);o=quiet();o.changed_frames=1;o.frames=1;
    CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,3000));
    prepare(&s);o=quiet();o.state.buttons[0].pressed=true;
    CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,3000));
    prepare(&s);o=quiet();o.state.axes[0].maximum=100;
    CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,3000));
    prepare(&s);o=quiet();
    CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,1999));
    prepare(&s);CHECK(!gp_broker_consent_observe(&s,&device,&info,&o,61001));
    prepare(&s);CHECK(gp_broker_consent_observe(&s,&device,&info,&o,61000));
    CHECK(gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,61000));
    prepare(&s);gp_broker_consent_clear(&s);
    CHECK(!gp_broker_consent_consume(&s,&device,&info,info.instance,true,true,3000));
    puts("Broker consent: instance ownership, activity, expiry, loss, capabilities, confirmation and replay passed");
    return 0;
}

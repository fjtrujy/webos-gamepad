#include "gamepad/auxiliary_observation.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void json(const gp_auxiliary_observation *o,char *buf,size_t cap)
{
    FILE *f=tmpfile();size_t n;CHECK(f&&gp_auxiliary_observation_json(f,o));
    rewind(f);n=fread(buf,1,cap-1,f);buf[n]=0;CHECK(feof(f));fclose(f);
}
int main(void)
{
    gp_auxiliary_observation o;gp_auxiliary_sample s={.kind=GP_AUX_MOTION};
    unsigned i;char buf[2048];
    s.state.motion.mask=7;
    for(i=0;i<3;i++)s.state.motion.axes[i]=(gp_motion_axis){0,-100,100,10};
    CHECK(gp_auxiliary_observation_init(&o,&s));
    gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);
    s.state.motion.axes[0].value=INT32_MIN;gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);
    CHECK(o.frames==2&&o.changed_frames==1);
    gp_auxiliary_observation_frame(&o,GP_EVENT_LOST,NULL);
    CHECK(!o.valid&&o.lost==1&&!gp_auxiliary_observation_json(stdout,&o));
    s.state.motion.axes[0].value=INT32_MAX;
    gp_auxiliary_observation_frame(&o,GP_EVENT_RESYNC_REQUIRED,&s);
    CHECK(o.valid&&o.resyncs==1&&o.frames==2&&o.changed_frames==1);
    json(&o,buf,sizeof buf);
    CHECK(strstr(buf,"\"kind\":\"motion\"")&&strstr(buf,"\"value\":2147483647")&&strstr(buf,"\"resyncs\":1"));
    s.state.motion.axes[0].resolution++;
    gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);CHECK(!o.valid&&o.failed);
    s.state.motion.axes[0].resolution--;
    gp_auxiliary_observation_frame(&o,GP_EVENT_LOST,NULL);
    gp_auxiliary_observation_frame(&o,GP_EVENT_RESYNC_REQUIRED,&s);
    CHECK(o.failed&&!o.valid);
    CHECK(gp_auxiliary_observation_init(&o,&s));
    gp_auxiliary_observation_frame(&o,GP_EVENT_LOST,NULL);
    gp_auxiliary_observation_frame(&o,GP_EVENT_LOST,NULL);
    gp_auxiliary_observation_frame(&o,GP_EVENT_RESYNC_REQUIRED,&s);
    CHECK(o.valid&&o.lost==2&&o.resyncs==1&&!o.failed);
    gp_auxiliary_observation_frame(&o,GP_EVENT_RESYNC_REQUIRED,&s);
    CHECK(o.failed&&!o.valid);
    CHECK(gp_auxiliary_observation_init(&o,&s));
    gp_auxiliary_observation_frame(&o,GP_EVENT_LOST,NULL);
    gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);
    CHECK(o.failed&&!o.valid);
    CHECK(gp_auxiliary_observation_init(&o,&s));
    for(i=0;i<1024;i++)gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);
    CHECK(o.valid&&o.frames==1024);
    gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);
    CHECK(o.failed&&!o.valid&&o.frames==1024);
    memset(&s,0,sizeof s);s.kind=GP_AUX_TOUCH;
    s.state.touch=(gp_touch_state){.slots=2,.xmax=1919,.ymax=1079};
    s.state.touch.contacts[0]=(gp_touch_contact){-1,321,654,true,true};
    s.state.touch.contacts[1]=(gp_touch_contact){123456,480,270,true,true};
    CHECK(gp_auxiliary_observation_init(&o,&s));
    s.state.touch.contacts[0].x=322;
    gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);CHECK(o.frames==1&&!o.changed_frames);
    s.state.touch.contacts[1].x=481;
    gp_auxiliary_observation_frame(&o,GP_EVENT_FRAME,&s);CHECK(o.frames==2&&o.changed_frames==1);
    json(&o,buf,sizeof buf);
    CHECK(strstr(buf,"\"slot\":0,\"active\":false")&&strstr(buf,"\"x\":481")&&!strstr(buf,"123456")&&!strstr(buf,"322")&&!strstr(buf,"654"));
    o.frames=1025;CHECK(!gp_auxiliary_observation_json(stdout,&o));
    puts("Auxiliary observation: counts, loss/resync, raw motion, inactive contact and tracking-ID redaction passed");
    return 0;
}

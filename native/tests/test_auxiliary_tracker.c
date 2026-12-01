#include "gamepad/auxiliary_tracker.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
static void touch(void)
{
    gp_touch_tracker t[4]={0};gp_touch_frame out;
    gp_touch_state s={.slots=2,.xmax=1919,.ymax=1079};unsigned i,j;
    s.contacts[0].tracking_id=s.contacts[1].tracking_id=-1;
    for(i=0;i<4;i++)CHECK(gp_touch_tracker_feed(&t[i],&s));
    for(j=0;j<1000;j++){
        s.contacts[0]=(gp_touch_contact){1,0,0,true,true};
        s.contacts[1]=(gp_touch_contact){2,1919,1079,true,true};s.clicked=true;
        CHECK(gp_touch_tracker_feed(&t[0],&s));
        s.contacts[0].tracking_id=s.contacts[1].tracking_id=-1;s.clicked=false;
        CHECK(gp_touch_tracker_feed(&t[0],&s));
    }
    CHECK(gp_touch_tracker_take(&t[0],&out)&&out.ready&&!out.discontinuity&&!out.saturated);
    CHECK(out.begins[0]==1000&&out.begins[1]==1000&&out.ends[0]==1000&&out.ends[1]==1000);
    CHECK(out.click_presses==1000&&out.click_releases==1000&&!out.state.active&&!out.state.clicked);
    for(i=1;i<4;i++)CHECK(gp_touch_tracker_take(&t[i],&out)&&out.ready&&!out.begins[0]);
    CHECK(gp_touch_tracker_take(&t[0],&out)&&!out.begins[0]&&!out.click_presses);
    s.contacts[0].tracking_id=3;CHECK(gp_touch_tracker_feed(&t[0],&s));
    s.contacts[0].x=100;CHECK(gp_touch_tracker_feed(&t[0],&s));
    s.contacts[0].tracking_id=4;CHECK(gp_touch_tracker_feed(&t[0],&s));
    CHECK(gp_touch_tracker_take(&t[0],&out)&&out.begins[0]==2&&out.ends[0]==1&&out.state.active==1);
    s.contacts[0].tracking_id=-1;s.contacts[1].tracking_id=4;
    CHECK(gp_touch_tracker_feed(&t[0],&s));
    CHECK(gp_touch_tracker_take(&t[0],&out)&&out.ends[0]==1&&out.begins[1]==1&&out.state.active==2);
    s.clicked=true;CHECK(gp_touch_tracker_feed(&t[0],&s));
    CHECK(!gp_touch_tracker_feed(&t[0],NULL));CHECK(gp_touch_tracker_feed(&t[0],&s));
    CHECK(gp_touch_tracker_take(&t[0],&out)&&out.ready&&out.discontinuity&&!out.click_presses&&!out.begins[1]&&out.state.clicked);
    t[0].pending.ends[1]=UINT32_MAX;s.contacts[1].tracking_id=-1;
    CHECK(gp_touch_tracker_feed(&t[0],&s));CHECK(gp_touch_tracker_take(&t[0],&out)&&out.saturated&&out.ends[1]==UINT32_MAX);
    s.contacts[1].tracking_id=8;CHECK(gp_touch_tracker_feed(&t[0],&s));
    s.xmax=1920;CHECK(gp_touch_tracker_feed(&t[0],&s));
    CHECK(gp_touch_tracker_take(&t[0],&out)&&out.discontinuity&&out.ready&&!out.begins[1]);
    s.contacts[0].tracking_id=8;CHECK(!gp_touch_tracker_feed(&t[0],&s));
    CHECK(gp_touch_tracker_take(&t[0],&out)&&!out.ready&&out.discontinuity&&!out.state.active);
    CHECK(!gp_touch_tracker_take(NULL,&out)&&!out.ready);
    CHECK(!gp_touch_tracker_take(&t[0],&t[0].pending));
}
static void motion(void)
{
    gp_motion_tracker t[4]={0};gp_motion_frame out;
    gp_motion_state s={.mask=GP_MOTION_ACCEL_MASK};unsigned i;
    for(i=0;i<3;i++)s.axes[i]=(gp_motion_axis){0,-100,100,10};
    for(i=0;i<4;i++)CHECK(gp_motion_tracker_feed(&t[i],&s));
    CHECK(gp_motion_tracker_take(&t[0],&out)&&out.ready&&!out.samples&&!out.minimum[0]);
    s.axes[0].value=INT32_MAX;s.axes[1].value=-50;CHECK(gp_motion_tracker_feed(&t[0],&s));
    s.axes[0].value=INT32_MIN;s.axes[1].value=50;CHECK(gp_motion_tracker_feed(&t[0],&s));
    s.axes[0].value=s.axes[1].value=0;CHECK(gp_motion_tracker_feed(&t[0],&s));
    CHECK(gp_motion_tracker_take(&t[0],&out)&&out.samples==3&&out.minimum[0]==-32767&&out.maximum[0]==32767);
    CHECK(out.minimum[1]<0&&out.maximum[1]>0&&!out.state.axes[0]&&!out.maximum[4]);
    for(i=1;i<4;i++)CHECK(gp_motion_tracker_take(&t[i],&out)&&out.ready&&!out.samples);
    CHECK(gp_motion_tracker_take(&t[0],&out)&&!out.samples&&!out.minimum[0]&&!out.maximum[0]);
    s.axes[0].value=80;CHECK(gp_motion_tracker_feed(&t[0],&s));
    CHECK(!gp_motion_tracker_feed(&t[0],NULL));CHECK(gp_motion_tracker_feed(&t[0],&s));
    CHECK(gp_motion_tracker_take(&t[0],&out)&&out.ready&&out.discontinuity&&!out.samples&&out.state.axes[0]>0);
    CHECK(gp_motion_tracker_feed(&t[0],&s));s.axes[0].resolution++;
    CHECK(gp_motion_tracker_feed(&t[0],&s));CHECK(gp_motion_tracker_take(&t[0],&out)&&out.discontinuity&&!out.samples);
    CHECK(gp_motion_tracker_feed(&t[0],&s));t[0].pending.samples=UINT32_MAX;
    s.axes[0].value=-80;CHECK(gp_motion_tracker_feed(&t[0],&s));
    CHECK(gp_motion_tracker_take(&t[0],&out)&&out.samples==UINT32_MAX&&out.saturated&&out.minimum[0]<0&&out.maximum[0]>0);
    s.mask=GP_MOTION_GYRO_MASK;memset(s.axes,0,sizeof s.axes);
    for(i=3;i<6;i++)s.axes[i]=(gp_motion_axis){0,-100,100,10};
    CHECK(gp_motion_tracker_feed(&t[0],&s));CHECK(gp_motion_tracker_take(&t[0],&out)&&out.discontinuity&&!out.samples&&out.state.available==56);
    s.mask=1;CHECK(!gp_motion_tracker_feed(&t[0],&s));CHECK(gp_motion_tracker_take(&t[0],&out)&&!out.ready&&out.discontinuity&&!out.state.available);
    CHECK(!gp_motion_tracker_take(NULL,&out)&&!out.ready);
    CHECK(!gp_motion_tracker_take(&t[0],&t[0].pending));
}
int main(void){touch();motion();puts("Auxiliary game-tick trackers: short touch/click pulses, replacement, per-player isolation, extrema, loss and saturation passed");return 0;}

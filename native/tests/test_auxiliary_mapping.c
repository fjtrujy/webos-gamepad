#include "gamepad/auxiliary_mapping.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    gp_motion_state m={.mask=63};
    gp_normalized_motion motion;
    gp_touch_state t={.slots=2,.xmin=INT32_MIN,.xmax=INT32_MAX,.ymin=-100,.ymax=100,.clicked=true};
    gp_normalized_touch touch;
    unsigned i,j;
    for(i=0;i<6;i++)m.axes[i]=(gp_motion_axis){0,INT32_MIN,INT32_MAX,0};
    m.axes[0].value=INT32_MIN;m.axes[1].value=INT32_MAX;
    m.axes[3]=(gp_motion_axis){-1000,-100,100,10};
    m.axes[4]=(gp_motion_axis){1000,-100,100,10};
    CHECK(gp_normalize_motion(&m,&motion)&&motion.available==63);
    CHECK(motion.axes[0]==-32767&&motion.axes[1]==32767&&motion.axes[2]==0);
    CHECK(motion.axes[3]==-32767&&motion.axes[4]==32767);
    {
        gp_motion_state gyro=m;
        gyro.mask=56;
        memset(gyro.axes,0,3*sizeof gyro.axes[0]);
        CHECK(gp_normalize_motion(&gyro,&motion)&&motion.available==56&&!motion.axes[0]);
    }
    m.mask=1;CHECK(!gp_normalize_motion(&m,&motion)&&!motion.available&&!motion.axes[3]);
    m.mask=63;m.axes[2].maximum=m.axes[2].minimum;
    CHECK(!gp_normalize_motion(&m,&motion)&&!motion.available);
    CHECK(!gp_normalize_motion(NULL,&motion)&&!motion.available);
    t.contacts[0]=(gp_touch_contact){1,INT32_MIN,-100,true,true};
    t.contacts[1]=(gp_touch_contact){2,INT32_MAX,100,true,true};
    CHECK(gp_normalize_touch(&t,&touch)&&touch.slots==2&&touch.active==3&&touch.clicked);
    CHECK(touch.x[0]==0&&touch.y[0]==0&&touch.x[1]==65535&&touch.y[1]==65535);
    t.contacts[0].x=0;t.contacts[0].y=0;t.contacts[1].tracking_id=-1;
    CHECK(gp_normalize_touch(&t,&touch)&&touch.active==1&&touch.x[0]==32768&&touch.y[0]==32768);
    CHECK(!touch.x[1]&&!touch.y[1]);
    t.contacts[0].tracking_id=2;t.contacts[1].tracking_id=2;
    CHECK(!gp_normalize_touch(&t,&touch)&&!touch.active&&!touch.clicked&&!touch.slots);
    t.contacts[1].tracking_id=-1;t.contacts[0].x_known=false;
    CHECK(!gp_normalize_touch(&t,&touch)&&!touch.active);
    t.contacts[0].x_known=true;t.contacts[0].y=101;
    CHECK(!gp_normalize_touch(&t,&touch)&&!touch.active);
    /* Monotonicity/endpoints for many ranges and both contact slots. */
    for(i=1;i<=128;i++){
        uint16_t last=0;
        t.xmin=-(int32_t)i;t.xmax=(int32_t)i;t.contacts[0].y=0;
        t.contacts[0].tracking_id=1;t.contacts[1].tracking_id=2;
        for(j=0;j<=2*i;j++){
            t.contacts[0].x=t.xmin+(int32_t)j;t.contacts[1].x=t.xmax-(int32_t)j;
            CHECK(gp_normalize_touch(&t,&touch)&&touch.active==3&&touch.x[0]>=last);
            CHECK((unsigned)touch.x[0]+touch.x[1]>=65535&&(unsigned)touch.x[0]+touch.x[1]<=65536);
            if(!j)CHECK(!touch.x[0]&&touch.x[1]==65535);
            if(j==2*i)CHECK(touch.x[0]==65535&&!touch.x[1]);
            last=touch.x[0];
        }
    }
    puts("Auxiliary mapping: full int32 range, clamping, availability, inactive contacts and monotonic scaling passed");
    return 0;
}

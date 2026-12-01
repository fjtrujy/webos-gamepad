#include "gamepad/auxiliary_stream.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define ABS(c,v) ((gp_event){GP_EV_ABS,c,v})
#define REPORT ((gp_event){GP_EV_SYN,GP_SYN_REPORT,0})
#define DROPPED ((gp_event){GP_EV_SYN,GP_SYN_DROPPED,0})
static void motion(void)
{
    gp_motion_stream s={0};
    gp_motion_state initial={.mask=63},out;
    unsigned i;
    for(i=0;i<6;i++)initial.axes[i]=(gp_motion_axis){0,-32768,32767,8192};
    CHECK(gp_motion_init(&s,&initial));
    CHECK(gp_motion_feed(&s,ABS(0,INT32_MIN))==GP_EVENT_PENDING);
    CHECK(gp_motion_feed(&s,ABS(5,INT32_MAX))==GP_EVENT_PENDING);
    CHECK(gp_motion_snapshot(&s,&out)&&out.axes[0].value==0);
    CHECK(gp_motion_feed(&s,REPORT)==GP_EVENT_FRAME&&gp_motion_snapshot(&s,&out));
    CHECK(out.axes[0].value==INT32_MIN&&out.axes[5].value==INT32_MAX&&s.sync.frames==1);
    CHECK(gp_motion_feed(&s,DROPPED)==GP_EVENT_LOST&&!gp_motion_snapshot(&s,&out)&&!out.mask);
    CHECK(gp_motion_feed(&s,ABS(0,100))==GP_EVENT_IGNORED&&!gp_motion_resync(&s,&initial));
    CHECK(gp_motion_feed(&s,REPORT)==GP_EVENT_RESYNC_REQUIRED&&!gp_motion_snapshot(&s,&out));
    CHECK(gp_motion_feed(&s,ABS(0,100))==GP_EVENT_RESYNC_REQUIRED);
    initial.axes[0].value=1234;CHECK(gp_motion_resync(&s,&initial)&&gp_motion_snapshot(&s,&out)&&out.axes[0].value==1234);
    CHECK(s.sync.frames==1&&s.sync.lost==1);
    CHECK(gp_motion_feed(&s,DROPPED)==GP_EVENT_LOST&&gp_motion_feed(&s,REPORT)==GP_EVENT_RESYNC_REQUIRED);
    initial.axes[0].resolution=1;CHECK(!gp_motion_resync(&s,&initial)&&s.sync.phase==GP_AUX_CLOSED);
    initial.mask=3;CHECK(!gp_motion_init(&s,&initial));
    initial.mask=7;memset(initial.axes+3,0,3*sizeof initial.axes[0]);CHECK(gp_motion_init(&s,&initial));
    CHECK(gp_motion_feed(&s,ABS(5,50))==GP_EVENT_IGNORED);
    s.sync.frames=UINT64_MAX;CHECK(gp_motion_feed(&s,REPORT)==GP_EVENT_FRAME&&s.sync.frames==UINT64_MAX);
    gp_motion_disconnect(&s);CHECK(!gp_motion_snapshot(&s,&out));
}
static gp_touch_state initial_touch(void)
{
    gp_touch_state s={.slots=2,.xmin=0,.xmax=1919,.ymin=0,.ymax=1079};
    s.contacts[0].tracking_id=s.contacts[1].tracking_id=-1;
    return s;
}
static void touch(void)
{
    gp_touch_state initial=initial_touch(),out;
    gp_touch_stream s={0};
    CHECK(gp_touch_init(&s,&initial));
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,50))==GP_EVENT_PENDING);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_X,100))==GP_EVENT_PENDING&&gp_touch_feed(&s,ABS(GP_TOUCH_Y,200))==GP_EVENT_PENDING);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_SLOT,1))==GP_EVENT_PENDING);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,51))==GP_EVENT_PENDING);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_X,400))==GP_EVENT_PENDING&&gp_touch_feed(&s,ABS(GP_TOUCH_Y,500))==GP_EVENT_PENDING);
    CHECK(gp_touch_feed(&s,(gp_event){GP_EV_KEY,GP_TOUCH_CLICK,1})==GP_EVENT_PENDING);
    CHECK(gp_touch_snapshot(&s,&out)&&out.contacts[0].tracking_id==-1&&!out.clicked);
    CHECK(gp_touch_feed(&s,REPORT)==GP_EVENT_FRAME&&gp_touch_snapshot(&s,&out));
    CHECK(out.contacts[0].tracking_id==50&&out.contacts[0].x==100&&out.contacts[1].tracking_id==51&&out.contacts[1].y==500&&out.clicked);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,-1))==GP_EVENT_PENDING&&gp_touch_feed(&s,REPORT)==GP_EVENT_FRAME);
    CHECK(gp_touch_snapshot(&s,&out)&&out.contacts[1].tracking_id==-1&&out.contacts[1].x_known&&out.contacts[1].x==400);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,52))==GP_EVENT_PENDING&&gp_touch_feed(&s,REPORT)==GP_EVENT_FRAME);
    CHECK(gp_touch_snapshot(&s,&out)&&out.contacts[1].tracking_id==52&&out.contacts[1].y==500);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,50))==GP_EVENT_PENDING&&gp_touch_feed(&s,REPORT)==GP_EVENT_LOST);
    CHECK(!gp_touch_snapshot(&s,&out)&&!out.slots&&s.sync.phase==GP_AUX_RESYNC);
    CHECK(gp_touch_resync(&s,&initial)&&gp_touch_snapshot(&s,&out)&&out.contacts[0].tracking_id==-1&&!out.clicked);
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_SLOT,2))==GP_EVENT_LOST&&!gp_touch_snapshot(&s,&out));
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,42))==GP_EVENT_IGNORED);
    CHECK(gp_touch_feed(&s,REPORT)==GP_EVENT_RESYNC_REQUIRED&&gp_touch_resync(&s,&initial));
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,42))==GP_EVENT_PENDING&&gp_touch_feed(&s,REPORT)==GP_EVENT_LOST);
    CHECK(gp_touch_resync(&s,&initial));
    CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_X,1920))==GP_EVENT_LOST&&gp_touch_feed(&s,REPORT)==GP_EVENT_RESYNC_REQUIRED);
    CHECK(gp_touch_resync(&s,&initial));
    CHECK(gp_touch_feed(&s,DROPPED)==GP_EVENT_LOST&&gp_touch_feed(&s,REPORT)==GP_EVENT_RESYNC_REQUIRED);
    initial.xmax=100;CHECK(!gp_touch_resync(&s,&initial)&&s.sync.phase==GP_AUX_CLOSED);
    initial=initial_touch();initial.slots=1;CHECK(gp_touch_init(&s,&initial));
    CHECK(gp_touch_snapshot(&s,&out)&&out.contacts[1].tracking_id==-1);
    gp_touch_disconnect(&s);CHECK(!gp_touch_snapshot(&s,&out));
}
static void endurance(void)
{
    gp_touch_stream s={0};gp_touch_state initial=initial_touch(),out;
    unsigned n,i;uint32_t rng=UINT32_C(0xb179ad21);
    CHECK(gp_touch_init(&s,&initial));
    for(n=0;n<100000;n++){
        rng=rng*UINT32_C(1664525)+UINT32_C(1013904223);
        i=(rng>>16)&1u;
        int32_t id=(int32_t)(n*2+i),x=(int32_t)(rng%1920),y=(int32_t)((rng>>8)%1080);
        CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_SLOT,(int32_t)i))==GP_EVENT_PENDING);
        CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,id))==GP_EVENT_PENDING);
        CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_X,x))==GP_EVENT_PENDING&&gp_touch_feed(&s,ABS(GP_TOUCH_Y,y))==GP_EVENT_PENDING);
        CHECK(gp_touch_feed(&s,REPORT)==GP_EVENT_FRAME&&gp_touch_snapshot(&s,&out));
        CHECK(out.contacts[i].tracking_id==id&&out.contacts[i].x==x&&out.contacts[i].y==y&&out.contacts[1-i].tracking_id==-1);
        CHECK(gp_touch_feed(&s,ABS(GP_TOUCH_TRACKING,-1))==GP_EVENT_PENDING&&gp_touch_feed(&s,REPORT)==GP_EVENT_FRAME);
        CHECK(gp_touch_snapshot(&s,&out)&&out.contacts[0].tracking_id==-1&&out.contacts[1].tracking_id==-1);
        if(n%97==0){
            CHECK(gp_touch_feed(&s,DROPPED)==GP_EVENT_LOST&&gp_touch_feed(&s,REPORT)==GP_EVENT_RESYNC_REQUIRED);
            CHECK(gp_touch_resync(&s,&initial));
        }
    }
    CHECK(s.sync.frames==200000&&s.sync.lost==1031);
}
int main(void){motion();touch();endurance();puts("Motion/MT streams: complete frames, two contacts, loss and 200000 synthetic touch frames passed");return 0;}

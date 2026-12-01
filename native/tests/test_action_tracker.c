#include "gamepad/action_tracker.h"
#include <stdlib.h>
#define CHECK(x) do { if(!(x)){fprintf(stderr,"%s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);} }while(0)
#define BIT(i) (UINT32_C(1)<<(i))
int main(void)
{
    gp_action_tracker t[4]={0};
    gp_action_frame out;
    gp_mapped_state s={0};
    unsigned i,j;
    s.buttons_available=BIT(GP_SOUTH)|BIT(GP_LEFT);
    for(i=0;i<4;i++)CHECK(gp_action_tracker_feed(&t[i],&s));
    for(j=0;j<100;j++){
        s.buttons_pressed=s.buttons_available;CHECK(gp_action_tracker_feed(&t[0],&s));
        s.buttons_pressed=0;CHECK(gp_action_tracker_feed(&t[0],&s));
    }
    CHECK(gp_action_tracker_take(&t[0],&out)&&out.ready&&!out.discontinuity&&!out.saturated);
    CHECK(out.presses[GP_SOUTH]==100&&out.releases[GP_SOUTH]==100&&out.presses[GP_LEFT]==100&&!out.state.buttons_pressed);
    for(i=1;i<4;i++){CHECK(gp_action_tracker_take(&t[i],&out)&&out.ready&&!out.presses[GP_SOUTH]);}
    CHECK(gp_action_tracker_take(&t[0],&out)&&!out.presses[GP_SOUTH]);
    s.buttons_pressed=BIT(GP_SOUTH);CHECK(gp_action_tracker_feed(&t[0],&s));
    CHECK(!gp_action_tracker_feed(&t[0],NULL));
    CHECK(gp_action_tracker_feed(&t[0],&s));
    CHECK(gp_action_tracker_take(&t[0],&out)&&out.discontinuity&&out.ready&&!out.presses[GP_SOUTH]&&out.state.buttons_pressed==BIT(GP_SOUTH));
    s.buttons_pressed=0;CHECK(gp_action_tracker_feed(&t[0],&s));
    CHECK(gp_action_tracker_take(&t[0],&out)&&out.releases[GP_SOUTH]==1&&!out.discontinuity);
    t[0].pending.presses[GP_SOUTH]=UINT32_MAX;
    s.buttons_pressed=BIT(GP_SOUTH);CHECK(gp_action_tracker_feed(&t[0],&s));
    CHECK(gp_action_tracker_take(&t[0],&out)&&out.saturated&&out.presses[GP_SOUTH]==UINT32_MAX);
    s.buttons_available=BIT(GP_SOUTH);CHECK(gp_action_tracker_feed(&t[0],&s));
    CHECK(gp_action_tracker_take(&t[0],&out)&&out.discontinuity&&!out.presses[GP_SOUTH]);
    s.buttons_pressed=BIT(GP_LEFT);CHECK(!gp_action_tracker_feed(&t[0],&s));
    CHECK(gp_action_tracker_take(&t[0],&out)&&!out.ready&&out.discontinuity&&!out.state.buttons_available);
    s.buttons_pressed=0;s.axes_available=BIT(GP_LEFT_TRIGGER);s.axes[GP_LEFT_TRIGGER]=-1;
    CHECK(!gp_action_tracker_feed(&t[0],&s));
    s.axes[GP_LEFT_TRIGGER]=32767;CHECK(gp_action_tracker_feed(&t[0],&s));
    CHECK(gp_action_tracker_take(&t[0],&out)&&out.ready&&out.discontinuity&&out.state.axes[GP_LEFT_TRIGGER]==32767);
    CHECK(!gp_action_tracker_take(NULL,&out)&&!out.ready);
    puts("Action tracker: short pulses, per-player isolation, discontinuity and saturation passed");
    return 0;
}

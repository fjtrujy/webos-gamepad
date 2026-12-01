#include "broker_feedback.h"
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    gp_broker_feedback b={0};const char token[]="0123456789abcdef0123456789abcdef";
    const char wrong[]="ffffffffffffffffffffffffffffffff";
    CHECK(gp_broker_feedback_start(&b,token,100));
    CHECK(!gp_broker_feedback_start(&b,wrong,101));
    CHECK(!gp_broker_feedback_access(&b,wrong,200)&&b.group.deadline==5100);
    CHECK(gp_broker_feedback_access(&b,token,200));
    CHECK(gp_broker_feedback_player(&b,1,1,false)==GP_FEEDBACK_CONFIRMATION_REQUIRED);
    CHECK(gp_broker_feedback_player(&b,1,1,true)==GP_FEEDBACK_OK);
    CHECK(gp_broker_feedback_player(&b,2,1,true)==GP_FEEDBACK_BUSY);
    CHECK(gp_broker_feedback_player(&b,2,2,true)==GP_FEEDBACK_OK);
    CHECK(gp_broker_feedback_player(&b,3,3,true)==GP_FEEDBACK_UNSUPPORTED);
    CHECK(gp_broker_feedback_pulse(&b,1,50,100,500,true,200)==GP_FEEDBACK_OK);
    CHECK(gp_broker_feedback_pulse(&b,2,25,0,100,true,200)==GP_FEEDBACK_OK);
    CHECK(gp_broker_feedback_pulse(&b,3,100,0,1000,true,200)==GP_FEEDBACK_OK);
    CHECK(gp_broker_feedback_pulse(&b,4,50,50,500,true,200)==GP_FEEDBACK_UNSUPPORTED);
    CHECK(gp_broker_feedback_pulse(&b,1,1,1,100,true,200)==GP_FEEDBACK_BUSY);
    CHECK(b.fixtures[0].strong==32768&&b.fixtures[0].weak==65535);
    CHECK(gp_broker_feedback_tick(&b,300)&&!b.fixtures[1].rumble&&b.fixtures[0].rumble&&b.fixtures[2].rumble);
    CHECK(gp_broker_feedback_disconnect(&b,1)==GP_FEEDBACK_OK&&!b.fixtures[0].connected&&!b.fixtures[0].rumble);
    CHECK(gp_broker_feedback_player(&b,1,4,true)==GP_FEEDBACK_INVALID);
    CHECK(gp_broker_feedback_player(&b,2,1,true)==GP_FEEDBACK_OK);
    CHECK(gp_broker_feedback_tick(&b,1200)&&!b.fixtures[2].rumble);
    {FILE *out=tmpfile();CHECK(out&&gp_broker_feedback_json(&b,out));fclose(out);}
    CHECK(!gp_broker_feedback_tick(&b,5200)&&!gp_broker_feedback_active(&b));
    CHECK(!gp_broker_feedback_access(&b,token,5201));
    CHECK(gp_broker_feedback_start(&b,wrong,5300));
    CHECK(!gp_broker_feedback_access(&b,token,5400));
    CHECK(!gp_broker_feedback_tick(&b,5299));
    CHECK(gp_broker_feedback_start(&b,token,6000));gp_broker_feedback_close(&b);
    CHECK(!gp_broker_feedback_active(&b));
    puts("Feedback lab: independent fixtures, consent, duplicate LED, pulse expiry, disconnect and lease verified");return 0;
}

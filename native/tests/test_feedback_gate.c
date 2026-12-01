#include "linux_ff_internal.h"
#include "linux_leds_internal.h"
#include "linux_feedback_provider.h"
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do {if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);}}while(0)
int main(void)
{
    gp_linux_ff *ff=NULL;
    gp_linux_leds *leds=NULL;
    gp_feedback caps={GP_RUMBLE_SUPPORTED,16};
    gp_feedback_session_io io;
#ifdef GP_TEST_EXPERIMENTAL_FEEDBACK
    gp_snapshot_result expected=GP_SNAPSHOT_INVALID;
#else
    gp_snapshot_result expected=GP_SNAPSHOT_UNSUPPORTED;
#endif
    /* Invalid selection cannot reach any real input node, even in the
     * experimental build. Default build must not open either adapter. */
    memset(&io,0xff,sizeof io);
    CHECK(gp_linux_ff_open(NULL,&ff,&caps,&io)==expected&&!ff);
    CHECK(caps.rumble==GP_RUMBLE_UNKNOWN&&caps.effects==-1);
    CHECK(!io.context&&!io.check&&!io.start&&!io.stop&&!io.read_leds&&!io.set_leds);
    memset(&io,0xff,sizeof io);
    CHECK(gp_linux_leds_open(NULL,&leds,&io)==expected&&!leds);
    CHECK(!io.context&&!io.check&&!io.start&&!io.stop&&!io.read_leds&&!io.set_leds);
#ifndef GP_TEST_EXPERIMENTAL_FEEDBACK
    /* Even a structurally plausible selection cannot bypass the production
     * compile-time gate. No device discovery or input open is permitted. */
    {gp_device d={.bus=5,.vendor=0x054c,.product=0x0268,.version=0x0100,
        .name="Fixture controller",.event="event999",.sysfs="/devices/nonexistent/input/input999"};
     memset(&io,0xff,sizeof io);
     CHECK(gp_linux_ff_open(&d,&ff,&caps,&io)==GP_SNAPSHOT_UNSUPPORTED&&!ff);
     CHECK(caps.rumble==GP_RUMBLE_UNKNOWN&&caps.effects==-1);
     CHECK(!io.context&&!io.check&&!io.start&&!io.stop&&!io.read_leds&&!io.set_leds);
     memset(&io,0xff,sizeof io);
     CHECK(gp_linux_leds_open(&d,&leds,&io)==GP_SNAPSHOT_UNSUPPORTED&&!leds);
     CHECK(!io.context&&!io.check&&!io.start&&!io.stop&&!io.read_leds&&!io.set_leds);
     {gp_feedback_provider p=gp_linux_feedback_provider();gp_feedback_handle h;
      memset(&h,0xff,sizeof h);
      CHECK(p.open(p.context,&d,GP_FEATURE_RUMBLE,&h)==GP_SNAPSHOT_UNSUPPORTED&&!h.handle&&!h.io.check);
      memset(&h,0xff,sizeof h);
      CHECK(p.open(p.context,&d,GP_FEATURE_LEDS,&h)==GP_SNAPSHOT_UNSUPPORTED&&!h.handle&&!h.io.check);}}
#endif
    gp_linux_ff_close(ff);gp_linux_leds_close(leds);
    {gp_feedback_provider p=gp_linux_feedback_provider();gp_feedback_handle h;
     memset(&h,0xff,sizeof h);
     CHECK(p.open(p.context,NULL,GP_FEATURE_RUMBLE,&h)==expected&&!h.handle&&!h.io.check);
     memset(&h,0xff,sizeof h);
     CHECK(p.open(p.context,NULL,GP_FEATURE_LEDS,&h)==expected&&!h.handle&&!h.io.check);
     CHECK(p.open(p.context,NULL,(gp_feedback_feature)3,&h)==GP_SNAPSHOT_INVALID&&!h.handle);}
    {gp_feedback_inspection i;memset(&i,0xff,sizeof i);
     CHECK(gp_linux_feedback_inspect(NULL,NULL,&i)!=GP_SNAPSHOT_OK);
     CHECK(!i.features&&!i.instance.input_ino&&!i.instance.node_ino);}
    puts("Hardware feedback compile-time gate and invalid-selection rejection verified");
    return 0;
}

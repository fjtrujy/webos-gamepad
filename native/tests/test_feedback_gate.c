#include "linux_ff_internal.h"
#include "linux_leds_internal.h"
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
    gp_linux_ff_close(ff);gp_linux_leds_close(leds);
    puts("Hardware feedback compile-time gate and invalid-selection rejection verified");
    return 0;
}

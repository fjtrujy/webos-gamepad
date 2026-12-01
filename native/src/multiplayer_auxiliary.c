#include "multiplayer_internal.h"
#include "event_reader_internal.h"

/* Keep the optional platform adapter in a separate archive member so
 * primary-only consumers do not acquire a monotonic sensor dependency. */
static gp_snapshot_result aux_open(void *ctx,const gp_device *d,gp_auxiliary_kind kind,void **out)
{
    gp_linux_auxiliary_reader *r=NULL;
    gp_snapshot_result result=gp_linux_auxiliary_open(d,kind,&r);
    (void)ctx;*out=r;return result;
}
static void aux_close(void *ctx,void *r){(void)ctx;gp_linux_auxiliary_close(r);}
static int aux_fd(void *ctx,void *r){(void)ctx;return gp_linux_auxiliary_fd(r);}
static bool aux_snapshot(void *ctx,void *r,gp_auxiliary_sample *s)
{(void)ctx;return gp_linux_auxiliary_snapshot(r,s);}
static gp_snapshot_result aux_pump(void *ctx,void *r,gp_auxiliary_frame_fn cb,void *user)
{(void)ctx;return gp_linux_auxiliary_pump(r,cb,user);}
static bool primary_current(void *ctx,void *r){(void)ctx;return gp_linux_event_current(r);}

gp_multiplayer *gp_multiplayer_create_with_auxiliary(void)
{
    const gp_multiplayer_aux_io aux={NULL,aux_open,aux_close,aux_fd,aux_snapshot,aux_pump,primary_current};
    return gp_multiplayer_create_platform(&aux);
}

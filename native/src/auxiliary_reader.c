#include "auxiliary_reader_internal.h"
#include <string.h>

void gp_auxiliary_decoder_disconnect(gp_auxiliary_decoder *d)
{if(d)memset(d,0,sizeof *d);}
bool gp_auxiliary_decoder_init(gp_auxiliary_decoder *d,const gp_auxiliary_sample *s)
{
    if(!d)return false;
    gp_auxiliary_decoder_disconnect(d);
    if(!s)return false;
    if(s->kind==GP_AUX_MOTION&&gp_motion_init(&d->stream.motion,&s->state.motion))
        d->kind=s->kind;
    else if(s->kind==GP_AUX_TOUCH&&gp_touch_init(&d->stream.touch,&s->state.touch))
        d->kind=s->kind;
    return d->kind!=0;
}
bool gp_auxiliary_decoder_snapshot(const gp_auxiliary_decoder *d,gp_auxiliary_sample *out)
{
    if(!out)return false;
    memset(out,0,sizeof *out);
    if(!d)return false;
    if(d->kind==GP_AUX_MOTION&&gp_motion_snapshot(&d->stream.motion,&out->state.motion))
        out->kind=d->kind;
    else if(d->kind==GP_AUX_TOUCH&&gp_touch_snapshot(&d->stream.touch,&out->state.touch))
        out->kind=d->kind;
    return out->kind!=0;
}
static gp_aux_phase phase(const gp_auxiliary_decoder *d)
{
    if(d->kind==GP_AUX_MOTION)return d->stream.motion.sync.phase;
    if(d->kind==GP_AUX_TOUCH)return d->stream.touch.sync.phase;
    return GP_AUX_CLOSED;
}
static bool resync(gp_auxiliary_decoder *d,const gp_auxiliary_sample *s)
{
    if(d->kind!=s->kind)return false;
    if(d->kind==GP_AUX_MOTION)return gp_motion_resync(&d->stream.motion,&s->state.motion);
    if(d->kind==GP_AUX_TOUCH)return gp_touch_resync(&d->stream.touch,&s->state.touch);
    return false;
}
gp_snapshot_result gp_auxiliary_pump(gp_auxiliary_decoder *d,gp_read_events_fn read_events,
    gp_auxiliary_resnapshot_fn snapshot,void *io,gp_auxiliary_frame_fn cb,void *ctx)
{
    unsigned batch;
    gp_event events[32];
    gp_auxiliary_sample state;
    gp_snapshot_result rc=GP_SNAPSHOT_GONE;
    if(!d||phase(d)==GP_AUX_CLOSED||!read_events||!snapshot)return GP_SNAPSHOT_INVALID;
    for(batch=0;batch<8;batch++){
        int n=read_events(io,events,32),i;
        if(n<0||n>32)goto fail;
        if(!n){
            if(phase(d)==GP_AUX_RESYNC){
                memset(&state,0,sizeof state);
                rc=snapshot(io,&state);
                if(rc!=GP_SNAPSHOT_OK)goto fail;
                rc=GP_SNAPSHOT_GONE;
                if(!resync(d,&state)||!gp_auxiliary_decoder_snapshot(d,&state))goto fail;
                if(cb)cb(ctx,GP_EVENT_RESYNC_REQUIRED,&state);
            }
            return GP_SNAPSHOT_OK;
        }
        for(i=0;i<n;i++){
            gp_event_result e=d->kind==GP_AUX_MOTION?
                gp_motion_feed(&d->stream.motion,events[i]):gp_touch_feed(&d->stream.touch,events[i]);
            if(e==GP_EVENT_LOST){if(cb)cb(ctx,e,NULL);}
            else if(e==GP_EVENT_FRAME&&cb){
                if(!gp_auxiliary_decoder_snapshot(d,&state))goto fail;
                cb(ctx,e,&state);
            }
        }
    }
    return GP_SNAPSHOT_OK;
fail:
    gp_auxiliary_decoder_disconnect(d);
    return rc;
}

#include "gamepad/auxiliary_observation.h"
#include "auxiliary_reader_internal.h"
#include <inttypes.h>
#include <string.h>

static bool canonical(const gp_auxiliary_sample *s,gp_auxiliary_sample *out)
{
    gp_auxiliary_decoder d;
    return gp_auxiliary_decoder_init(&d,s)&&gp_auxiliary_decoder_snapshot(&d,out);
}
bool gp_auxiliary_observation_init(gp_auxiliary_observation *o,const gp_auxiliary_sample *s)
{
    gp_auxiliary_sample initial;
    if(!o)return false;
    memset(o,0,sizeof *o);
    if(!canonical(s,&initial)){o->failed=true;return false;}
    o->sample=initial;o->valid=true;return true;
}
static bool compare(const gp_auxiliary_sample *a,const gp_auxiliary_sample *b,bool *changed)
{
    unsigned i;
    *changed=false;
    if(a->kind!=b->kind)return false;
    if(a->kind==GP_AUX_MOTION){
        const gp_motion_state *x=&a->state.motion,*y=&b->state.motion;
        if(x->mask!=y->mask)return false;
        for(i=0;i<6;i++){
            const gp_motion_axis *u=&x->axes[i],*v=&y->axes[i];
            if(u->minimum!=v->minimum||u->maximum!=v->maximum||u->resolution!=v->resolution)return false;
            if(u->value!=v->value)*changed=true;
        }
    }else if(a->kind==GP_AUX_TOUCH){
        const gp_touch_state *x=&a->state.touch,*y=&b->state.touch;
        if(x->slots!=y->slots||x->xmin!=y->xmin||x->xmax!=y->xmax||x->ymin!=y->ymin||x->ymax!=y->ymax)return false;
        *changed=x->clicked!=y->clicked;
        for(i=0;i<x->slots;i++){
            const gp_touch_contact *u=&x->contacts[i],*v=&y->contacts[i];
            if(u->tracking_id!=v->tracking_id||
               (u->tracking_id>=0&&(u->x!=v->x||u->y!=v->y)))*changed=true;
        }
    }else return false;
    return true;
}
void gp_auxiliary_observation_frame(void *ctx,gp_event_result kind,const gp_auxiliary_sample *s)
{
    gp_auxiliary_observation *o=ctx;gp_auxiliary_sample sample;bool changed;
    if(!o||o->failed)return;
    if(kind==GP_EVENT_LOST){
        if(s||o->lost>=1024)goto fail;
        o->lost++;o->valid=false;return;
    }
    if(!canonical(s,&sample)||!compare(&o->sample,&sample,&changed))goto fail;
    if(kind==GP_EVENT_RESYNC_REQUIRED){
        if(o->valid||o->resyncs>=o->lost)goto fail;
        o->sample=sample;o->valid=true;o->resyncs++;
        return;
    }
    if(kind!=GP_EVENT_FRAME||!o->valid||o->frames>=1024)goto fail;
    o->frames++;
    if(changed)o->changed_frames++;
    o->sample=sample;
    return;
fail:
    o->failed=true;o->valid=false;
}
bool gp_auxiliary_observation_json(FILE *out,const gp_auxiliary_observation *o)
{
    gp_auxiliary_sample s;unsigned i;
    if(!out||!o||!o->valid||o->failed||o->frames>1024||o->changed_frames>o->frames||
       o->lost>1024||o->resyncs>o->lost||(o->lost&&!o->resyncs)||!canonical(&o->sample,&s))return false;
    fprintf(out,"{\"returnValue\":true,\"kind\":\"%s\",\"frames\":%u,\"changedFrames\":%u,\"lost\":%u,\"resyncs\":%u,\"state\":",
        s.kind==GP_AUX_MOTION?"motion":"touch",o->frames,o->changed_frames,o->lost,o->resyncs);
    if(s.kind==GP_AUX_MOTION){
        const gp_motion_state *m=&s.state.motion;
        bool first=true;
        fputs("{\"axes\":[",out);
        for(i=0;i<6;i++)if(m->mask&(1u<<i)){
            const gp_motion_axis *a=&m->axes[i];
            fprintf(out,"%s{\"code\":%u,\"value\":%" PRId32 ",\"minimum\":%" PRId32 ",\"maximum\":%" PRId32 ",\"resolution\":%" PRId32 "}",
                first?"":",",i,a->value,a->minimum,a->maximum,a->resolution);first=false;
        }
        fputs("]}",out);
    }else{
        const gp_touch_state *t=&s.state.touch;
        fprintf(out,"{\"xmin\":%" PRId32 ",\"xmax\":%" PRId32 ",\"ymin\":%" PRId32 ",\"ymax\":%" PRId32 ",\"clicked\":%s,\"contacts\":[",
            t->xmin,t->xmax,t->ymin,t->ymax,t->clicked?"true":"false");
        for(i=0;i<t->slots;i++){
            const gp_touch_contact *c=&t->contacts[i];
            /* Do not expose inactive coordinates or kernel tracking IDs. */
            if(c->tracking_id<0)fprintf(out,"%s{\"slot\":%u,\"active\":false}",i?",":"",i);
            else fprintf(out,"%s{\"slot\":%u,\"active\":true,\"x\":%" PRId32 ",\"y\":%" PRId32 "}",i?",":"",i,c->x,c->y);
        }
        fputs("]}",out);
    }
    fputs("}\n",out);return !ferror(out);
}
#ifdef GAMEPAD_HAVE_EVDEV
#include <poll.h>
gp_snapshot_result gp_linux_auxiliary_observe(const gp_device *d,gp_auxiliary_kind kind,gp_auxiliary_observation *out)
{
    gp_linux_auxiliary_reader *r=NULL;gp_auxiliary_sample initial;
    gp_snapshot_result rc;struct pollfd fd;unsigned i;
    if(!out)return GP_SNAPSHOT_INVALID;
    memset(out,0,sizeof *out);
    rc=gp_linux_auxiliary_open(d,kind,&r);if(rc!=GP_SNAPSHOT_OK)return rc;
    if(!gp_linux_auxiliary_snapshot(r,&initial)||!gp_auxiliary_observation_init(out,&initial)){rc=GP_SNAPSHOT_IO;goto done;}
    fd.fd=gp_linux_auxiliary_fd(r);fd.events=POLLIN;fd.revents=0;
    for(i=0;i<4;i++){
        if(poll(&fd,1,50)<0||(fd.revents&(POLLERR|POLLHUP|POLLNVAL))){rc=GP_SNAPSHOT_IO;goto done;}
        rc=gp_linux_auxiliary_pump(r,gp_auxiliary_observation_frame,out);if(rc!=GP_SNAPSHOT_OK)goto done;
    }
    if(!out->valid||!gp_linux_auxiliary_snapshot(r,&initial))rc=GP_SNAPSHOT_IO;
done:
    gp_linux_auxiliary_close(r);
    if(rc!=GP_SNAPSHOT_OK)memset(out,0,sizeof *out);
    return rc;
}
#else
gp_snapshot_result gp_linux_auxiliary_observe(const gp_device *d,gp_auxiliary_kind kind,gp_auxiliary_observation *out)
{(void)d;(void)kind;if(out)memset(out,0,sizeof *out);return GP_SNAPSHOT_UNSUPPORTED;}
#endif

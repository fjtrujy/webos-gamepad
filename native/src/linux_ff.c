#define _POSIX_C_SOURCE 200809L
#include "linux_ff_internal.h"
#include <string.h>
#ifdef GAMEPAD_HAVE_EVDEV
#include <linux/input.h>
#include <sys/ioctl.h>
#include <limits.h>

static bool same_owner(gp_ff_owner *o)
{
    if(!o||!o->opened||o->identity_lost)return false;
    if(!o->io.check(o->io.context)){o->identity_lost=o->blocked=true;return false;}
    return true;
}
bool gp_ff_owner_open(gp_ff_owner *o,const gp_ff_io *io,gp_feedback *caps)
{
    if(!o||o->opened||!io||!io->check||!io->control||!io->send||!io->erase||!caps)return false;
    *caps=(gp_feedback){GP_RUMBLE_UNKNOWN,-1};
    if(!io->check(io->context)||gp_linux_read_feedback(io->control,io->context,caps)!=GP_SNAPSHOT_OK||
       caps->rumble!=GP_RUMBLE_SUPPORTED||caps->effects<=0||!io->check(io->context))return false;
    if(caps->effects>FF_GAIN)return false;
    memset(o,0,sizeof *o);o->io=*io;o->effect=-1;o->capacity=caps->effects;o->opened=true;return true;
}
bool gp_ff_owner_check(void *context){return same_owner(context);}
static bool send_effect(gp_ff_owner *o,int id,int value)
{
    struct input_event event;
    memset(&event,0,sizeof event);event.type=EV_FF;event.code=(uint16_t)id;event.value=value;
    /* Never retry partial/ambiguous writes. */
    return o->io.send(o->io.context,&event,sizeof event)==(ssize_t)sizeof event;
}
bool gp_ff_owner_start(void *context,uint16_t strong,uint16_t weak,unsigned duration)
{
    gp_ff_owner *o=context;struct ff_effect effect;
    if(!o||o->blocked||o->effect!=-1||(!strong&&!weak)||duration<GP_FEEDBACK_MIN_MS||
       duration>GP_FEEDBACK_MAX_MS||!same_owner(o))return false;
    memset(&effect,0,sizeof effect);effect.type=FF_RUMBLE;effect.id=-1;
    effect.u.rumble.strong_magnitude=strong;effect.u.rumble.weak_magnitude=weak;
    effect.replay.length=(uint16_t)duration;
    if(o->io.control(o->io.context,EVIOCSFF,&effect)!=0||effect.id<0||effect.id>=o->capacity||effect.id>=FF_GAIN){
        o->blocked=true;return false;
    }
    o->effect=effect.id; /* Only the ID returned by this upload is owned. */
    if(!same_owner(o)||!send_effect(o,o->effect,1)||!same_owner(o)){o->blocked=true;return false;}
    return true;
}
bool gp_ff_owner_stop(void *context)
{
    gp_ff_owner *o=context;int id;bool stopped,erased;
    if(!same_owner(o))return false;
    if(o->effect<0)return !o->blocked;
    id=o->effect;o->effect=-1; /* consume before attempting I/O */
    stopped=send_effect(o,id,0);
    if(!same_owner(o)){o->blocked=true;return false;}
    erased=o->io.erase(o->io.context,id)==0;
    if(!stopped||!erased||!same_owner(o)){o->blocked=true;return false;}
    return true;
}
#else
bool gp_ff_owner_open(gp_ff_owner *o,const gp_ff_io *io,gp_feedback *caps){(void)o;(void)io;(void)caps;return false;}
bool gp_ff_owner_check(void *p){(void)p;return false;}
bool gp_ff_owner_start(void *p,uint16_t s,uint16_t w,unsigned d){(void)p;(void)s;(void)w;(void)d;return false;}
bool gp_ff_owner_stop(void *p){(void)p;return false;}
#endif

#include "gamepad/feedback_session.h"
#include <string.h>

static bool same_owner(gp_feedback_session *s)
{
    if(s->identity_lost)return false;
    if(!s->io.check(s->io.context)){s->identity_lost=true;s->blocked=true;return false;}
    return true;
}
static gp_feedback_result check(gp_feedback_session *s)
{
    if(!s||!s->opened)return GP_FEEDBACK_INVALID;
    if(s->blocked)return GP_FEEDBACK_UNCERTAIN;
    if(!same_owner(s))return GP_FEEDBACK_CHANGED;
    return GP_FEEDBACK_OK;
}
static gp_feedback_result uncertain(gp_feedback_session *s)
{ s->blocked=true;return GP_FEEDBACK_UNCERTAIN; }
static uint16_t magnitude(unsigned percent)
{ return (uint16_t)((percent*65535u+50u)/100u); }

gp_feedback_result gp_feedback_session_open(gp_feedback_session *s,const gp_feedback_session_io *io,
    const gp_feedback *caps,uint8_t verified_led_mask,uint64_t now)
{
    if(!s||s->opened||!io||!io->check||!caps||(verified_led_mask&0xf0u))return GP_FEEDBACK_INVALID;
    if(!io->check(io->context))return GP_FEEDBACK_CHANGED;
    memset(s,0,sizeof *s);s->io=*io;s->opened=true;s->last_ms=now;
    s->rumble_supported=caps->rumble==GP_RUMBLE_SUPPORTED&&caps->effects>0&&io->start&&io->stop;
    s->leds_supported=verified_led_mask==0x0fu&&io->read_leds&&io->set_leds;
    return GP_FEEDBACK_OK;
}
gp_feedback_result gp_feedback_session_tick(gp_feedback_session *s,uint64_t now)
{
    gp_feedback_result rc=check(s);
    if(rc!=GP_FEEDBACK_OK)return rc;
    if(now<s->last_ms)return uncertain(s);
    s->last_ms=now;
    if(s->pulse_pending&&now>=s->deadline_ms){
        /* Consume the stop before the adapter call: never repeat an
         * uncertain stop. The kernel duration is a separate safety bound. */
        s->pulse_pending=false;
        if(!s->io.stop(s->io.context)||!same_owner(s))return uncertain(s);
    }
    return GP_FEEDBACK_OK;
}
gp_feedback_result gp_feedback_session_pulse(gp_feedback_session *s,unsigned strong,unsigned weak,
    unsigned duration,bool confirmed,uint64_t now)
{
    gp_feedback_result rc;
    if(!s||!s->opened||strong>100||weak>100||(!strong&&!weak)||duration<GP_FEEDBACK_MIN_MS||
       duration>GP_FEEDBACK_MAX_MS||now>UINT64_MAX-duration)return GP_FEEDBACK_INVALID;
    if(!confirmed)return GP_FEEDBACK_CONFIRMATION_REQUIRED;
    if(!s->rumble_supported)return GP_FEEDBACK_UNSUPPORTED;
    rc=gp_feedback_session_tick(s,now);if(rc!=GP_FEEDBACK_OK)return rc;
    if(s->pulse_pending)return GP_FEEDBACK_BUSY;
    s->pulse_pending=true;s->deadline_ms=now+duration;
    if(!s->io.start(s->io.context,magnitude(strong),magnitude(weak),duration)||!same_owner(s))return uncertain(s);
    return GP_FEEDBACK_OK;
}
gp_feedback_result gp_feedback_session_player(gp_feedback_session *s,unsigned player,bool confirmed)
{
    gp_feedback_result rc;uint8_t current,target;
    if(!s||!s->opened||player>4)return GP_FEEDBACK_INVALID;
    if(!confirmed)return GP_FEEDBACK_CONFIRMATION_REQUIRED;
    if(!s->leds_supported)return GP_FEEDBACK_UNSUPPORTED;
    rc=check(s);if(rc!=GP_FEEDBACK_OK)return rc;
    if(!s->io.read_leds(s->io.context,&current)||(current&0xf0u))return uncertain(s);
    if(!same_owner(s))return uncertain(s);
    if(s->led_dirty&&current!=s->requested_leds)return uncertain(s);
    target=player?(uint8_t)(1u<<(player-1u)):0;
    if(current==target)return GP_FEEDBACK_OK;
    if(!s->led_dirty)s->original_leds=current;
    s->requested_leds=target;s->led_dirty=true;
    if(!s->io.set_leds(s->io.context,target)||!same_owner(s)||
       !s->io.read_leds(s->io.context,&current)||!same_owner(s)||current!=target)return uncertain(s);
    return GP_FEEDBACK_OK;
}
gp_feedback_result gp_feedback_session_finish(gp_feedback_session *s)
{
    gp_feedback_result rc=GP_FEEDBACK_OK;uint8_t current;
    if(!s||!s->opened)return GP_FEEDBACK_INVALID;
    if(s->pulse_pending||s->led_dirty){
        if(!same_owner(s)){rc=GP_FEEDBACK_CHANGED;goto done;}
        if(s->pulse_pending){
            s->pulse_pending=false;
            if(!s->io.stop(s->io.context)||!same_owner(s)){rc=GP_FEEDBACK_UNCERTAIN;goto done;}
        }
        if(s->led_dirty){
            if(!s->io.read_leds(s->io.context,&current)||!same_owner(s)){rc=GP_FEEDBACK_UNCERTAIN;goto done;}
            if(current!=s->original_leds){
                if(current!=s->requested_leds){rc=GP_FEEDBACK_UNCERTAIN;goto done;}
                if(!s->io.set_leds(s->io.context,s->original_leds)||!same_owner(s)||
                   !s->io.read_leds(s->io.context,&current)||!same_owner(s)||current!=s->original_leds)rc=GP_FEEDBACK_UNCERTAIN;
            }
        }
    }
    if(s->blocked&&rc==GP_FEEDBACK_OK)rc=GP_FEEDBACK_UNCERTAIN;
done:
    memset(s,0,sizeof *s);return rc;
}

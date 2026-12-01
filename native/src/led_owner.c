#include "led_owner.h"
#include <string.h>

bool gp_led_owner_check(void *context)
{
    gp_led_owner *o=context;
    if(!o||!o->opened||o->identity_lost)return false;
    if(!o->io.check(o->io.context)){o->identity_lost=o->blocked=true;return false;}
    return true;
}
bool gp_led_owner_read(void *context,uint8_t *mask)
{
    gp_led_owner *o=context;
    unsigned i;uint8_t value=0;
    if(!mask||!gp_led_owner_check(o))return false;
    for(i=0;i<4;i++){
        bool on;
        if(!o->io.read(o->io.context,i,&on)||!gp_led_owner_check(o))return false;
        if(on)value|=(uint8_t)(1u<<i);
    }
    *mask=value;return true;
}
bool gp_led_owner_open(gp_led_owner *o,const gp_led_io *io,uint8_t verified)
{
    uint8_t initial;
    if(!o||o->opened||!io||!io->check||!io->read||!io->write||verified!=15)return false;
    memset(o,0,sizeof *o);o->io=*io;o->opened=true;
    if(!gp_led_owner_read(o,&initial)){memset(o,0,sizeof *o);return false;}
    o->expected=initial;return true;
}
bool gp_led_owner_set(void *context,uint8_t target)
{
    gp_led_owner *o=context;
    unsigned i;uint8_t current;
    if(!o||o->blocked||target>15||!gp_led_owner_check(o))return false;
    if(!gp_led_owner_read(o,&current)||current!=o->expected)goto fail;
    /* Compare the complete mask before and after each single-channel
     * change. A partial write is uncertain; never automatically roll back
     * or retry after interference or identity loss. */
    for(i=0;i<4;i++){
        uint8_t bit=(uint8_t)(1u<<i),next;
        if(!((current^target)&bit))continue;
        if(!gp_led_owner_read(o,&current)||current!=o->expected)goto fail;
        next=(uint8_t)(current^bit);
        if(!o->io.write(o->io.context,i,(target&bit)!=0)||
           !gp_led_owner_read(o,&current)||current!=next)goto fail;
        o->expected=next;
    }
    return true;
fail:
    o->blocked=true;return false;
}

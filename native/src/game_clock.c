#include "gamepad/game_clock.h"
#include <limits.h>
#define NS UINT64_C(1000000000)

bool gp_game_clock_init(gp_game_clock *c,int64_t start,unsigned hz)
{
    if(!c)return false;
    *c=(gp_game_clock){0};
    if(start<0||hz<1||hz>1000)return false;
    *c=(gp_game_clock){start,start,0,hz,true};return true;
}
bool gp_game_clock_deadline(const gp_game_clock *c,int64_t *out)
{
    uint64_t whole,part,room;
    if(out)*out=0;
    if(!c||!out||!c->valid||c->start_ns<0||c->hz<1||c->hz>1000)return false;
    room=(uint64_t)(INT64_MAX-c->start_ns);
    whole=c->next_index/c->hz;
    part=((c->next_index%c->hz)*NS+c->hz-1)/c->hz;
    if(whole>room/NS||part>room-whole*NS)return false;
    *out=c->start_ns+(int64_t)(whole*NS+part);return true;
}
gp_game_clock_result gp_game_clock_take(gp_game_clock *c,int64_t now,uint64_t *skipped)
{
    uint64_t elapsed,index;int64_t deadline;
    if(skipped)*skipped=0;
    if(!c||!skipped||!gp_game_clock_deadline(c,&deadline)||now<c->last_ns){
        if(c)c->valid=false;
        return GP_GAME_CLOCK_INVALID;
    }
    c->last_ns=now;
    if(now<deadline)return GP_GAME_CLOCK_WAIT;
    elapsed=(uint64_t)(now-c->start_ns);
    index=(elapsed/NS)*c->hz+((elapsed%NS)*c->hz)/NS;
    if(index<c->next_index){c->valid=false;return GP_GAME_CLOCK_INVALID;}
    *skipped=index-c->next_index;c->next_index=index+1;
    return GP_GAME_CLOCK_DUE;
}

#include "gamepad/game_clock.h"
#include <stdio.h>
#include <limits.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    gp_game_clock c={0};int64_t deadline;uint64_t skipped;unsigned hz,i;
    CHECK(!gp_game_clock_deadline(&c,&deadline));
    CHECK(!gp_game_clock_init(&c,-1,60)&&!gp_game_clock_init(&c,0,0)&&!gp_game_clock_init(&c,0,1001));
    for(hz=1;hz<=1000;hz++){
        CHECK(gp_game_clock_init(&c,1234,hz));
        for(i=0;i<2*hz+1;i++){
            int64_t expected=1234+((int64_t)i*1000000000+hz-1)/hz;
            CHECK(gp_game_clock_deadline(&c,&deadline)&&deadline==expected);
            if(i)CHECK(gp_game_clock_take(&c,deadline-1,&skipped)==GP_GAME_CLOCK_WAIT&&!skipped);
            CHECK(gp_game_clock_take(&c,deadline,&skipped)==GP_GAME_CLOCK_DUE&&!skipped);
            CHECK(gp_game_clock_take(&c,deadline,&skipped)==GP_GAME_CLOCK_WAIT&&!skipped);
        }
    }
    CHECK(gp_game_clock_init(&c,0,60));
    CHECK(gp_game_clock_take(&c,0,&skipped)==GP_GAME_CLOCK_DUE&&!skipped);
    CHECK(gp_game_clock_take(&c,1000000000,&skipped)==GP_GAME_CLOCK_DUE&&skipped==59);
    CHECK(gp_game_clock_deadline(&c,&deadline)&&deadline==1016666667);
    CHECK(gp_game_clock_take(&c,999999999,&skipped)==GP_GAME_CLOCK_INVALID&&!c.valid);
    CHECK(gp_game_clock_init(&c,INT64_MAX,1000));
    CHECK(gp_game_clock_take(&c,INT64_MAX,&skipped)==GP_GAME_CLOCK_DUE&&!skipped);
    CHECK(!gp_game_clock_deadline(&c,&deadline));
    CHECK(gp_game_clock_take(&c,INT64_MAX,&skipped)==GP_GAME_CLOCK_INVALID);
    CHECK(gp_game_clock_init(&c,0,1000));
    CHECK(gp_game_clock_take(&c,INT64_MAX,&skipped)==GP_GAME_CLOCK_DUE&&skipped==(uint64_t)INT64_MAX/1000000);
    CHECK(!gp_game_clock_deadline(&c,&deadline));
    puts("Game clock: all 1000 rates, exact rational deadlines, overruns and rollback passed");return 0;
}

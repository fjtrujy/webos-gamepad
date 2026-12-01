#include "gamepad/multiplayer.h"
#include <errno.h>
#include <poll.h>

int gp_multiplayer_wait(const gp_multiplayer *m,int timeout,gp_multiplayer_ready *out)
{
    struct pollfd fds[GP_PLAYER_COUNT+GP_PLAYER_AUX_COUNT];
    unsigned i;int rc;
    if(out)*out=(gp_multiplayer_ready){0,0};
    if(!m||!out||timeout<0||timeout>GP_PLAYER_WAIT_MAX_MS){errno=EINVAL;return -1;}
    for(i=0;i<GP_PLAYER_COUNT;i++)fds[i]=(struct pollfd){gp_multiplayer_fd(m,i),POLLIN,0};
    for(i=0;i<GP_PLAYER_AUX_COUNT;i++)fds[GP_PLAYER_COUNT+i]=(struct pollfd){
        gp_multiplayer_aux_fd(m,i/2,(gp_auxiliary_kind)(1+i%2)),POLLIN,0};
    rc=poll(fds,GP_PLAYER_COUNT+GP_PLAYER_AUX_COUNT,timeout);
    if(rc>0){
        for(i=0;i<GP_PLAYER_COUNT;i++)if(fds[i].revents&(POLLIN|POLLERR|POLLHUP|POLLNVAL))out->primary|=1u<<i;
        for(i=0;i<GP_PLAYER_AUX_COUNT;i++)if(fds[GP_PLAYER_COUNT+i].revents&(POLLIN|POLLERR|POLLHUP|POLLNVAL))out->auxiliary|=1u<<i;
    }
    return rc;
}
gp_multiplayer_ready gp_multiplayer_lost(const gp_multiplayer *m)
{
    gp_multiplayer_ready result={0,0};unsigned i;
    for(i=0;i<GP_PLAYER_COUNT;i++)if(gp_multiplayer_status(m,i)==GP_PLAYER_INPUT_LOST)result.primary|=1u<<i;
    for(i=0;i<GP_PLAYER_AUX_COUNT;i++)if(gp_multiplayer_aux_status(m,i/2,(gp_auxiliary_kind)(1+i%2))==GP_PLAYER_INPUT_LOST)result.auxiliary|=1u<<i;
    return result;
}

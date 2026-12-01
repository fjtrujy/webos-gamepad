#include "capture_wait.h"

int gp_capture_wait(const gp_multiplayer *m,int control_fd,short control_events,int timeout,
    short *control_revents,unsigned *mask)
{
    struct pollfd fds[1+GP_PLAYER_COUNT];
    unsigned i;int rc;
    *control_revents=0;*mask=0;
    fds[0]=(struct pollfd){control_fd,control_events,0};
    for(i=0;i<GP_PLAYER_COUNT;i++)
        fds[i+1]=(struct pollfd){gp_multiplayer_fd(m,i),POLLIN,0};
    rc=poll(fds,1+GP_PLAYER_COUNT,timeout);
    if(rc>0){
        *control_revents=fds[0].revents;
        for(i=0;i<GP_PLAYER_COUNT;i++)
            if(fds[i+1].revents&(POLLIN|POLLERR|POLLHUP|POLLNVAL))*mask|=1u<<i;
    }
    return rc;
}

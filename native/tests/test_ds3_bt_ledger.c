#define _XOPEN_SOURCE 700
#include "ds3_bt_ledger.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#define CHECK(x) do { if(!(x)){fprintf(stderr,"%d: %s\n",__LINE__,#x);exit(1);} }while(0)
static const char dir[]="wgp-ds3-bt-attempt-v1";
static const char marker[]="model-binding-consumed";

int main(void)
{
    char ram[]="/dev/shm/wgp-ds3-ledger-XXXXXX";
    int parent,fd,status,successes=0;pid_t children[8];
    CHECK(!gp_ds3_bt_reserve_at(-1));
    /* Never use the actual global ledger in automated tests. */
    if(geteuid()!=0||!mkdtemp(ram))return 77;
    parent=open(ram,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);CHECK(parent>=0);
    CHECK(!gp_ds3_bt_reserve_at(parent));
    CHECK(!fchmod(parent,01700));
    CHECK(!symlinkat("/dev/null",parent,dir));
    CHECK(!gp_ds3_bt_reserve_at(parent));CHECK(!unlinkat(parent,dir,0));
    CHECK(!mkdirat(parent,dir,0755));
    CHECK(!gp_ds3_bt_reserve_at(parent));CHECK(!unlinkat(parent,dir,AT_REMOVEDIR));
    CHECK(!mkdirat(parent,dir,0700));
    fd=openat(parent,dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);CHECK(fd>=0);
    CHECK(!symlinkat("/dev/null",fd,marker));CHECK(!gp_ds3_bt_reserve_at(parent));
    CHECK(!unlinkat(fd,marker,0));close(fd);
    for(unsigned i=0;i<8;i++){
        children[i]=fork();CHECK(children[i]>=0);
        if(!children[i])_exit(gp_ds3_bt_reserve_at(parent)?0:1);
    }
    for(unsigned i=0;i<8;i++){
        CHECK(waitpid(children[i],&status,0)==children[i]&&WIFEXITED(status));
        CHECK(WEXITSTATUS(status)<=1);if(WEXITSTATUS(status)==0)successes++;
    }
    CHECK(successes==1);close(parent);
    parent=open(ram,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);CHECK(parent>=0);
    CHECK(!gp_ds3_bt_reserve_at(parent));
    fd=openat(parent,dir,O_RDONLY|O_DIRECTORY|O_NOFOLLOW);CHECK(fd>=0);
    /* Test-only cleanup, never part of production ledger operations. */
    CHECK(!unlinkat(fd,marker,0));close(fd);
    CHECK(!unlinkat(parent,dir,AT_REMOVEDIR));close(parent);CHECK(!rmdir(ram));
    puts("DS3 model-wide boot ledger: exclusive reservation, reopen, permissions and symlink rejection verified");
    return 0;
}
